/*
 * PHM-32A nested-kernel M2: verification build.
 *
 * Answers four questions with numbers instead of opinions:
 *   T1 IPC      - command ring delivers every command exactly once
 *   T2 RAM code - same workload from XIP flash vs SRAM, measured on core 1
 *   T3 memory   - repeated alloc/free returns the heap to its baseline
 *   T4 jitter   - spread of a 10 ms software period on core 0
 */
#include <zephyr/kernel.h>
#include <string.h>
#include <zephyr/sys/printk.h>
#include <zephyr/version.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>

/* 独立 LED 线程：2 Hz 翻转，不依赖 USB 主机与主循环 */
static void led_thread(void *a, void *b, void *c)
{
	ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
	const struct device *g0 = DEVICE_DT_GET(DT_NODELABEL(gpio0));
	if (!device_is_ready(g0)) {
		return;
	}
	(void)gpio_pin_configure(g0, 25, GPIO_OUTPUT);
	for (;;) {
		(void)gpio_pin_toggle(g0, 25);
		k_msleep(250);
	}
}
K_THREAD_DEFINE(led_thr, 1024, led_thread, NULL, NULL, NULL,
		K_PRIO_PREEMPT(7), 0, 0);


#define SHARED_BASE 0x20070000u
#include "phm_shared.h"

#define C1_VTOR 0x10100000u
#define C1_ENTRY (*(volatile unsigned int *)(C1_VTOR + 4))
#define C1_SP    (*(volatile unsigned int *)(C1_VTOR + 0))

#define SIO_BASE 0xD0000000u
#define SIO_FIFO_WR (*(volatile unsigned int *)(SIO_BASE + 0x54))
#define SIO_FIFO_RD (*(volatile unsigned int *)(SIO_BASE + 0x58))
#define SIO_FIFO_ST (*(volatile unsigned int *)(SIO_BASE + 0x50))
#define FIFO_ST_RDY (1u << 1)
#define FIFO_ST_VLD (1u << 0)

#define TIMERAWL (*(volatile unsigned int *)(0x400B0000u + 0x28u))

/* top of the 8 KB RAM region reserved by c1.ld (0x20076000 + 0x2000) */
#define C1_SP_TOP 0x20078000u

void flashlog_probe(void);
uint32_t flashlog_scan(uint32_t *last_uptime, uint32_t *last_seq);
int flashparam_load(int32_t *vals, uint32_t *seq_out);
int flashparam_save(const int32_t *vals, uint32_t seq);
int flashlog_append(uint32_t uptime_s, uint32_t ticks, uint32_t jit_max,
                    uint32_t jit_min, uint32_t torn, uint32_t err);
uint32_t flashlog_next_slot(void);
int flashlog_full(void);
uint32_t flashlog_skipped(void);

static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

static inline void barrier(void)
{
	__asm volatile("dmb sy" ::: "memory");
}

static void fifo_drain(void)
{
	while (SIO_FIFO_ST & FIFO_ST_VLD) {
		(void)SIO_FIFO_RD;
	}
}

static void fifo_push(unsigned int v)
{
	while (!(SIO_FIFO_ST & FIFO_ST_RDY)) {
	}
	SIO_FIFO_WR = v;
	__asm volatile("sev" ::: "memory");
}

static unsigned int fifo_pop(void)
{
	while (!(SIO_FIFO_ST & FIFO_ST_VLD)) {
		__asm volatile("sev" ::: "memory");
	}
	return SIO_FIFO_RD;
}

static void launch_core1(unsigned int vtor, unsigned int sp, unsigned int entry)
{
	unsigned int cmds[6] = { 0u, 0u, 1u, vtor, sp, entry };
	unsigned int seq = 0u;

	while (seq < 6u) {
		unsigned int cmd = cmds[seq];
		unsigned int rsp;

		if (cmd == 0u) {
			fifo_drain();
			__asm volatile("sev" ::: "memory");
		}
		fifo_push(cmd);
		rsp = fifo_pop();
		seq = (rsp == cmd) ? (seq + 1u) : 0u;
	}
}

static bool send_cmd(unsigned int v, int timeout_ms)
{
	int waited = 0;

	while (waited <= timeout_ms) {
		unsigned int head = SH_CMD_HEAD;
		unsigned int tail = SH_CMD_TAIL;

		if ((head - tail) < 4u) {
			SH_CMD_SLOT(head) = v;
			barrier();
			SH_CMD_HEAD = head + 1u;
			barrier();
			return true;
		}
		k_msleep(1);
		waited++;
	}
	return false;
}

static K_SEM_DEFINE(scan_sem, 0, 1);

static void scan_timer_cb(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	k_sem_give(&scan_sem);
}

static K_TIMER_DEFINE(scan_timer, scan_timer_cb, NULL);

static int max_blocks(size_t sz)
{
	void *blk[64];
	int n = 0;

	while (n < 64) {
		void *b = k_malloc(sz);

		if (b == NULL) {
			break;
		}
		blk[n++] = b;
	}
	for (int i = 0; i < n; i++) {
		k_free(blk[i]);
	}
	return n;
}


/* BENCH-1: representative PLC workload for cross-platform comparison */
static volatile uint32_t b_in = 0xA5A5A5A5u, b_out = 0u, b_prev = 0u;
static volatile int32_t b_acc = 0;

static inline void bench_rung(uint32_t mask, uint32_t set)
{
	uint32_t latch = (b_out & mask) | (b_in & set);
	uint32_t edge = latch & ~b_prev;
	b_prev = latch;
	b_out = (b_out & ~mask) | (latch & mask) | edge;
}

static void bench1_run(void)
{
	int rep, i;
	uint32_t t0, t1, cyc, us;

	for (i = 0; i < 1000; i++) {
		bench_rung(1u << (i & 15), 1u << ((i >> 4) & 15));
	}
	t0 = k_cycle_get_32();
	for (rep = 0; rep < 10; rep++) {
		for (i = 0; i < 1000; i++) {
			bench_rung(1u << (i & 15), 1u << ((i >> 4) & 15));
		}
		for (i = 0; i < 200; i++) {
			int32_t v = b_acc + (int32_t)(i * 37);
			v = (v > 100000) ? (v - 100000) : v;
			b_acc = v;
		}
		{
			int32_t err = 1000 - b_acc / 100;
			int32_t pp = err * 3;
			b_acc = (b_acc + err / 8 + pp) / 2;
		}
	}
	t1 = k_cycle_get_32();
	cyc = t1 - t0;
	us = cyc / 150u;
	printk("[bench] reps=10 rungs=1000 ints=200 pid=1 us=%u per_scan_us=%u\n",
	       us, us / 10u);
}

/* BENCH-1 optimized: locals + no volatile + same workload + checksum */
static void bench2_run(void)
{
	uint32_t in = 0xA5A5A5A5u, out = 0u, prev = 0u;
	int32_t acc = 0;
	uint32_t t0, t1, cyc, us;
	int rep, i;

	t0 = k_cycle_get_32();
	for (rep = 0; rep < 10; rep++) {
		for (i = 0; i < 1000; i++) {
			uint32_t mask = 1u << (i & 15);
			uint32_t set = 1u << ((i >> 4) & 15);
			uint32_t latch = (out & mask) | (in & set);
			uint32_t edge = latch & ~prev;
			prev = latch;
			out = (out & ~mask) | (latch & mask) | edge;
		}
		for (i = 0; i < 200; i++) {
			int32_t v = acc + i * 37;
			if (v > 100000) {
				v -= 100000;
			}
			acc = v;
		}
		{
			int32_t err = 1000 - acc / 100;
			int32_t pp = err * 3;
			acc = (acc + err / 8 + pp) / 2;
		}
	}
	t1 = k_cycle_get_32();
	cyc = t1 - t0;
	us = cyc / 150u;
	printk("[bench2] reps=10 rungs=1000 ints=200 pid=1 us=%u per_scan_us=%u chk=%u\n",
	       us, us / 10u, (unsigned int)(out ^ (uint32_t)acc));
}



/* ================= M7-b: 参数下发通道 ================= */
static int32_t g_params[SH_P_WORDS] = {60, 80, 50, 100, 10, 1, 0, 0};
static const int32_t DEF_PARAMS[SH_P_WORDS] = {60, 80, 50, 100, 10, 1, 0, 0};
static uint32_t g_param_seq;

/* 返回 0 合法；否则返回出错字段号 1..6（P_TEMP_WARN+1 … P_MB_ADDR+1） */
static uint32_t m7b_validate(const int32_t *p)
{
	if (p[P_TEMP_WARN] < 0 || p[P_TEMP_WARN] > 100) return 1u;
	if (p[P_TEMP_ALARM] <= p[P_TEMP_WARN] || p[P_TEMP_ALARM] > 150) return 2u;
	if (p[P_VIB_WARN] < 0 || p[P_VIB_WARN] > 1000) return 3u;
	if (p[P_VIB_ALARM] <= p[P_VIB_WARN] || p[P_VIB_ALARM] > 3000) return 4u;
	if (p[P_SCAN_MS] < 5 || p[P_SCAN_MS] > 100) return 5u;
	if (p[P_MB_ADDR] < 1 || p[P_MB_ADDR] > 247) return 6u;
	return 0u;
}

static void m7b_init(void)
{
	int32_t pv[16];
	uint32_t pseq = 0;
	int hit = flashparam_load(pv, &pseq);

	if (hit == 0 && m7b_validate(pv) == 0u) {
		memcpy(g_params, pv, sizeof(g_params));
		g_param_seq = pseq;
		printk("[param] load ok seq=%u tw=%d ta=%d vw=%d va=%d scan=%d addr=%d\n",
		       (unsigned)pseq, (int)g_params[P_TEMP_WARN], (int)g_params[P_TEMP_ALARM],
		       (int)g_params[P_VIB_WARN], (int)g_params[P_VIB_ALARM],
		       (int)g_params[P_SCAN_MS], (int)g_params[P_MB_ADDR]);
	} else {
		memset(pv, 0, sizeof(pv));
		memcpy(pv, DEF_PARAMS, sizeof(g_params));
		g_param_seq = pseq + 1u;
		(void)flashparam_save(pv, g_param_seq);
		memcpy(g_params, DEF_PARAMS, sizeof(g_params));
		printk("[param] load %s -> defaults seq=%u\n",
		       (hit == 0) ? "invalid" : "miss", (unsigned)g_param_seq);
	}
	SH_P_ACK = SH_P_SEQ;
	SH_P_ERR = 0u;
}

static void m7b_poll(void)
{
	uint32_t s1 = SH_P_SEQ;
	int32_t v[SH_P_WORDS];
	uint32_t err, s2;
	int k;

	if (s1 == SH_P_ACK || (s1 & 1u) || s1 == 0u) return;
	for (k = 0; k < (int)SH_P_WORDS; k++) v[k] = SH_P_VAL(k);
	__asm volatile("dmb sy" ::: "memory");
	s2 = SH_P_SEQ;
	if (s2 != s1) return;

	err = m7b_validate(v);
	if (err == 0u) {
		int32_t pv[16];

		memcpy(g_params, v, sizeof(g_params));
		g_param_seq += 1u;
		memset(pv, 0, sizeof(pv));
		memcpy(pv, v, sizeof(g_params));
		(void)flashparam_save(pv, g_param_seq);
		printk("[m7b] applied seq=%u tw=%d ta=%d vw=%d va=%d scan=%d addr=%d (saved seq=%u)\n",
		       (unsigned)s1, (int)v[P_TEMP_WARN], (int)v[P_TEMP_ALARM],
		       (int)v[P_VIB_WARN], (int)v[P_VIB_ALARM],
		       (int)v[P_SCAN_MS], (int)v[P_MB_ADDR], (unsigned)g_param_seq);
	} else {
		printk("[m7b] rejected seq=%u err=%u (params unchanged)\n",
		       (unsigned)s1, (unsigned)err);
	}
	SH_P_ERR = err;
	SH_P_ACK = s1;
}
int main(void)
{
	bool led_ok = false;
	unsigned int entry;
	unsigned int i;
	unsigned int applied0;

	{
		uint32_t up0 = 0, sq0 = 0;
		(void)flashlog_scan(&up0, &sq0);
		printk("[flog] boot: last_uptime=%u last_seq=%u next_slot=%u\n",
		       up0, sq0, flashlog_next_slot());
	}

	m7b_init();

	bench1_run();
	bench2_run();

	/* T3: heap baseline */

	if (gpio_is_ready_dt(&led)) {
		led_ok = (gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) == 0);
	}

	SH_MAGIC = 0u;
	SH_COUNTER = 0u;
	SH_HEART = 0u;
	SH_WHOAMI = 0u;
	SH_CMD_HEAD = 0u;
	SH_CMD_TAIL = 0u;
	SH_SPIN = 0u;
	SH_APPLIED = 0u;
	SH_V_DONE = 0u;
	/* 共享区在上电时是随机值：上一次运行残留的 FLASH_BUSY 会让 core1 的任务卡在 c1_flash_park() 里永远循环 */
	SH_V_FLASH_BUSY = 0u;
	SH_V_FLASH_ACK = 0u;

	entry = C1_ENTRY;

	printk("\nPHM-32A nested kernel M2 verification\n");
	printk("zephyr=%s board=%s\n", KERNEL_VERSION_STRING, CONFIG_BOARD_TARGET);
	printk("c0_cores=%d led=%d\n", CONFIG_MP_MAX_NUM_CPUS, led_ok ? 1 : 0);

	/* core 1 runs on the stack reserved inside c1.ld, not on a Zephyr array:
	 * those two must be the same address or the high-water scan paints a
	 * region nobody uses and always reports zero. */
	unsigned int c1_sp = C1_SP; /* the image declares its own stack top */
	launch_core1(C1_VTOR, c1_sp, entry);
	printk("core1 launched entry=0x%08x sp=0x%08x\n", entry, c1_sp);

	/* Wait for core 1 to reach its first scheduled task, but never forever:
	 * a silent hang on core 1 must still produce a diagnosis. The breadcrumb
	 * says how far it got. */
	for (int i = 0; i < 600 && SH_V_DONE == 0u; i++) {
		k_msleep(5);
	}
	if (SH_V_DONE == 0u) {
		printk("\n[M4] core1 did NOT signal done\n");
		printk("  stage=%u (1 reset,2 data,3 tasks,4 sched,5 running,238 fault)\n",
		       SH_V_STAGE);
		printk("  whoami=0x%08x error=0x%08x\n", SH_V_WHOAMI_APP, SH_V_ERROR);
	}

	/* M4: core 1 is now a FreeRTOS image, so report its scheduler state. */
	printk("\n[M4] core1 FreeRTOS\n");
	SH_MAGIC = MAGIC_ALIVE;
	printk("  whoami=0x%08x ticks=%u seq=%u\n", SH_V_WHOAMI_APP,
	       SH_V_APP_TICKS, SH_V_APP_SEQ);
	printk("  hook_ticks=%u switches=%u cur_tcb=0x%08x\n",
	       SH_V_TICKS, SH_V_SWITCHES, SH_V_TCB);
	printk("  flash_svc=0x%08x c1_build=0x%08x\n",
	       *(volatile unsigned int *)(0x10100000u + 44u), SH_STACK_MIN);
	printk("  heap_free=%u stack_hwm_vib=%u error=0x%08x\n",
	       SH_V_HEAP_FREE, SH_V_STACK_HWM_VIB, SH_V_ERROR);
	if (SH_V_ERROR != 0u) {
		printk("  cfsr=0x%08x hfsr=0x%08x exc_ret=0x%08x fault_pc=0x%08x\n",
		       SH_V_CFSR, SH_V_HFSR, SH_V_EXC_RET, SH_V_FAULT_PC);
	}

	printk("\n[M5] core1 scheduler\n");
	printk("  whoami=0x%08x ticks=%u seq=%u runs=%u\n", SH_V_WHOAMI_APP,
	       SH_V_APP_TICKS, SH_V_APP_SEQ, SH_TASK_RUNS);
	printk("  jitter_us min=%u max=%u last=%u stack_min=0x%08x\n", SH_SCHED_MIN,
	       SH_SCHED_MAX, SH_SCHED_LAST, SH_STACK_MIN);

	printk("\n[T2] core1 A/B workload, %u iterations\n", SH_V_ITERS);
	printk("  xip_flash_us=%u\n", SH_V_FLASH_US);
	printk("  sram_copy_us=%u\n", SH_V_RAM_US);
	if (SH_STACK_HWM != 0u) {
		printk("  ramfunc_vma=0x%08x core1_stack_hwm=%u bytes\n",
		       SH_V_RAMCOPY, SH_STACK_HWM);
	} else {
		/* nothing was written into the measured band: core 1 never went
		 * deeper than the 256 byte guard, so this is a bound, not a zero */
		printk("  ramfunc_vma=0x%08x core1_stack_hwm=<256B (guard band)\n",
		       SH_V_RAMCOPY);
	}

	/* T1: every command must be applied exactly once */
	printk("\n[T1] command ring, 20 commands\n");
	applied0 = SH_APPLIED;
	for (i = 0; i < 20u; i++) {
		if (!send_cmd(20000u + (i & 3u) * 1000u, 20)) {
			printk("  send timeout at %u\n", i);
			break;
		}
		k_msleep(2);
	}
	k_msleep(60);
	printk("  sent=%u applied_delta=%u spin=%u\n", i, SH_APPLIED - applied0, SH_SPIN);

	/* T4: wake-up jitter of a 10 ms k_msleep() loop.
	 * This measures scheduler wake-up latency, not PLC scan jitter: a scan
	 * would be anchored to the 1 kHz tick the same way, but the numbers here
	 * are an upper bound only and must be labelled as such. */
	printk("\n[T4] wake-up jitter, k_msleep(10) x 200 samples\n");
	{
		unsigned int prev = TIMERAWL;
		unsigned int dmin = 0xFFFFFFFFu, dmax = 0u;
		unsigned long sum = 0u;

		for (i = 0; i < 200u; i++) {
			unsigned int now;
			unsigned int d;

			k_msleep(10);
			now = TIMERAWL;
			d = now - prev;
			prev = now;
			if (i == 0u) {
				continue;
			}
			if (d < dmin) {
				dmin = d;
			}
			if (d > dmax) {
				dmax = d;
			}
			sum += d;
		}
		printk("  period_us min=%u avg=%lu max=%u spread=%u\n",
		       dmin, sum / 199u, dmax, dmax - dmin);
	}

	/* T3: alloc/free churn must not move the heap watermark */
	printk("\n[T3] heap churn, 200 rounds of 32 x 48 B\n");
	printk("  max_blocks_before=%d\n", max_blocks(48));
	for (i = 0; i < 200u; i++) {
		void *blk[32];
		int j;

		for (j = 0; j < 32; j++) {
			blk[j] = k_malloc(48);
			if (blk[j] != NULL) {
				*(volatile char *)blk[j] = (char)j;
			}
		}
		for (j = 0; j < 32; j++) {
			if (blk[j] != NULL) {
				k_free(blk[j]);
			}
		}
	}
	printk("  max_blocks_after=%d\n", max_blocks(48));

	/* T5: scan-path jitter. A k_timer fires every 10 ms and releases a
	 * semaphore; the thread records the instant it actually starts running.
	 * That interval is what a PLC scan would see as jitter, unlike the
	 * k_msleep() wake-up latency measured in T4. */
	printk("\n[T5] scan-path jitter, k_timer 10 ms -> k_sem -> thread, 500 samples\n");
	{
		unsigned int prev = 0u;
		unsigned int dmin = 0xFFFFFFFFu, dmax = 0u;
		unsigned long sum = 0u;
		unsigned int nb0 = 0u, nb5 = 0u, nb10 = 0u, nb50 = 0u, nbhi = 0u;
		unsigned int got = 0u, misses = 0u;

		k_timer_start(&scan_timer, K_MSEC(10), K_MSEC(10));
		for (i = 0; i < 500u; i++) {
			unsigned int now;
			unsigned int d;

			if (k_sem_take(&scan_sem, K_MSEC(100)) != 0) {
				misses++;
				continue;
			}
			now = TIMERAWL;
			if (got) {
				d = now - prev;
				if (d < dmin) {
					dmin = d;
				}
				if (d > dmax) {
					dmax = d;
				}
				sum += d;
				{
					unsigned int e = (d > 10000u) ? (d - 10000u) : (10000u - d);

					if (e <= 1u) {
						nb0++;
					} else if (e <= 5u) {
						nb5++;
					} else if (e <= 10u) {
						nb10++;
					} else if (e <= 50u) {
						nb50++;
					} else {
						nbhi++;
					}
				}
			}
			prev = now;
			got = 1u;
		}
		k_timer_stop(&scan_timer);
		printk("  interval_us min=%u avg=%lu max=%u spread=%u misses=%u\n",
		       dmin, sum / 499u, dmax, dmax - dmin, misses);
		printk("  buckets_us <=1:%u <=5:%u <=10:%u <=50:%u >50:%u\n",
		       nb0, nb5, nb10, nb50, nbhi);
	}

	/* T6: feature snapshot Core 0 -> Core 1 through a seqlock, plus the
	 * reverse ring Core 1 -> Core 0 carrying {snapshot seq, payload sum}.
	 * For frame k the eight words sum to 136*k + 28, so the reader can
	 * prove the payload crossed intact without a side channel. */
	printk("\n[T6] feature snapshot + reverse ring, 200 frames\n");
	{
		unsigned int written = 0u, read_back = 0u, seq_err = 0u, sum_err = 0u;
		unsigned int last_seq = 0u;
		int f;

		for (f = 0; f < 200; f++) {
			int w;

			SH_SNAP_SEQ = SH_SNAP_SEQ + 1u;	/* odd: writing */
			__asm volatile("dmb sy" ::: "memory");
			for (i = 0; i < SH_SNAP_WORDS; i++) {
				SH_SNAP(i) = (int)(f * 17u) + (int)i;
			}
			__asm volatile("dmb sy" ::: "memory");
			SH_SNAP_SEQ = SH_SNAP_SEQ + 1u;	/* even: stable */
			written++;

			for (w = 0; w < 20; w++) {
				while (SH_RX_TAIL != SH_RX_HEAD) {
					unsigned int t = SH_RX_TAIL;
					unsigned int rseq = SH_RX_SEQ(t);
					unsigned int rsum = SH_RX_VAL(t);

					__asm volatile("dmb sy" ::: "memory");
					SH_RX_TAIL = t + 1u;
					read_back++;
					if (rseq <= last_seq) {
						seq_err++;
					}
					last_seq = rseq;
					if (rseq >= 2u) {
						unsigned int k = (rseq >> 1) - 1u;

						if (rsum != (136u * k + 28u)) {
							sum_err++;
						}
					}
				}
				k_msleep(1);
			}
		}
		printk("  written=%u seen_by_c1=%u pushed=%u torn=%u\n",
		       written, SH_V_SNAP_SEEN, SH_V_RX_PUSHED, SH_V_SNAP_TORN);
		printk("  read_back=%u seq_err=%u sum_err=%u\n",
		       read_back, seq_err, sum_err);
	}
	printk("\n=== m2 + m3 ===\n");
	printk("alive=%d applied_total=%u\n", (SH_MAGIC == MAGIC_ALIVE) ? 1 : 0, SH_APPLIED);

	/* Keep the counters visible: the host may attach after the summary has
	 * already gone out, and a one-shot print cannot be recovered without
	 * reflashing. One line every 2 s costs nothing. */
	/* 把 core1 调度器不动的原因摊开：SysTick 有没有被武装、PendSV 有没有挂起、
	 * SysTick 与 PendSV 的优先级是否被 BASEPRI 挡住。这些是 SCS 寄存器，
	 * core0 处于 Secure 态可以直接读。 */
	for (;;) {
		k_msleep(2000);
		m7b_poll();
		printk("[scs] csr=0x%08x rvr=%u cvr=%u icsr=0x%08x shpr3=0x%08x primask=%u basepri=%u\n",
		       (unsigned int)SysTick->CTRL, (unsigned int)SysTick->LOAD,
		       (unsigned int)SysTick->VAL, (unsigned int)SCB->ICSR,
		       (unsigned int)(*(volatile uint32_t *)0xE000ED20u),
		       (unsigned int)__get_PRIMASK(), (unsigned int)__get_BASEPRI());
		printk("[scs1] pre  csr=0x%08x rvr=%u cvr=%u icsr=0x%08x shpr3=0x%08x pri=%u/%u\n",
		       SH_SCS_PRE(0), SH_SCS_PRE(1), SH_SCS_PRE(2),
		       SH_SCS_PRE(3), SH_SCS_PRE(4), SH_SCS_PRE(5), SH_SCS_PRE(6));
		printk("[scs1] post csr=0x%08x rvr=%u cvr=%u icsr=0x%08x shpr3=0x%08x pri=%u/%u\n",
		       SH_SCS_POST(0), SH_SCS_POST(1), SH_SCS_POST(2),
		       SH_SCS_POST(3), SH_SCS_POST(4), SH_SCS_POST(5), SH_SCS_POST(6));
		printk("[ticks] proc1_ctrl=0x%08x cnt0=%u cnt1=%u\n",
		       SH_TICKS_CTRL, SH_TICKS_CNT0, SH_TICKS_CNT1);
		{
			static uint32_t last_up;
			if ((k_uptime_get_32() / 1000u) - last_up >= 3u) {
				last_up = (k_uptime_get_32() / 1000u);
				(void)flashlog_append(last_up, SH_V_APP_TICKS, SH_SCHED_MAX,
				                      SH_SCHED_MIN, SH_V_SNAP_TORN, SH_V_ERROR);
			}
		}
		printk("[hb] snap_seen=%u pushed=%u torn=%u ticks=%u runs=%u jit_min=%u jit_max=%u uptime=%u log_full=%u flash_skips=%u\n",
		       SH_V_SNAP_SEEN, SH_V_RX_PUSHED, SH_V_SNAP_TORN,
		       SH_V_APP_TICKS, SH_TASK_RUNS, SH_SCHED_MIN, SH_SCHED_MAX,
		       (unsigned int)k_uptime_get_32(), (unsigned)flashlog_full(),
		       (unsigned)flashlog_skipped());
	}
	return 0;
}


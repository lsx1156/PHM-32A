/* flashlog.c —— 片上 Flash 日志环（V1：只编程、不擦除）
 *
 * 依据：RP2350 的 flash_range_program 由 bootrom 实现，调用期间 XIP 由 bootrom 接管，
 * 因此调用者的代码可以留在 flash 里；数据缓冲必须位于 RAM。
 * V1 先把 64 KB 的空白 storage 区顺序写满（1024 条 × 2 min = 34 h），
 * 暂不做扇区擦除——擦除会长时间停 XIP，需要核 1 配合停车，留到 V2。
 */
#include <zephyr/kernel.h>
#include <zephyr/toolchain.h>
#include <stddef.h>
#include <stdint.h>

/* pico-sdk bootrom flash API（pico_flash 库） */
void flash_range_erase(uint32_t flash_offs, size_t count);
void flash_range_program(uint32_t flash_offs, const uint8_t *data, size_t count);
#include <hardware/sync.h>

#define XIP_BASE      0x10000000u
#define LOG_OFF       0xFF0000u          /* 与 overlay 的 storage_partition 对齐 */
#define LOG_SIZE      0x10000u           /* 64 KB */
#define REC_SIZE      64u
#define REC_MAX       (LOG_SIZE / REC_SIZE)
#define LOG_MAGIC     0x50484D31u

struct logrec {
	uint32_t magic;
	uint32_t seq;
	uint32_t uptime_s;
	uint32_t ticks;
	uint32_t jit_max;
	uint32_t jit_min;
	uint32_t torn;
	uint32_t err;
};

static struct logrec g_rec __attribute__((aligned(4)));
static uint32_t g_next_slot;

static inline const struct logrec *slot_ptr(uint32_t i)
{
	return (const struct logrec *)(XIP_BASE + LOG_OFF + i * REC_SIZE);
}

/* 由 bootrom 完成编程；关中断以免调度器在 XIP 停顿时切换 */
static int __noinline log_program(uint32_t slot, const struct logrec *r)
{
	int key = irq_lock();

	flash_range_program(LOG_OFF + slot * REC_SIZE, (const uint8_t *)r, REC_SIZE);
	irq_unlock(key);
	return 0;
}

uint32_t flashlog_scan(uint32_t *last_uptime, uint32_t *last_seq)
{
	uint32_t i, best = 0xFFFFFFFFu, maxseq = 0, up = 0;

	for (i = 0; i < REC_MAX; i++) {
		const struct logrec *r = slot_ptr(i);

		if (r->magic != LOG_MAGIC) {
			continue;
		}
		if (r->seq >= maxseq) {
			maxseq = r->seq;
			up = r->uptime_s;
		}
	}
	for (i = 0; i < REC_MAX; i++) {
		if (slot_ptr(i)->magic != LOG_MAGIC) {
			best = i;
			break;
		}
	}
	g_next_slot = (best == 0xFFFFFFFFu) ? 0 : best;
	if (last_uptime != NULL) { *last_uptime = up; }
	if (last_seq != NULL) { *last_seq = maxseq; }
	return g_next_slot;
}

int flashlog_append(uint32_t uptime_s, uint32_t ticks, uint32_t jit_max,
		    uint32_t jit_min, uint32_t torn, uint32_t err)
{
	if (g_next_slot >= REC_MAX) {
		return -1;
	}
	g_rec.magic = LOG_MAGIC;
	g_rec.seq = g_next_slot;
	g_rec.uptime_s = uptime_s;
	g_rec.ticks = ticks;
	g_rec.jit_max = jit_max;
	g_rec.jit_min = jit_min;
	g_rec.torn = torn;
	g_rec.err = err;
	printk("[flog] try slot=%u\n", (unsigned)g_next_slot);
	log_program(g_next_slot, &g_rec);
	printk("[flog] wr slot=%u rd=%08x\n", (unsigned)g_next_slot,
	       (unsigned)(*(volatile uint32_t *)(XIP_BASE + LOG_OFF + g_next_slot * REC_SIZE)));

	g_next_slot++;
	return 0;
}

uint32_t flashlog_next_slot(void)
{
	return g_next_slot;
}

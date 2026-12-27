/*
 * 片内 Flash：事件环形日志 + 参数块（A/B 双页）
 *
 * 关键约束（RP2350 bootrom flash_range_program）：
 *   - 偏移必须 256 B 对齐，长度必须是 256 B 的整数倍；
 *   - 调用期间关中断，返回后必须 flash_flush_cache()。
 * 早期版本按“记录序号 × 64 B”直接算地址，页内偏移非 0 时调用未对齐的
 * programming，表现为写几页后回读 0 并停机。此处统一按页号换算。
 */
#include <zephyr/kernel.h>
#include <zephyr/storage/flash_map.h>
#include <string.h>
#include "phm_shared.h"

void flash_range_erase(uint32_t flash_offs, size_t count);
void flash_range_program(uint32_t flash_offs, const uint8_t *data, size_t count);
void flash_flush_cache(void);

#define LOG_BASE      FIXED_PARTITION_OFFSET(storage_partition)
#define XIP_BASE      0x10000000u

#define SECTOR_SIZE   0x1000u          /* 4 KB erase */
#define LOG_SIZE      0xE000u          /* 56 KB → 14 sectors */
#define PARAM_OFF     0xE000u          /* 最后 8 KB：两个 4 KB 参数页 A/B */

#define REC_SIZE      64u
#define REC_PER_PAGE  4u               /* 4 × 64 B = 256 B */
#define REC_MAX       (LOG_SIZE / REC_SIZE)
#define PAGE_MAX      (LOG_SIZE / 256u)

#define LOG_MAGIC     0x50484D31u
#define PARAM_MAGIC   0x50484D50u
#define PARAM_VER     1u
#define PARAM_NVALS   16u

struct logrec {
	uint32_t magic;
	uint32_t seq;
	uint32_t uptime_s;
	uint32_t ticks;
	uint32_t jit_max;
	uint32_t jit_min;
	uint32_t torn;
	uint32_t err;
} __packed;

struct pblk {
	uint32_t magic;
	uint32_t ver;
	uint32_t seq;
	uint32_t crc;
	int32_t  vals[PARAM_NVALS];
} __packed;

static struct logrec g_rec;
static struct logrec g_page[REC_PER_PAGE];
static uint32_t g_page_fill;
static uint32_t g_next_slot;
static int g_log_full_warned;
static uint32_t g_flash_skips;   /* issue #2 N7：等不到 Core1 停核 ACK 而放弃的擦写次数 */

static inline const struct logrec *slot_ptr(uint32_t i)
{
	return (const struct logrec *)(XIP_BASE + LOG_BASE + i * REC_SIZE);
}

static inline const struct pblk *pblk_ptr(uint32_t page)
{
	return (const struct pblk *)(XIP_BASE + LOG_BASE + PARAM_OFF + page * SECTOR_SIZE);
}


/* ---- 跨核停核握手 ----
 * 核 0 擦写片内 flash 时 XIP 会短暂关闭，核 1 若仍在取指 flash 就会取到
 * 总线错误（此前表现为日志写几页后 alive=0）。协议：核 0 置 BUSY，等核 1
 * 在自己的 RAM 停核函数里置 ACK，才允许擦写；结束后清 BUSY 并等 ACK 归零。
 * 核 1 尚未启动（开机自检阶段，SH_V_DONE == 0）时 ACK 不会到来，此时没有取指
 * 冲突，超时后照常继续；核 1 已在跑却等不到 ACK（20 ms）则放弃本次擦写并累加
 * 错误计数——证据可以缺，不能带病硬闯（issue #2 N7）。
 */
static int flash_busy_begin(void)
{
	int i;

	SH_V_FLASH_ACK = 0u;
	SH_V_FLASH_BUSY = 1u;

	for (i = 0; i < 20000; i++) {
		if (SH_V_FLASH_ACK != 0u) {
			return 0;
		}
		k_busy_wait(1);
	}
	if (SH_V_DONE == 0u) {
		return 0;   /* 开机自检阶段，Core1 还没起来 */
	}
	/* Core1 已在运行却没有停核确认：不碰 flash，撤销请求并记一次跳过 */
	SH_V_FLASH_BUSY = 0u;
	g_flash_skips++;
	printk("[flog] park timeout, skip flash op (skips=%u)\n", (unsigned)g_flash_skips);
	return -1;
}

static void flash_busy_end(void)
{
	int i;

	SH_V_FLASH_BUSY = 0u;
	for (i = 0; i < 20000; i++) {
		if (SH_V_FLASH_ACK == 0u) {
			return;
		}
		k_busy_wait(1);
	}
}

static uint32_t crc32(const void *buf, size_t len)
{
	const uint8_t *p = buf;
	uint32_t c = 0xFFFFFFFFu;

	while (len--) {
		c ^= *p++;
		for (int k = 0; k < 8; k++) {
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
		}
	}
	return ~c;
}

/* 写一整页（256 B）。slot 必须页对齐，否则直接拒绝，绝不把非对齐地址交给 bootrom。 */
static int log_program_page(uint32_t page)
{
	int key;

	if (page >= PAGE_MAX) {
		return -1;
	}

	if (flash_busy_begin() != 0) {
		return -1;
	}
	key = irq_lock();
	flash_range_program(LOG_BASE + page * 256u, (const uint8_t *)g_page, 256u);
	flash_flush_cache();
	irq_unlock(key);
	flash_busy_end();

	return 0;
}

uint32_t flashlog_scan(uint32_t *last_uptime, uint32_t *last_seq)
{
	uint32_t i, valid = 0, maxseq = 0, up = 0;

	for (i = 0; i < REC_MAX; i++) {
		const struct logrec *r = slot_ptr(i);

		if (r->magic != LOG_MAGIC) {
			continue;
		}
		/* issue #2 N8：seq 必须等于槽位号。掉电半页编程可能留下 magic 有效而
		 * seq 为 0xFF 的残记录，不校验会把续写点顶到 REC_MAX（日志假满）。 */
		if (r->seq != i) {
			continue;
		}
		valid++;
		if (r->seq >= maxseq) {
			maxseq = r->seq;
			up = r->uptime_s;
		}
	}

	if (valid == 0u) {
		g_next_slot = 0;
		if (flash_busy_begin() == 0) {
			int key = irq_lock();

			flash_range_erase(LOG_BASE, LOG_SIZE);
			flash_flush_cache();
			irq_unlock(key);
			flash_busy_end();
		}
	} else {
		/* 从最大序号之后继续，并向上取整到页边界：部分写满的页整页丢弃，
		 * 否则下一次 flush 会落在页内偏移上（历史故障点）。 */
		uint32_t next = maxseq + 1u;

		g_next_slot = ((next + REC_PER_PAGE - 1u) / REC_PER_PAGE) * REC_PER_PAGE;
		if (g_next_slot >= REC_MAX) {
			g_next_slot = REC_MAX;
		}
	}

	g_page_fill = 0;
	if (last_uptime != NULL) {
		*last_uptime = up;
	}
	if (last_seq != NULL) {
		*last_seq = maxseq;
	}
	return g_next_slot;
}

int flashlog_append(uint32_t uptime_s, uint32_t ticks, uint32_t jit_max,
		    uint32_t jit_min, uint32_t torn, uint32_t err)
{
	if (g_next_slot >= REC_MAX) {
		/* 日志区写满（896 条 x 64 B / 56 KB）。调用方过去 (void) 丢弃了 -1，
		 * 长稳测试的落盘证据会静默中断，所以这里只告警一次并让 [hb] 能读到状态。 */
		if (g_log_full_warned == 0) {
			g_log_full_warned = 1;
			printk("[flog] full: reached REC_MAX=%u, further records dropped\n",
			       (unsigned)REC_MAX);
		}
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

	g_page[g_page_fill] = g_rec;
	g_page_fill++;
	g_next_slot++;

	if (g_page_fill == REC_PER_PAGE) {
		uint32_t page = (g_next_slot / REC_PER_PAGE) - 1u;

		if (log_program_page(page) == 0) {
			printk("[flog] wr page=%u slot=%u rd=%08x\n", (unsigned)page,
			       (unsigned)(page * REC_PER_PAGE),
			       (unsigned)(*(volatile uint32_t *)(XIP_BASE + LOG_BASE + page * 256u)));
		} else {
			printk("[flog] skip unaligned page=%u\n", (unsigned)page);
		}
		g_page_fill = 0;
	}
	return 0;
}

uint32_t flashlog_next_slot(void)
{
	return g_next_slot;
}

int flashlog_full(void)
{
	return (g_next_slot >= REC_MAX) ? 1 : 0;
}

/* 等不到 Core1 停核确认而放弃的擦写次数（issue #2 N7） */
uint32_t flashlog_skipped(void)
{
	return g_flash_skips;
}

/* ---------------- 参数块：A/B 两扇区，扇区内按 256 B 槽位追加 ----------------
 *
 * 旧做法每次保存都把整扇区擦掉再写，XIP 关闭约 33 ms，Core 1 的 10 ms 节拍丢 2 拍。
 * 现在：同一扇区内顺次写下一个空槽（只 program，不 erase），扇区 16 个槽写满后才
 * 擦另一个扇区、从槽 0 重新开始。保存一次通常只剩 program 的几毫秒。
 * 读取仍是「所有有效槽里 seq 最大的那块」；任何时刻至少有一个完整有效块。
 */
#define PARAM_SLOTS   (SECTOR_SIZE / 256u)   /* 每扇区 16 个 256 B 槽 */

static inline const struct pblk *param_slot(uint32_t sector, uint32_t slot)
{
	return (const struct pblk *)((const uint8_t *)pblk_ptr(sector) + slot * 256u);
}

static bool param_slot_ok(const struct pblk *p)
{
	return (p->magic == PARAM_MAGIC) && (p->ver == PARAM_VER) &&
	       (p->crc == (crc32(p->vals, sizeof(p->vals)) ^ (p->seq * 2654435761u)));
}

/* 找最新有效参数块；sector/slot 出参可传 NULL */
static const struct pblk *param_find_best(uint32_t *sector_out, uint32_t *slot_out)
{
	const struct pblk *best = NULL;
	uint32_t best_sec = 0u, best_slot = 0u;
	uint32_t sec, sl;

	for (sec = 0u; sec < 2u; sec++) {
		for (sl = 0u; sl < PARAM_SLOTS; sl++) {
			const struct pblk *p = param_slot(sec, sl);

			if (!param_slot_ok(p)) {
				continue;
			}
			if (best == NULL || p->seq > best->seq) {
				best = p;
				best_sec = sec;
				best_slot = sl;
			}
		}
	}
	if (sector_out != NULL) {
		*sector_out = best_sec;
	}
	if (slot_out != NULL) {
		*slot_out = best_slot;
	}
	return best;
}

int flashparam_load(int32_t *vals, uint32_t *seq_out)
{
	const struct pblk *best = param_find_best(NULL, NULL);

	if (best == NULL) {
		return -1;
	}
	if (vals != NULL) {
		memcpy(vals, best->vals, sizeof(best->vals));
	}
	if (seq_out != NULL) {
		*seq_out = best->seq;
	}
	return 0;
}

int flashparam_save(const int32_t *vals, uint32_t seq)
{
	static uint8_t g_param_page[256];   /* 256 B 对齐的烧写镜像（结构体只有 76 B） */
	struct pblk blk;
	uint32_t best_sec = 0u, best_slot = 0u;
	const struct pblk *best = param_find_best(&best_sec, &best_slot);
	uint32_t target_sec, target_slot;
	bool need_erase = false;
	int key;
	uint32_t t0, t1, t2, t3, t4;

	memset(&blk, 0xFF, sizeof(blk));
	blk.magic = PARAM_MAGIC;
	blk.ver = PARAM_VER;
	blk.seq = seq;
	if (vals != NULL) {
		memcpy(blk.vals, vals, sizeof(blk.vals));
	}
	blk.crc = crc32(blk.vals, sizeof(blk.vals)) ^ (blk.seq * 2654435761u);

	memset(g_param_page, 0xFF, sizeof(g_param_page));
	memcpy(g_param_page, &blk, sizeof(blk));

	if (best == NULL) {
		target_sec = 0u;
		target_slot = 0u;
		need_erase = true;
	} else {
		/* 找当前扇区里最后一个「用过」的槽（magic 不是 FF 就算），下一格追加 */
		uint32_t last_used = best_slot;
		uint32_t sl;

		for (sl = best_slot + 1u; sl < PARAM_SLOTS; sl++) {
			if (param_slot(best_sec, sl)->magic != 0xFFFFFFFFu) {
				last_used = sl;
			}
		}
		if (last_used + 1u < PARAM_SLOTS) {
			target_sec = best_sec;
			target_slot = last_used + 1u;
		} else {
			target_sec = best_sec ^ 1u;   /* 本扇区满：另一个扇区整扇擦、从槽 0 写 */
			target_slot = 0u;
			need_erase = true;
		}
	}

	/* 时序探针：(wait_ack / erase / prog / flush / total) */
	t0 = k_cycle_get_32();
	if (flash_busy_begin() != 0) {
		return -1;   /* 未停核，放弃本次保存，旧参数块仍然有效 */
	}
	t1 = k_cycle_get_32();
	key = irq_lock();
	if (need_erase) {
		flash_range_erase(LOG_BASE + PARAM_OFF + target_sec * SECTOR_SIZE, SECTOR_SIZE);
	}
	t2 = k_cycle_get_32();
	flash_range_program(LOG_BASE + PARAM_OFF + target_sec * SECTOR_SIZE + target_slot * 256u,
			    g_param_page, sizeof(g_param_page));
	t3 = k_cycle_get_32();
	flash_flush_cache();
	t4 = k_cycle_get_32();
	irq_unlock(key);
	flash_busy_end();
	printk("[param-t] erase=%u prog=%u flush=%u total=%u us sec=%u slot=%u%s\n",
	       k_cyc_to_us_floor32(t2 - t1), k_cyc_to_us_floor32(t3 - t2),
	       k_cyc_to_us_floor32(t4 - t3), k_cyc_to_us_floor32(t4 - t0),
	       target_sec, target_slot, need_erase ? " (erased)" : "");

	return 0;
}

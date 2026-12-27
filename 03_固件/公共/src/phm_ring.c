/**
 * @file    phm_ring.c
 * @brief   单生产者单消费者字节环形缓冲实现。
 */
#include "phm_ring.h"

#include <string.h>

/* issue #2 N5：volatile 只约束编译器顺序，约束不了 ARM 的写缓冲。
 * 单生产者/单消费者环在跨核使用时，发布 head/tail 之前必须有 DMB，
 * 否则消费者可能先看到指针、后看到数据（或反之覆盖仍在读的缓冲）。
 * 主机测试编译时退回 C11 的 seq_cst 栅栏。 */
#if defined(__arm__) || defined(__aarch64__)
#define PHM_RING_DMB() __asm volatile("dmb sy" ::: "memory")
#else
#include <stdatomic.h>
#define PHM_RING_DMB() atomic_thread_fence(memory_order_seq_cst)
#endif

void phm_ring_init(phm_ring_t *r, uint8_t *buf, uint32_t cap)
{
    r->buf = buf;
    r->cap = cap;
    r->head = 0u;
    r->tail = 0u;
    r->dropped = 0u;
    /* 容量必须是 2 的幂（下标用 &(cap-1) 取模）。传错时把容量置 0：
       后续 write/read/peek 全部安全地拒绝，而不是越界踩内存。 */
    if ((cap == 0u) || ((cap & (cap - 1u)) != 0u)) {
        r->cap = 0u;
        r->buf = (uint8_t *)0;
    }
}

void phm_ring_reset(phm_ring_t *r)
{
    r->head = 0u;
    r->tail = 0u;
    r->dropped = 0u;
}

uint32_t phm_ring_used(const phm_ring_t *r)
{
    return (uint32_t)(r->head - r->tail);
}

uint32_t phm_ring_space(const phm_ring_t *r)
{
    return r->cap - phm_ring_used(r);
}

static uint32_t ring_copy_out(const phm_ring_t *r, uint32_t pos, void *dst, uint32_t len)
{
    uint32_t first = r->cap - (pos & (r->cap - 1u));
    uint8_t *out = (uint8_t *)dst;

    if (first > len) {
        first = len;
    }
    (void)memcpy(out, &r->buf[pos & (r->cap - 1u)], first);
    if (len > first) {
        (void)memcpy(&out[first], &r->buf[0], len - first);
    }
    return len;
}

uint32_t phm_ring_write(phm_ring_t *r, const void *src, uint32_t len)
{
    uint32_t space = phm_ring_space(r);
    uint32_t pos;
    uint32_t first;
    const uint8_t *in = (const uint8_t *)src;

    if (len > space) {
        /* 整段拒绝，防止上游把一帧拆成两半导致下游解析错位。
           被丢弃的是整帧 len 字节，不是 len-space（space 那部分也一起没写进去）。 */
        r->dropped += len;
        return 0u;
    }
    pos = r->head;
    first = r->cap - (pos & (r->cap - 1u));
    if (first > len) {
        first = len;
    }
    (void)memcpy(&r->buf[pos & (r->cap - 1u)], in, first);
    if (len > first) {
        (void)memcpy(&r->buf[0], &in[first], len - first);
    }
    PHM_RING_DMB();     /* 数据写完之后再发布 head */
    r->head = pos + len;
    return len;
}

uint32_t phm_ring_read(phm_ring_t *r, void *dst, uint32_t len)
{
    uint32_t used = phm_ring_used(r);

    if (len > used) {
        len = used;
    }
    if (len == 0u) {
        return 0u;
    }
    PHM_RING_DMB();     /* 先看到 head，再读数据（acquire） */
    (void)ring_copy_out(r, r->tail, dst, len);
    PHM_RING_DMB();     /* 读完数据再推 tail，生产者才能覆盖这段缓冲 */
    r->tail += len;
    return len;
}

uint32_t phm_ring_peek(const phm_ring_t *r, void *dst, uint32_t len)
{
    uint32_t used = phm_ring_used(r);

    if (len > used) {
        len = used;
    }
    if (len == 0u) {
        return 0u;
    }
    PHM_RING_DMB();     /* acquire：与 write 侧的发布屏障配对 */
    return ring_copy_out(r, r->tail, dst, len);
}

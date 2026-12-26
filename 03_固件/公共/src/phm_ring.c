/**
 * @file    phm_ring.c
 * @brief   单生产者单消费者字节环形缓冲实现。
 */
#include "phm_ring.h"

#include <string.h>

void phm_ring_init(phm_ring_t *r, uint8_t *buf, uint32_t cap)
{
    r->buf = buf;
    r->cap = cap;
    r->head = 0u;
    r->tail = 0u;
    r->dropped = 0u;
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
    (void)ring_copy_out(r, r->tail, dst, len);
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
    return ring_copy_out(r, r->tail, dst, len);
}

/**
 * @file    phm_ring.h
 * @brief   单生产者单消费者字节环形缓冲（免锁）。
 *
 * 生产者只写 head，消费者只写 tail，32 位无符号减法在回绕时仍然正确，
 * 因此两个上下文之间不需要任何互斥原语。使用者必须保证"一个核只调写、
 * 另一个核只调读"，这也是《架构设计规范》3.2 条的要求。
 */
#ifndef PHM_RING_H
#define PHM_RING_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint8_t *buf;
    uint32_t cap;          /* 容量，必须是 2 的幂 */
    volatile uint32_t head; /* 生产者推进 */
    volatile uint32_t tail; /* 消费者推进 */
    volatile uint32_t dropped; /* 因空间不足被丢弃的字节数 */
} phm_ring_t;

void     phm_ring_init(phm_ring_t *r, uint8_t *buf, uint32_t cap);
void     phm_ring_reset(phm_ring_t *r);
uint32_t phm_ring_used(const phm_ring_t *r);
uint32_t phm_ring_space(const phm_ring_t *r);

/* 写入 len 字节，返回实际写入量（<= len）。空间不足时整段不写，避免半帧。 */
uint32_t phm_ring_write(phm_ring_t *r, const void *src, uint32_t len);

/* 读取 len 字节，返回实际读出量。 */
uint32_t phm_ring_read(phm_ring_t *r, void *dst, uint32_t len);

/* 窥视但不消费，用于"整帧齐了再取"的场景。 */
uint32_t phm_ring_peek(const phm_ring_t *r, void *dst, uint32_t len);

#endif /* PHM_RING_H */

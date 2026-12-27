/**
 * @file    phm_plc_vm.c
 * @brief   附加逻辑虚拟机（PHM-IL v1.0）实现：纯逻辑、无平台依赖、无动态内存。
 */
#include "phm_plc_vm.h"

#include <string.h>

static uint32_t vm_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void phm_vm_init(phm_vm_t *vm)
{
    if (vm == NULL) {
        return;
    }
    (void)memset(vm, 0, sizeof(*vm));
}

void phm_vm_reset(phm_vm_t *vm)
{
    if (vm == NULL) {
        return;
    }
    vm->fault = 0u;
    vm->acc = 0u;
    vm->x_image = 0u;
    vm->y_base = 0u;
    vm->s_image = 0u;
    vm->y_image = 0u;
    vm->m = 0u;
    (void)memset(vm->t, 0, sizeof(vm->t));
    (void)memset(vm->c, 0, sizeof(vm->c));
}

uint32_t phm_vm_load(phm_vm_t *vm, const uint8_t *image, uint32_t len)
{
    uint32_t rc;

    if (vm == NULL) {
        return PHM_PROG_ERR_LENGTH;
    }
    rc = phm_prog_validate(image, len);
    if (rc != PHM_PROG_OK) {
        return rc;
    }

    vm->code = image + PHM_PROG_HEADER_SIZE;
    /* code_len 取自已校验的头的小端字段，不依赖结构体布局 */
    vm->code_len = vm_le32(image + 8u);
    vm->loaded = 1u;
    phm_vm_reset(vm);
    return PHM_PROG_OK;
}

static bool vm_read_bit(const phm_vm_t *vm, uint16_t a)
{
    if (a < 16u) {
        return ((vm->x_image >> a) & 1u) != 0u;
    }
    if ((a >= PHM_BIT_Y_BASE) && (a < PHM_BIT_Y_BASE + 16u)) {
        return ((vm->y_image >> (a - PHM_BIT_Y_BASE)) & 1u) != 0u;
    }
    if ((a >= PHM_BIT_M_BASE) && (a < PHM_BIT_M_BASE + 64u)) {
        return ((vm->m >> (a - PHM_BIT_M_BASE)) & 1u) != 0u;
    }
    if ((a >= PHM_BIT_S_BASE) && (a < PHM_BIT_S_BASE + 8u)) {
        return ((vm->s_image >> (a - PHM_BIT_S_BASE)) & 1u) != 0u;
    }
    if ((a >= PHM_BIT_T_BASE) && (a < PHM_BIT_T_BASE + 8u)) {
        return vm->t[a - PHM_BIT_T_BASE].done != 0u;
    }
    if ((a >= PHM_BIT_C_BASE) && (a < PHM_BIT_C_BASE + 8u)) {
        return vm->c[a - PHM_BIT_C_BASE].done != 0u;
    }
    return false;
}

static void vm_write_bit(phm_vm_t *vm, uint16_t a, bool v)
{
    if (a == PHM_BIT_Y3) {
        if (v) {
            vm->y_image |= 0x0008u;
        } else {
            vm->y_image &= ~0x0008u;
        }
        return;
    }
    if ((a >= PHM_BIT_M_BASE) && (a < PHM_BIT_M_BASE + 64u)) {
        uint64_t mask = (uint64_t)1u << (a - PHM_BIT_M_BASE);
        if (v) {
            vm->m |= mask;
        } else {
            vm->m &= ~mask;
        }
    }
}

uint16_t phm_vm_scan(phm_vm_t *vm, uint16_t x_image, uint8_t s_image, uint16_t y_base)
{
    uint32_t i;

    if (vm == NULL) {
        return (uint16_t)(y_base & 0x0007u);
    }

    vm->x_image = x_image;
    vm->s_image = s_image;
    vm->y_base = (uint16_t)(y_base & 0x0007u);
    vm->y_image = vm->y_base;            /* 基础联锁位原样直通，bit3 清 0 起算 */

    if ((vm->loaded == 0u) || (vm->code == NULL)) {
        return (uint16_t)vm->y_image;
    }
    if (vm->fault != 0u) {
        vm->y_image &= ~0x0008u;
        return (uint16_t)vm->y_image;
    }

    for (i = 0u; i < vm->code_len; i++) {
        uint32_t w = vm_le32(vm->code + i * 4u);
        uint8_t op = PHM_INS_OP(w);
        uint8_t n = PHM_INS_N(w);
        uint16_t a = PHM_INS_A(w);

        switch (op) {
        case PHM_OP_NOP:
            break;

        case PHM_OP_LD:
            vm->acc = vm_read_bit(vm, a) ? 1u : 0u;
            break;
        case PHM_OP_LDN:
            vm->acc = vm_read_bit(vm, a) ? 0u : 1u;
            break;
        case PHM_OP_AND:
            vm->acc = (uint8_t)(vm->acc & (vm_read_bit(vm, a) ? 1u : 0u));
            break;
        case PHM_OP_ANDN:
            vm->acc = (uint8_t)(vm->acc & (vm_read_bit(vm, a) ? 0u : 1u));
            break;
        case PHM_OP_OR:
            vm->acc = (uint8_t)(vm->acc | (vm_read_bit(vm, a) ? 1u : 0u));
            break;
        case PHM_OP_ORN:
            vm->acc = (uint8_t)(vm->acc | (vm_read_bit(vm, a) ? 0u : 1u));
            break;

        case PHM_OP_OUT:
            vm_write_bit(vm, a, vm->acc != 0u);
            break;
        case PHM_OP_SET:
            if (vm->acc != 0u) {
                vm_write_bit(vm, a, true);
            }
            break;
        case PHM_OP_RST:
            if (vm->acc != 0u) {
                vm_write_bit(vm, a, false);
            }
            break;

        case PHM_OP_TON: {
            phm_vm_ton_t *t = &vm->t[n & 0x07u];
            t->preset = a;
            if (vm->acc != 0u) {
                if (t->elapsed < a) {
                    t->elapsed++;
                }
                t->done = (t->elapsed >= a) ? 1u : 0u;
            } else {
                t->elapsed = 0u;
                t->done = 0u;
            }
            break;
        }

        case PHM_OP_CTU: {
            phm_vm_ctu_t *c = &vm->c[n & 0x07u];
            c->preset = a;
            if ((vm->acc != 0u) && (c->prev == 0u)) {
                if (c->count < 0xFFFFu) {
                    c->count++;
                }
            }
            c->prev = (vm->acc != 0u) ? 1u : 0u;
            c->done = (c->count >= a) ? 1u : 0u;
            break;
        }

        case PHM_OP_RST_T:
            if (vm->acc != 0u) {
                vm->t[n & 0x07u].elapsed = 0u;
                vm->t[n & 0x07u].done = 0u;
            }
            break;

        case PHM_OP_RST_C:
            if (vm->acc != 0u) {
                vm->c[n & 0x07u].count = 0u;
                vm->c[n & 0x07u].done = 0u;
                vm->c[n & 0x07u].prev = 0u;
            }
            break;

        case PHM_OP_END:
            goto done;

        default:
            vm->fault = 1u;
            goto done;
        }
    }

done:
    if (vm->fault != 0u) {
        vm->y_image &= ~0x0008u;
    }
    return (uint16_t)vm->y_image;
}

/**
 * @file    phm_plc.c
 * @brief   软 PLC 扫描实现。
 *
 * 联锁规则（与说明书 S5/S6 页的安全链一致）：
 *   1. 急停或输出未使能时，输出映像全清零；
 *   2. ALARM 状态置 DO1，WARNING 置 DO2；
 *   3. DO3 为扫描心跳，每两次扫描翻转一次，供示波器测抖动；
 *   4. 任何情况下不得出现"报警已确认但继电器仍吸合"的组合。
 */
#include "phm_plc.h"

#include <string.h>

void phm_plc_init(phm_plc_t *plc)
{
    (void)memset(plc, 0, sizeof(*plc));
}

void phm_plc_set_inputs(phm_plc_t *plc, uint16_t raw_inputs)
{
    plc->di_image = (uint16_t)(raw_inputs & ((1u << PHM_DI_COUNT) - 1u));
}

uint16_t phm_plc_outputs(const phm_plc_t *plc)
{
    return plc->do_image;
}

void phm_plc_scan(phm_plc_t *plc, phm_state_t st, bool do_en, bool estop)
{
    uint16_t out = 0u;

    if ((do_en) && (!estop)) {
        if (st == PHM_ST_ALARM) {
            out |= PHM_DO_ALARM;
        } else if (st == PHM_ST_WARNING) {
            out |= PHM_DO_WARNING;
        }
        if ((plc->scan_count & 1u) == 0u) {
            out |= PHM_DO_HEARTBEAT;
        }
    }

    plc->do_image = out;
    plc->scan_count++;
}

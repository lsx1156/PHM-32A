; PHM-32A 附加逻辑示例程序（PHM-IL v1.0）
; 用途：演示 plc_dl.py asm/pack/validate 与主机单测；不是出厂默认程序。
;
; 逻辑说明（10 ms 一帧）：
;   1) 预警状态(S1) 且 DO_EN 允许(S3) 且 无急停(S4) → Y3(DO4) 输出；
;   2) 报警状态(S0) 持续 3 s（TON T0，K=300 拍）→ 内部继电器 M0 自锁，可经 Modbus 28..31 查看；
;   3) 外部复位输入 X1=1 → 清 M0；
;   4) DI1(X0) 状态镜像到 M1。
; 说明：基础联锁 DO1..DO3 仍由 phm_plc_scan 独占输出；VM 只能写 Y3 与 M0..M63。

LD   S1
AND  S3
ANDN S4
OUT  Y3

LD   S0
TON  T0, 300
LD   T0
SET  M0

LD   X1
RST  M0

LD   X0
OUT  M1

END

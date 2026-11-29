# v3.38.0 电池 CAN 数据分析与信号验证

## 分析样本

对本地 `can_capture/` 目录下 3 份实车连续抓包 CSV（`CAN_Research_Capture (1).csv` 528,317 帧、`CAN_Research_Capture (2).csv` 126,196 帧、`CAN_Research_Capture 2.csv` 406,201 帧）进行离线解析，并与社区 MIT 协议 DBC（`joshwardell/model3dbc` commit `c56c113c353d09b1a5dd57677461f02fe8b7c6ca` 中的 `Model3CAN.dbc`）逐信号交叉验证。

## 实车数据交叉验证结论

1. **物理总线归属**：所有电池/BMS 关键帧（`0x132`、`0x212`、`0x252`、`0x292`、`0x312`、`0x332`、`0x352`、`0x3F2`、`0x401`）均出现在 `BODY`（或 YL 拓扑的 `VEHICLE`）总线，固件中按 `p4CanRoleName(bus)` 过滤，避免混淆其他总线。
2. **高压总压与电流 (`0x132`, DLC >= 6)**：
   - 实车抓包中 `0x132` 长度为 6 字节（无第 7-8 字节的 `ChargeHoursRemaining132`），因此解析门槛定为 `dlc >= 6`。
   - `BattVoltage132`（bit 0..15, scale 0.01 V）：样本测得 `358.05 ~ 358.92 V`。
   - `SmoothBattCurrent132`（bit 16..31 signed, scale -0.1 A）与 `RawBattCurrent132`（bit 32..47 signed, scale -0.05 A, offset +822 A）：样本中静置/微负载测得 `0.0 ~ 1.2 A`，两者高度一致。样本没有标记充电/行驶/回馈阶段，因此 UI 只显示有符号电流/功率，不臆断符号代表充电或放电。
3. **SOC 与 BOL 能量 (`0x292`, DLC >= 8)**：
   - `SOCmin` / `SOCUI` / `SOCmax` / `SOCavg`（0.1 %）：样本中测得 `SOCUI = 72.8%`，`SOCavg = 72.3 ~ 72.4%`。
   - `BattBeginningOfLifeEnergy292`：样本中读数为 `51.3 kWh`（部分平台/配置下为出厂参考值，不单独作为健康度 SOH）。
4. **电池砖（brick，串联组）电压与极值 (`0x401`, DLC 8; `0x332`, mux 0/1)**：
   - `0x401` 按 `mux 0..35`（共 36 帧周期，覆盖 `Brick0..Brick107` 共 108 个 BMS 电压组）稳定上报，样本全部落在 `3.3194 ~ 3.3253 V`。这表示 BMS 上报的 brick/串联组电压，不声称是每个并联物理电芯的独立测量。注意 `mux 11` 在社区 DBC 中存在字节序交错（`Brick34, Brick33, Brick35`），解码器已按此映射处理。
   - `0x332 mux 1` 上报 BMS 统计的最高/最低砖电压及 1-based 编号（如 `min 3.320 V #64, max 3.322 V #11`），与相邻时间的 `0x401` 对应砖读数误差 `< 1 mV`。
   - `0x332 mux 0` 为电池包温度 min/max/avg，与现有 `preheat_pure.h` 一致。
5. **充放电/动能回收累计计数与功率限制 (`0x3F2`, `0x252`)**：
   - `0x3F2 mux 0..3` 分别上报 AC 充电、DC 充电、动能回收、驱动放电累计 kWh（样本显示累计 AC `9795.766 kWh`、DC `7139.147 kWh`、Regen `5746.651 kWh`、Drive `19422.772 kWh`）。
   - `0x252` 提供最大回馈功率与最大放电功率限制。
6. **关于健康度 SOH**：
   - 现有 CAN 抓包与 `Model3CAN.dbc` 中没有经实车验证的直接 SOH% 信号。为避免误导，Dashboard 与 API 明确标记 `sohAvailable = false`，不拿电芯压差或 BOL 能量冒充 SOH。

## 抓包与安全边界

- 电池监测与抓包**纯只读被动监听**，不发送任何 CAN 控制帧或 UDS 诊断请求。电芯/砖压差是电压平衡观察值，不等同于 SOH；固件不会生成未经验证的健康度百分比。
- 电池抓包环形缓冲（16,384 条，每条 18 字节，共 294,912 字节/288 KiB）在用户点击“开始抓包”时才尝试分配到 **PSRAM**，不预留启动时或内部 DRAM；若 PSRAM 空间不足，仅禁用抓包，不影响电池监测、网络启动或 CAN 控制功能。清空日志会释放该缓冲。
- 支持手动标记 `idle` / `charging` / `acceleration` / `regen` 阶段，导出包含原始十六进制帧与已解码物理量的 CSV（`/api/battery/capture.csv`）；导出时自动停止抓包并冻结环形日志，保证行序一致。
- `HARDWARE_VALIDATION = NOT_RUN`：未在真实 AP/车辆或电池 CAN 上验证动态充电、加速、回馈阶段；当前样本仅显示约 0–1.2 A 的静置/微负载电流。

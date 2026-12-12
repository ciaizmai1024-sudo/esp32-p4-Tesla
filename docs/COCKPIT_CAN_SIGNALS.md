# Cockpit 信号能力矩阵

证据：仓库 `battery_monitor_pure.h` / `battery_monitor.h`、原有 `r79FreshGearRawLocked()`、固定 [Model3CAN.dbc](https://github.com/joshwardell/model3dbc/blob/c56c113c353d09b1a5dd57677461f02fe8b7c6ca/Model3CAN.dbc)、本地合成及历史抓包。位号为 Intel/LE 的最低有效位，U 无符号、S 有符号。这里的 `PASS` 是离线代码或已有抓包一致性，不是本版真车验证。

| 字段 | 来源/ID | DBC / 位宽和换算 | 原始 → 工程值 / 周期 / 有效性 | 状态 |
|---|---|---|---|---|
| 车速 | 现有 BODY/VEHICLE 过滤，`0x257` | `DI_vehicleSpeed` 12:12 U ×0.08−40 km/h | 500–4094，另限 0–285 km/h；BODY 样本 20ms；≤500ms 新鲜、≤2s 可作延迟显示 | PASS（Host/样本）；NOT_TESTED 真车 |
| 挡位 | 原 profile `0x118` 主来源；`0x186` 仅允许的 profile 回退 | `DI_gear` 主来源 21:3 U ×1+0 enum；回退沿用现有 profile decoder，不由座舱重新解释 | 1=P、2=R、3=N、4=D；主源 DBC 10ms；沿用 `SUMMON_GEAR_FRESH_MS` | PASS（复用现有解码；本版仅 Host）；回退真车 NOT_TESTED |
| SOC | BODY/VEHICLE `0x292` | `SOCUI292` 10:10 U ×0.1% | 0–1000 → 0–100%；样本 100ms；≤5s | PASS（离线） |
| 总电压 | BODY/VEHICLE `0x132` | `BattVoltage132` 0:16 U ×0.01V | 20000–50000 → 200–500V；样本 10ms；≤5s | PASS（离线） |
| 平滑电流 | 同上 | `SmoothBattCurrent132` 16:16 S ×−0.1A | −32768–32767 → 3276.8 至 −3276.7A（编码范围，不是可用工况）；同包条件 | PASS（离线）；方向不作通用承诺 |
| BMS 有符号功率 | 同上 | 固件缓存 V×A，kW；不是独立 DBC 信号 | 同包条件；仅显示原符号，不用作实车驱动/回收或能量积分 | PASS（离线） |
| 温度 | BODY/VEHICLE `0x332` mux 0 | `BattBrickTempMax332` 16:8、`BattBrickTempMin332` 24:8、平均当前解码取 byte4 32:8（固定 DBC 名为 `BattBrickModelTMax332`，平均语义待核）均 U ×0.5−40°C | 0–255 → −40 至 87.5°C；样本帧 1s，子 mux 周期不同；≤5s | 最高/最低已暴露；平均语义 BLOCKED，返回 null |
| 砖组电压 | BODY/VEHICLE `0x401` | mux byte0；每帧三值 16:16、32:16、48:16 U ×0.1mV（mux 11 次序按现有 decoder） | 1–45000 → 0.1–4500mV，API 四舍五入；BODY 样本帧 20ms，单砖周期不同；≤5s；列表跨度取已观测最高索引，不等于配置数量 | PASS（离线）；最多由现有数组容量限制；砖组不是并联单体 |
| 砖组最高/最低/压差 | 新鲜 `0x401` 列表派生 | 无新 DBC；对非 null 列表取 min/max | mV，若不完整只代表当前可见样本 | PASS（离线） |
| LAT/LON 候选 | CHASSIS `0x04F`；BODY 亦见镜像 | `GPSLatitude04F` 0:28 S，`GPSLongitude04F` 28:28 S，×1e−6° | −134217728–134217727；地理边界另限纬 ±90、经 ±180；行驶样本 CHASSIS 60帧，周期中位 1000ms，60/60 非零且几何范围合法；CRS/失效标志未证实 | v3.38.19 实验性只读；API `crs:null`，前端默认假设 WGS‑84 |
| 定位精度候选 | CHASSIS `0x04F` | `GPSAccuracy04F` 57:7 U ×0.2m | 0–127 → 0–25.4m（DBC 宣称上限 25.2m）；周期同上 | BLOCKED，保留码/质量语义未知 |
| 航向/地速候选 | CHASSIS `0x3D9` | `UI_gpsVehicleHeading` 8:16 U /128°；`UI_gpsVehicleSpeed` 24:16 U /256 km/h；`UI_gpsNmeaMIA` bit53、`UI_gpsAntennaDisconnected` bit54 | 编码航向可超过 360°、速度可达 255.996；样本 60 帧，中位 1000ms；未核验标志在 GPS 丢失时的表现 | v3.38.19 实验性只读；超界航向返回 null，地速编码步长 1/256 km/h |
| GPS 有效、UTC、海拔 | 无已验证来源 | — | 不使用道路匹配布尔状态，不推断 CRS | UNSUPPORTED |
| 里程、转向灯、双闪、车门、安全带、外温、胎压、灯光 | 未纳入本版可信只读映射 | — | 未暴露或 null | UNSUPPORTED |
| 可用电量、续航、SOH | `0x352` selector 与固定 DBC 冲突；无合格容量样本 | — | null；不从瞬时 SOC、BOL-like 或电压估算 | BLOCKED |
| 前后电机功率/转速、驱动/回收/动力温度 | 未纳入本版可信只读映射 | — | 不以包功率冒充电机或回收功率 | UNSUPPORTED |

GPS 对照需在合规/隔离条件下核对已知测量点、移动方向、位置失效与恢复；仅有地理范围内的点不足以区分 WGS-84 和 GCJ-02。原始抓包及真实坐标不纳入输出。

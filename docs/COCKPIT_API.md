# Cockpit schema 1

本页遥测端点继续只读。v3.38.15 的独立本机高德凭据 POST 为 `/api/v1/cockpit/amap-config`，仅设备 AP、精确同源 Origin 和 `X-Cockpit-Config: 1`，表单 `action=read|save|clear`；保存需要 `key` 和 `security`，不再使用单独解锁口令。只处理地图凭据，不可写车辆数据。安全边界见 [高德配置](COCKPIT_AMAP_SETUP.md)。

同源 `GET /api/v1/cockpit/*`，`Cache-Control: no-store`、CORP `same-origin`、不开放 CORS。无写接口、无管理信息。它不是给外部网站用的公共 API；勿将设备管理界面暴露到不可信网络。JSON 响应上限 2047 字节；时窗为同端点全局最短间隔（同步 WebServer，不另起任务/长连接）。429 时客户端退避；`cells` 未确认安全停车返回 403。无效、未见或超时字段为 `null`，不以零代替。

| 端点 | 用途 / 字段 | 客户端 / 服务端间隔 |
|---|---|---|
| `capabilities` | `schema:1`；速度、挡位、电池、砖组代码能力；GPS、实车可用功率方向、SOH 明确为 `false`。能力并非当前有数据。 | 手动 / 不限轻量静态响应 |
| `live` | `boot_id` 随机会话标识，`seq` 为成功请求序号，`uptime_ms` 单位 ms、uint32 回绕。`vehicle.speed_kmh`、`gear`（PRND）、`parked`、`power_kw:null`、`odometer_km:null`；`gps:{valid:false,lat:null,lon:null,crs:null}`；`quality.speed_age_ms`。v3.38.7 新增 `quality.speed_state`、`speed_source`（物理 CAN 1/2/3 或 null）、`speed_frames`（按物理总线排序的 `[有效,无效]` 计数）。 | 200ms / 90ms |
| `gps` | v3.38.19 实验性原始 `lat`、`lon`、`heading_deg`、`speed_kmh`、`boot_id`、定位 `seq`、两帧较旧的 `age_ms`；`crs:null` 表示未验证。失效只返回 `valid:false`，不泄露旧位置。 | 地图打开约 1000ms / 450ms |
| `battery` | `soc_pct`、`voltage_v`、`bms_current_a`、`bms_signed_power_kw`、`temp_min_c` / `temp_max_c`；平均温度、`soh_pct` 暂返回 `null`。 | 1000ms / 850ms |
| `cells` | `slots` 为已见最大砖组索引对应的跨度，`mv` 为 index+1 的砖组电压（缺/旧值为 null），`fresh` 为新鲜组数。`slots:0` 表示未观测，不等于实际没有砖组。 | 停车电池页 1200ms / 900ms |

停车 UI 判据：现有 profile 解析的有效 P、原有 BODY/VEHICLE 来源车速为 0 且车速年龄不超过 500ms；任何新鲜在线镜像报告非零速度时不放开。`cells` 在服务器亦重新判断。读取运动值先后短锁拷贝（不嵌套），并非来自同一 CAN 帧；挡位与车速必须分别合格。已有电池快照在电池锁内复制，不在锁内序列化或发包。车速超 2s 则不返回数值，电池/砖组超 5s 不返回数值。

真车功率仅保留已有 BMS 符号（不标为驱动/回收）；受控样本支持特定车在样本期正值为放电，不视作跨配置验证。DEMO 合成数据的积分才采用正消耗、负回收；异号梯形分段，间隔 >2s、会话变动、无效功率/车速不积分。

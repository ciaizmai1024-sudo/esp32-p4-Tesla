# v3.38.7 Cockpit 三路 CAN 车速

正式 `/cockpit/drive` 使用三路物理 RX 路径上的固定 ID `0x257`。只观察标准数据帧，沿用验证过的 `DI_vehicleSpeed` 8 字节解码：LE 12:12，无符号，km/h = raw × 0.08 − 40；不接受负值、越界和保留码。已有离线样本在 BODY、CHASSIS、PARTY 都观察到该帧，实车仍待验证。不改变任何发送、CAN 配置、现有车辆功能、NVS 或 AP 设置。SOC/挡位沿用原有路径；GPS 不因本次改动而启用。

每路缓存最近样本和有效/无效计数。优先用新鲜样本，同为新鲜时按物理 CAN 1/2/3 优先；超过 500ms 标延迟，超过 2s 不显示车速。错长度或无效值撤销该路旧样本。停车规则仍要求有效 P 和已有 BODY/VEHICLE 来源的零速，而且其他任一路新鲜样本为非零时保持锁定。它不是替代原厂仪表或安全系统。

## 停车排查

1. 用与板型匹配的版本，在停车维护或隔离台架验证。打开 `http://100.64.66.1/cockpit/drive`，不要带 `/demo`。
2. 看状态下方文字和来源；`http://100.64.66.1/api/v1/cockpit/live` 的 `quality.speed_state` 分别报告 `fresh`、`stale`、`missing`（尚未观察）、`invalid`、`expired` 或 `unavailable`。`speed_frames` 按 CAN 1/2/3 给出 `[有效,无效]`。诊断页 `/cockpit/diagnostics` 点「重新检测」也可查看。不需换挡或在路上复现。
3. `OFFLINE` 表示未收到实时 API，不等于 CAN 故障；速度有效但 SOC/挡位为 null 时，分别查对应信号，不使用速度填补它们。

## 验证

Host C++/UBSan 验证三路回退、坏帧、计数、毫秒回绕、停车锁和响应边界；Node 核心与 Playwright 6 个视口通过（Mock）。固件默认 REV3.X 中文 OTA 编译通过，`p4live/out/P4-CAN-Universal-v3.38.7.zh-CN.OTA.REV3.X.bin`，SHA-256 `051cb1b6eadfc6ddbe0977181e02e417dd39e12525ee6c76c50b6972869de79f`。实车、总线性能、OTA 升级均 `NOT_TESTED`；未刷写或推送。

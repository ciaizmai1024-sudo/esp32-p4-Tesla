# Cockpit v3.38.6 交付验证

基线 `main` / `8ee261b551bad65eefb256313c98bfe8e3840b80`；保留本地未提交的 AP/DNS 工作，不提交、推送或刷写。本版为可用预览，不满足完整导航产品验收。固件台架验证 `HARDWARE_VALIDATION = NOT_RUN`；已有用户提供的真实车机 Demo 能力页照片，范围见下。

| 阶段 | 结果 | 证据或缺项 |
|---|---|---|
| 0 审计与能力 | PASS（Host、车机 Demo 能力页） | [审计](COCKPIT_BASELINE.md)、[信号表](COCKPIT_CAN_SIGNALS.md)、浏览器能力 JSON。GitHub 元数据可查，不宣称跑过参考项目。 |
| 1 只读仪表 | PASS（Host / Chromium Mock）；NOT_TESTED（板） | schema、null、挡位门槛、超时/回绕、响应上限和现场断开 UI；未连接车辆。 |
| 2 高德与 GPS | BLOCKED | `0x04F` / `0x3D9` 符合候选位布局，但 CRS、失效行为未知。无 Key/车机；SDK 同源权限未隔离，故不加载；未实现搜索、巡航、跟随。 |
| 3 高德路线规划 | BLOCKED / 未实现 | 读过官方 `AMap.Driving` 文档，未实现在线路线适配、规划和多路线。 |
| 4 导航 | PASS（合成算法）；实车 BLOCKED | 折线投影、局部搜索、方向和连续性、歧义降质、GPS 丢失、偏航时间窗、重规划冷却、到达；无在线重规划、中文语音、真实 ETA 或真实地图。 |
| 5 电池与能耗 | PASS（当前范围）；实车积分 UNSUPPORTED | SOC、电压、电流、BMS 原符号、最高最低温度、砖组图，未提供平均温度、SOH 和续航。合成功率与速度积分的正/负分区、异常间隔测试通过。 |
| 6 行程与历史 | PASS（合成会话导出）；持久行程 UNSUPPORTED | JSON/CSV、合成回放与数据缺口；无 GPX、IndexedDB 行程迁移、真实轨迹和历史。 |
| 7 固件 | PASS（默认中文 REV3.X OTA） | 主页面、路由、资源预算、选定回归；其他构建和持续压力 NOT_TESTED。 |
| 8 真机 | PASS（车机 Demo 能力页）；其余 NOT_TESTED | LIVE API、真实 GPS/高德、CAN/Web 并发、无线恢复、OTA 升级/回滚、Heap/PSRAM 未测。 |

## 测试与截图

- `node cockpit/tests/core.test.js`、`tests/test_cockpit_api_host.cpp`（C++17、`-Wall -Wextra -Werror -fsanitize=undefined`）、`python3 tools/build_cockpit.py --check`：PASS。C++ 模拟验证 GET、边界、数据锁外发送和毫秒回绕，不等价于设备 HTTP 测量。
- Playwright Chromium `cockpit/tests/browser.test.js`：PASS。实际执行 gzip/CSP 页面、1920×1080、1600×900、1280×800、1024×768、773×601（DPR 1.53）、390×844；验证 Demo 零 API/第三方请求、模拟 LIVE/离线、停车变化停止单体请求、模拟 GPS/CAN 丢失、能力 JSON。截图在 `/tmp/p4-cockpit-screenshots/`，有深浅主题、仪表、电池、不可用地图、GPS/CAN 中断、离线等 PNG；是桌面 Chromium（Mock/DEMO），不是特斯拉截图。无在线地图截图。
- 既有回归 PASS：10 项 C++（AP、Hosted、NAPT、STA、DNS、诊断、电池 decoder/health）、4 项 Python（启动门控、网络所有者、AP 地址、构建默认值）、4 项 Node（Dashboard、轮询、网络诊断、电池界面）。不是全仓测试或真实 CAN 并发报告。
- 1h/8h、多客户/STA 压力、高延迟、动态 Heap/PSRAM、高德渲染性能、CAN RX overflow/bus-off：NOT_TESTED。

## 车机照片证据（用户提供）

`/cockpit/demo#/browser-test` 能渲染并输出报告。UA 自报 `Chrome/148.0.0.0`、Linux x86_64；CSS 视口 773×601，DPR 约 1.53。Canvas 2D、WebGL/2、SVG、Fetch、AbortController、触摸/Pointer Events、CSS Grid/Flex 等探测通过。LocalStorage/SessionStorage 探针写入成功；IndexedDB 只检测 API 存在，未验证实际读写。SpeechSynthesis 存在，采样时 `zhVoices: []`，中文播报未验证。`secure:false` 符合本地 HTTP；`amap:not_loaded` 与 `liveRttMs:null` 符合 Demo 预期，不表示地图或网络故障。照片不纳入仓库。

## 构建与分析

| 指标 | v3.38.5 编译基线 | v3.38.6 中文 REV3.X |
|---|---:|---:|
| 编译器报告程序空间（分区 3,145,728 B） | 1,626,286 B | 1,640,270 B（+13,984 B） |
| 编译器报告静态数据 | 190,032 B | 192,112 B（+2,080 B） |
| 独立座舱资源（gzip） | — | 9,572 B |
| 动态 Heap / PSRAM、真实 HTTP 吞吐 | NOT_TESTED | NOT_TESTED |

命令 `python3 tools/build_p4.py ota --arduino-cli "$HOME/bin/arduino-cli"`；Arduino ESP32 core 3.3.12，`ChipVariant=postv3`。日志 `/tmp/p4-v3386-build.log`，OTA `p4live/out/P4-CAN-Universal-v3.38.6.zh-CN.OTA.REV3.X.bin`（1,640,976 B），SHA-256 `909b579f9991bb06a6300dc0c2fafa27505c48a8fedeee679e4df4c59ba8bd51`，sidecar 实际校验通过。

## 修改范围与 diff

- 固件：版本草图、`web_api.h`（include/注册，保持 CRLF）、`cockpit_api.h`、生成的 `cockpit_html.h`。
- 前端：`cockpit/src/{index.html,style.css,core.js,app.js}`。
- 构建：`tools/build_cockpit.py`、`tools/build_p4.py`。
- 测试：`cockpit/tests/{core.test.js,browser.test.js}`、`tests/test_cockpit_api_host.cpp`。
- 文档：`README.md`、`CHANGELOG.md`、`docs/COCKPIT_*.md`。用 `git diff` 查看跟踪文件（同时包含已有未提交网络修改），`git status --short` 列新增文件，`git diff --no-index /dev/null <新增文件>` 查看新增内容。没有强行整理或暂存用户原有改动。

使用及回滚见 [架构与用法](COCKPIT_ARCHITECTURE.md)；API 见 [schema](COCKPIT_API.md)；高德 Key 和候选 DNS 见 [准备文档](COCKPIT_AMAP_SETUP.md)。

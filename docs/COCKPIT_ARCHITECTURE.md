# P4-CAN Cockpit 架构与用法（v3.38.6）

## 运行

- `/` 仍为原管理 Dashboard；`/cockpit` 或 `/cockpit/drive` 是独立只读仪表。座舱路径及 `#/…` 共用 gzip 资源。页面为中文（现有 Dashboard 的中英构建行为不变）。
- `/cockpit/battery`、`energy`、`trips`、`settings` 仅确认停车时开启；`/cockpit/browser-test`、`/cockpit/diagnostics` 提供能力和请求耗时报告。主题及速度单位只存浏览器。
- `/cockpit/demo` 无 CAN 或网络依赖，始终标 DEMO。可播放、暂停、加速、快进、复位和注入 GPS/CAN 中断或偏航；“模拟重规划”只恢复合成路线，不调用在线服务。暂停后前往能耗或行程页面可查看合成积分并导出 JSON/CSV。没有持久路线记录。独立运行：`python3 tools/build_cockpit.py --demo /tmp/p4-cockpit-demo.html`，打开生成的文件。
- `/cockpit/navigation` 和 `/cockpit/map` 真车模式目前只显示不可用说明，不发地图请求。不要作为原厂仪表或专业导航替代品，也不试图解除车机浏览器的行驶限制。

## 模块

- 固件 `cockpit_api.h`：复用电池和挡位缓存，短锁复制、有界 JSON、现有 HTTP 任务下 GET 路由，无额外线程及 CAN 读写路径。
- `cockpit/src/index.html`, `style.css`：静态壳、响应式布局、深浅主题。
- `core.js`：schema/质量校验、CRS 门槛、环形航向插值、折线预处理与局部匹配、置信度/失联/偏航/到达与重规划冷却、功率积分。合成轨迹用局部米坐标，尚无真实路线投影与地理换算。
- `app.js`：每端点一个在途 HTTP 请求、RTT/失败退避、隐藏暂停、停车门槛、DOM 局部更新、Canvas 合成回放/砖组图、诊断及会话导出。浏览器无限期挂起不记录数据；不做固件 Flash 高频写入。
- `tools/build_cockpit.py`：确定性资源拼装、gzip、CSP 哈希、预算门槛；`tools/build_p4.py` 调用。生成头文件随源码可供现有 Arduino/PowerShell 构建入口使用，使用这些入口前改动前端时先重跑生成器。

## 信任边界

当前 Cockpit 与原 Dashboard 同 Origin，路径不是权限隔离。CSP 只允许运行构建时计算哈希的本地代码，禁止外部脚本/iframe/form，接收同源 Fetch；不预设现有管理路由已经具备完整鉴权或 CSRF 防护。未在管理 Origin 加载地图代码，也不使用修改为 GET 的管理端点规避限制。未来独立地图 Origin 必须同时验证服务端鉴权/跨站请求保护，传递位置时仅发用户确认的必要字段，不把 VIN、电池、CAN 或管理状态发往地图。

## 回滚

保留与硬件匹配的上一版官方 OTA 与哈希。仅在隔离台架或停车维护按现有升级规则回到 v3.38.5；不用 FULLFLASH/全擦除。本次不更改分区、AP 地址或 NVS 结构。未验证真实升级/回滚。

# Cockpit 高德 JS API 2.0

v3.38.19 的全屏、定位与默认车辆起点见 [GPS 与全屏](COCKPIT_GPS_FULLSCREEN.md)，本页保留高德接入与历史复测证据。

## 配置与使用

1. 在[高德开放平台](https://lbs.amap.com/api/jsapi-v2/prerequisites)申请 **Web 端 JS API Key** 和对应的 **securityJsCode**。不要提交真实凭据或包含查询串的日志。
2. 连接设备自己的 Wi-Fi AP，打开 `http://100.64.66.1/`，进入 **设置 → 导航设置**（和 CAN GPIO 同级）。填入 Key 与密钥，点「保存到设备」。v3.38.14 的加密旧记录无法直接读取，首次升级须重新填写一次；保存新记录成功后才尝试清除旧记录。OTA 和普通重启不清除这项配置；完整擦除或在设置中点「删除已保存凭据」会清除。
3. 点击「打开座舱导航」。导航页自动读取设备已保存的配置，不再输入口令或点击解锁，直接点「加载高德地图」。也可在 `/cockpit/settings` 用仅当前文档内存的测试配置。
4. 地图加载后输入城市和目的地，点「规划驾车路线」。v3.38.19 若定位有效可留空起点，否则手填起点。采用 `AMap.Driving` 时间优先，尽可能绘制路线并显示距离、预计时间、费用。**地图加载、搜索路线和地图显示不读停车/CAN 信号做门控**。车机自身限制、CAN 状态、电池详细页限制及车辆控制逻辑不变。默认使用高德栅格瓦片，可手动切换矢量底图。展开「路线步骤」可以查看高德的文字转向并逐条试听。仅使用浏览器报告为本机的中文语音；缺少该语音时保留文字，不发外部 TTS 请求。实验性的 CAN 跟随只显示位置，不做实时转向播报或自动重规划，且坐标系尚未实车证实。请停车操作，不作为原车导航替代品。

## 安全边界

- 按要求，NVS `amapvault/plain1` **明文存储**。任何取得 Flash 内容或能从设备 AP 发起合格同源请求的人都有可能读取；没有额外登录或口令。API 只接受设备 AP 接口、精确 `Host`、同源 `Origin` 和指定自定义头下的 POST；无凭据 GET、无 CORS、凭据不进入 URL 或应用日志，响应不缓存。它不是设备管理鉴权。
- 设备页面仍为 HTTP，凭据在本地链路也不是 HTTPS 加密。请只在可信的设备 AP 上使用，设置强 AP 密码，避免共用、公开 AP 或转发管理接口。高德采用官方**个人开发明文模式**，SDK 可读取凭据。正式部署应使用独立 HTTPS 地图页面与官方 `serviceHost`，本设备不做代理。
- 地图 SDK 只在 opaque-origin iframe 中运行，不授予 `allow-same-origin`，不能读取管理页面 DOM 或发本地 API 请求，不发送 CAN 数据、VIN 或后台配置。经实测，Driving 初始化需要 SDK 动态代码，v3.38.18 仅在该隔离框的 `script-src` 允许 eval；管理页和座舱父页不允许，不扩大脚本域名权限。不会伪造 Referer、放宽 TLS 校验或绕过车机限制。换页、隐藏页面或手动关闭会释放地图。

## 加载阶段排查（v3.38.21）

加载时依次显示 SDK 下载、地图创建、Driving 插件加载。18 秒超时会显示最后阶段；浏览器能观察到的脚本、图片或样式资源失败只报告最多四个高德主机及类型，不记录路径、参数、Key 或密钥。资源报错事件不覆盖所有 XHR／Fetch；无主机名不等于网络正常。此版不自动修改 DNS 白名单，不更改加载超时。

## 域名排查

| 精确域名 | 用途 / 依据 |
|---|---|
| `webapi.amap.com` | 官方 JS API 加载入口 |
| `jsapi.amap.com` | 车机实际报告被旧版 CSP 拦截的 SDK/插件资源主机；v3.38.14 加入隔离页 CSP |
| `jsapi-service.amap.com` | 车机实际报告的后续高德资源主机；v3.38.16 精确加入隔离页 CSP |
| `restapi.amap.com` | 官方 Web 服务示例的上游之一 |
| `webrd01.is.autonavi.com`、`webrd02.is.autonavi.com`、`webrd03.is.autonavi.com`、`webrd04.is.autonavi.com` | 车机报出 CSP 拦截；[高德官方示例](https://lbs.amap.com/demo/jsapi-v2/example/driving-route/plan-route-according-to-lnglat)在 Chromium 记录到四个域名均返回 `/appmaptile` PNG；仅 `img-src`。 |
| `o4.amap.com` | 局域网预览真机反馈网络请求和图片；仅 `connect-src` 和 `img-src`。 |
| `a.amap.com` | 局域网预览和官方 SDK 对照观察到地图图片；仅 `img-src`。 |
| `vdata.amap.com` | 用户报告隔离框拦截脚本；v3.38.22 仅在隔离框 `script-src` 精确允许。 |

**网页 CSP 和设备 DNS 白名单是两层。** 本次不改变 DNS 白名单。若启用了过滤且 DNS 诊断确实显示上列某主机被拒绝，可在审核后手动加入该**精确域名**；不要加 `*.amap.com`。其他瓦片主机待实际证据。`vdata.amap.com` 之前在官方示例中并非必需，但用户设备报告被拦，故 v3.38.22 对脚本精确放行；不放宽 `connect-src`。`cache.amap.com`、`umdc.amap.com` 不因官方示例的观察自动加入。v3.38.16 每次地图会话最多显示 4 个被网页策略拦截的高德主机名。若仍报「资源未授权」，请只发主机名与错误文字，不要发 Key、密钥、口令、地点或完整 URL。

验证：Playwright 用模拟 SDK 验证从 `jsapi.amap.com` 与 `jsapi-service.amap.com` 加载插件、四个确切瓦片主机仅可加载图片（不可加载脚本或发起 Fetch），未列出的子域名仍被拦截、CAN 无数据时可规划、隔离 iframe 无法访问本地 API，以及模拟设备存取、NVS 失败提示和中英文设置页面。车机的 Key/域名策略、设备写入后重启及 OTA 配置保留均 `NOT_TESTED`。

## 真实 SDK 排查：Driving 插件不可用

在 Chromium 的 773×601／DPR 1.53 视口中，使用高德[官方驾车示例](https://lbs.amap.com/demo/jsapi-v2/example/driving-route/plan-route-according-to-lnglat)自身的配置和公开示例坐标，不使用车主凭据：

| 条件 | 真实结果 |
|---|---|
| 官方示例及其已授权来源 | 路线请求 `10000 OK`，返回 1 条路线，12,634 m。 |
| 按座舱严格 CSP 运行在 opaque iframe 中 | `script-src` 拦截 `eval` / `wasm-eval`；插件回调触发但 `AMap.Driving` 未定义，复现构造失败。 |
| 仅临时在同一 opaque iframe 中允许 SDK eval | 真实 `AMap.Driving` 构造通过，但路线请求 `10006 INVALID_USER_DOMAIN`，端到端未通过。 |
| 在官方已授权来源、非 opaque 的对照框运行 | 构造通过，真实路线请求 `10000 OK`，返回 12,634 m。该对照不代表设备版本已通过。 |

[高德错误码文档](https://lbs.amap.com/api/webservice/guide/tools/info)将 `10006` 定义为绑定域名无效；本次结果不能推断用户的 Key 是否接受设备 AP 上的来源。当时先用局域网预览验证，没有编译新版本。v3.38.18 只把经过后续验证的权限合入原隔离框。

本机验证入口：`python3 tools/serve_cockpit_preview.py --test-sdk-eval`，浏览器打开 `http://127.0.0.1:8765/cockpit/settings`，使用你自己授权给测试来源的高德 Web 测试 Key，通过同页菜单前往导航。如需同一局域网的车机或其他设备访问，增加 `--bind <运行预览的电脑的局域网 IPv4>`，用该地址访问 `:8765/cockpit/settings`；默认仍只绑定环回地址，不要做公网端口映射。此命令不编译固件，不接设备、不写凭据；试验性的 eval 权限只出现在预览的 opaque 地图框。若高德不接受此来源，使用高德官方支持的独立 HTTPS 地图来源做授权验证；不要伪造 Referer，也不要把 SDK 移到设备管理来源。用户在预览实际报告 `o4.amap.com（网络请求）` 和 `o4.amap.com（图片）`；可加 `--test-o4-connect --test-o4-images`，仅在预览隔离框的 `connect-src` 与 `img-src` 放行该精确 HTTPS 来源，不授予脚本权限。用户随后确认局域网预览可以显示真实路线，并报告 `a.amap.com（图片）`；加 `--test-amap-static-images` 后只在 `img-src` 放行该精确来源。之后用户确认能规划 16.8 km，但默认底图空白；预览记录为事件完成、1036×526、Canvas 1、观察到 `o4.amap.com`。完成事件不等于像素可见。预览增加「切换栅格底图」，通过官方 `AMap.TileLayer`/`Map.setLayers` 复用同一个地图实例，不新增域名。官方已授权示例的真实 SDK 对照验证：规划成功后切换，四个 `webrd` 主机共 12 条图片请求 HTTP 200，栅格完成事件触发。用户随后确认：局域网预览中，点击切换栅格后地图可见。v3.38.18 直接用官方 `AMap.TileLayer` 初始化，在真实 SDK 官方授权对照中得到 12,634 m 和 11 条转向步骤，四个 `webrd` 主机图片成功。文字步骤及本机中文语音有／无的流程通过浏览器模拟；车机实际中文发声、OTA 更新后地图重测仍 `NOT_TESTED`。设备 DNS 白名单未改。

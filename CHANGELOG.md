# P4-CAN Universal v3.38.22 — Unreleased (AMap vdata script)

- Permit the reported exact `vdata.amap.com` script origin only inside the isolated map frame. No DNS allowlist changes.

## v3.38.21 AMap load-stage diagnostics

- Report SDK download, map creation and Driving plugin stages, plus bounded failed resource hosts without URLs or credentials; no DNS policy changes.

## v3.38.20 current-city default

- Reverse-geocode a current vehicle fix when the city field uses automatic mode. Preserve manual city edits and use a bounded cache and retry interval.

## v3.38.19 fullscreen and CAN GPS preview

- Add a viewport-wide map HUD and browser-side marker interpolation/following. Read raw position and motion from CHASSIS `0x04F`/`0x3D9` approximately once per second without CAN writes.
- Treat the coordinate system as unverified: default frontend assumption WGS-84, selectable GCJ-02, and a valid current fix as the default route origin. Manual origin remains available.

## v3.38.18 AMap raster and route steps

- Default to the verified AMap raster layer. Promote preview-tested domains and SDK eval only inside the existing opaque map frame.
- Render returned route steps and offer manual local Mandarin voice preview when supported. No GPS-based navigation or automatic speech.

## v3.38.17 AMap map tiles

- Allow four observed `webrd01`–`webrd04.is.autonavi.com` tile hosts in the isolated map image policy only. Keep script, fetch and DNS policies unchanged.

## v3.38.16 AMap plugin resource

- Allow exact `jsapi-service.amap.com` within the existing map CSP sandbox. Report up to four blocked AMap hostnames without URLs, without changing DNS rules or management isolation.

## v3.38.15 simplified AMap settings

- Replace encrypted vault with AP-scoped plaintext NVS storage for personal testing. Remove the extra passphrase and automatically retrieve settings in Cockpit.
- Preserve legacy ciphertext on failed writes. Distinguish local access and storage errors.

## v3.38.14 AMap isolated plugin and encrypted settings

- Allow exact `jsapi.amap.com` in the isolated map frame CSP; no DNS rule changes.
- Optional persistent passphrase-encrypted AMap credentials in NVS, via local AP-only and same-origin POST management. Route preview is independent of CAN/parking state; OEM browser restrictions remain unchanged.

## v3.38.13 retain map when parking telemetry is unavailable

- Map display, loading with saved credentials, and in-flight route results no longer stop on parking signal loss. Destination edits, new route requests and credential changes remain parking-gated.

## v3.38.12 Dashboard Navigation settings

- Add bilingual Navigation settings as a sibling of CAN GPIO. Check parked status before one-time same-tab credential handoff to Cockpit; no firmware storage, CAN writes, or reboot.

## v3.38.11 AMap settings

- Move credentials into Cockpit Settings. Keep them in page memory for same-document navigation, with no network request until explicitly loading the map.

## v3.38.10 AMap form stability

- Keep the same AMap form across temporary parking-data gaps. Preserve draft/focus in memory while the form is read-only; never send requests with unconfirmed parking state.

## v3.38.9 phone hotspot recovery

- Distinguish STA association from IPv4 lease acquisition. Give DHCP its own grace period before requesting asynchronous STA-only recovery.
- After a stable link loss, try once after ~2 s; retain the regular bounded retry cadence. Log association/IP recovery separately; invalidate DNS context after STA IP loss.

## v3.38.8 AMap parked route preview

- Add explicit session-only AMap JS API 2.0 loader and parked manual city/start/end Driving preview in an opaque-origin sandbox.
- No real CAN GPS navigation, DNS rule changes, or management origin SDK execution. Real AMap and vehicle browser compatibility are not yet tested.

## v3.38.7 Cockpit passive CAN speed

- Observe standard 0x257 data frames on the three existing RX paths for Cockpit. Expose the selected physical bus, freshness and valid/invalid frame counters.
- Keep the existing battery decoder and gear source unchanged. No CAN transmission or vehicle feature changes.

## v3.38.6 Cockpit preview

- Add local-only Cockpit, bounded read-only telemetry, parking-gated brick voltages, browser diagnostics, and synthetic navigation/energy demo.
- No live GPS, external map SDK, or persistent trip tracking in this build. Preserve CAN, network, OTA and management behavior.

## v3.38.5 AP/DNS stability

- Drain oversized DNS datagrams, send the allocated transaction ID, and avoid closing the shared upstream socket while other queries are pending.
- Rebind DNS after AP restart and invalidate stale upstream contexts. Synchronize Wi-Fi apply intents with the HTTP grace period; preserve AP-only recovery mode.
- Include driver-reported AP client disconnect reasons in the network event log. No allowlist or vehicle-control changes; hardware not tested.

## v3.38.4 AP address migration

- Move the default AP address/gateway to `100.64.66.1/24`; use the explicit DHCP lease start `100.64.66.2` while retaining the existing DNS responder/forwarding policy.
- Detect AP/STA subnet overlap; surface it in network diagnostics and keep AP/DNS available while suppressing NAPT. No restart loop or NVS migration is introduced.
- Existing Wi-Fi/STA/DNS settings and OTA rollback state remain untouched. Hardware validation not run.

## v3.38.3 charge-capture verification

- Buffer battery CSV rows into 4 KiB response chunks and lazily format absent decoded fields to avoid thousands of tiny HTTP writes/temporary allocations during full-ring export.
- Decode verified 0x3F2 mux 4–11 per-module discharge/charge and AC/DC charge counters; expose fresh module AC/DC values and add them to battery CSV export.
- Validate the 0x292 BOL-like field across observations; mark it N/A if out of pack range or if it changes by more than 0.5 kWh during a capture. Raw CAN remains available in CSV.
- Dedicated charge capture corroborates negative current as charging for this capture and module AC counters sum to the system AC counter; no DCR, capacity, or SOH claim is made.
- Hardware validation remains NOT_RUN; see `docs/BATTERY_HEALTH_CENTER_VALIDATION.md`.

## v3.38.2 driving-capture replay

- Added `tools/analyze_battery_capture.py` for read-only ResearchCapture CSV replay, current/counter energy cross-checks, DCR candidate quality gating (including a 2 s baseline), and aggregate output without raw frames.
- The supplied driving segment supports positive-current net discharge direction for this capture, with approximately 2.1% difference between integrated current energy and interpolated drive/regen counters.
- Its longest <10 A interval is 919 ms and best DCR candidate covers 102/108 bricks, so strict DCR remains N/A; no capacity/SOH is inferred.
- Live DCR/capacity runtime, long-term history, and six-tab UI remain outstanding; hardware validation not run.

## v3.38.1 foundation

- Added fresh 108-brick distribution statistics (mean, median, P5/P95, MAD, standard deviation) and an owner-entered NVS reference-capacity setting; neither is represented as SOH.
- Added host-tested pure DCR quality gates, fixed-point energy integration, and capacity/SOH validity formulas. These are not yet connected to a live-session DCR/capacity estimator or persistent history.
- Preserved passive-only CAN monitoring and phase-labeled PSRAM capture/CSV export. 0x352 capacity fields remain unavailable because observed multiplexing conflicts with the pinned DBC.
- Hardware validation not run. See `docs/BATTERY_HEALTH_CENTER_VALIDATION.md` for scope and outstanding requirements.

- Add a passive battery monitor for verified DBC subset signals: pack voltage/signed current/power, SOC, pack temperatures, BMS brick min/max, observed 0x401 brick-voltage grid, BMS energy counters and power limits.
- Add a PSRAM-backed bounded battery-frame ring with manual charging/acceleration/regen phase markers and CSV export. The listener does not transmit CAN/UDS. If PSRAM allocation fails, capture is unavailable without blocking the monitor or network startup.
- Do not synthesize SOH: no validated direct SOH signal is in the supplied captures/selected DBC. The provided logs do not include labeled charge/drive/regen sessions; sign interpretation and those phases remain unverified on hardware.
- Reference signal layout: MIT `joshwardell/model3dbc` Model3CAN.dbc commit `c56c113c353d09b1a5dd57677461f02fe8b7c6ca`; mappings cross-checked against local `can_capture/` CSVs. See `docs/network/BATTERY_CAN_ANALYSIS.md` and `docs/network/THIRD_PARTY_NOTICES.md`.

# P4-CAN Universal v3.37.0 — periodic phone-hotspot reconnect

- Reuse the existing Wireless SSID/password inputs and NVS credentials. Retry a directed STA join every 30 s while disconnected or after a failed attempt; a running attempt remains bounded by the existing 20 s timeout.
- Do not launch an independent full-band scan while AP is active. ESP-Hosted C6 remains a shared single radio; AP stays available and BLE remains excluded while STA owns the radio. NAPT is enabled only after STA connection.

# P4-CAN Universal v3.36.3 — P0 network boot race mitigation

- Gate `WebServer::begin()` on a FreeRTOS AP/lwIP-ready event emitted only after the network manager successfully starts the AP. The old split-task path could start a TCP socket while the network manager had not initialized Hosted/netif/lwIP.
- Network manager/web task allocation failures now degrade without intentionally rebooting. Keep the network manager retry path alive; no fixed delay is used as readiness synchronization.
- Defer OTA image confirmation until AP and HTTP startup; request rollback on a pending image when network readiness does not arrive before its health deadline. Existing partition layout is unchanged.
- Static/Host tests and REV1.X/REV3.X builds only. Hardware boot-loop, USB flashing, OTA rollback and soak tests are not run; root-cause callsite still needs the complete `Backtrace:` addresses.

# P4-CAN Universal v3.36.2 — FULLFLASH recovery images

- Build explicit Chinese REV1.X and REV3.X full-flash images for wired recovery. Verify the board revision before flashing. A full-flash image writes the whole flash and may erase NVS/Wi-Fi/vehicle configuration; it is built but not flashed.

# P4-CAN Universal v3.36.1 — Network boot memory hotfix

- Move the 64-entry DNS diagnostic ring from internal DRAM to PSRAM. If PSRAM allocation fails, disable only DNS history/export and keep AP/STA startup available; do not fall back to a large internal-RAM allocation.
- Rescan the bounded DNS answer section for CNAME links instead of reserving a multi-kilobyte internal static index.

# P4-CAN Universal v3.36.0 — Network diagnostics

- Add AP/STA diagnostic addresses: AP IP/DNS service and DHCP gateway, STA IP, upstream DNS servers and gateway. AP DHCP DNS is shown as manual/unknown because the firmware does not configure it.
- Add a bounded RAM-only ring for DNS questions received by the AP DNS responder, including allowed and blocked names, client, phase, cache/upstream result, RCODE, elapsed time, timeout, retry count and parsed CNAME chain. Add manual idle/login/browse/play phase markers, clear, copy and CSV export.
- Do not automatically contact Apple services. DNS observation does not include external DNS, DoH, or client-side cache hits. TCP/UDP 443 flow observation is explicitly unsupported; no radio sniffing is enabled.

# P4-CAN Universal v3.35.4 — Unreleased (Network stability)

- Add a dedicated `NetworkManagerTask` as the sole runtime owner of AP/STA/NAPT/DHCP operations and network commands. The WebServer starts without waiting for Hosted RPCs and reads immutable, mutex-protected network snapshots; a blocked Hosted call can delay recovery but no longer blocks HTTP/diagnostic servicing. STA credentials are persisted by handlers and reloaded by the manager, never queued.
- Keep STA/BLE radio reservation until the manager has disabled STA and NAPT; enabling STA reserves the C6 radio before the command is queued.

- Add runtime STA uplink settings under Settings > Wireless: enable/disable the external Wi-Fi connection, enter SSID/password, save credentials in the `wificlient` NVS namespace, connect immediately, reconnect with backoff, and enable NAPT when connected. Existing compile-time credentials remain a fallback until settings are saved.
- Stabilize the shared ESP32-C6 radio: an enabled STA/NAPT uplink reserves the radio for Wi-Fi and rejects S3XY Bluetooth enable requests instead of allowing BLE scans to remove the SoftAP. AP-only builds retain BLE with scan duty reduced from 80% to 10% and longer reconnect backoff.
- Add a real SoftAP health check (mode plus AP address), clear stale AP admission state, and restart an AP that disappears on the five-second retry gate. Do not falsely publish AP/BLE readiness when an AP+STA start fails. Report `staRadioReserved` in `/api/wifi/status`.
- Retry DNS responder task creation if FreeRTOS task allocation fails instead of permanently recording it as started.
- Network (v3.35.4 work, branch refactor/v3.35.4-network-stability): AP health now requires the AP_STOP-cleared admission gate, READY phase, AP mode and address, so a stopped SoftAP is no longer reported healthy.
- AP start no longer blocks: each SoftAP start is a single attempt (the previous 3 x 500 ms retry inside the web task is gone). Retries come from the existing webTask startup loop and the 5 s AP retry gate. The default-SSID fallback still requires 3 consecutive failures of the saved SSID.
- OTA SHA-256 integrity check: the Dashboard calculates the selected image digest and sends it with the upload; firmware hashes the incoming stream and rejects a missing, malformed, or mismatched digest before finalizing the OTA partition. `tools/build_p4.py` publishes a matching `.sha256` sidecar. This detects corruption/mismatch but is not a signature and does not authenticate the firmware or the digest (both travel over unauthenticated HTTP).
- Dashboard connection state (P9.2): a slow response is no longer shown as a disconnect. The indicator reports Connected, Slow response (a read pending over 2.5 s), Unreachable (two consecutive network failures, or no success for 4.2 s with failing reads), Reconnecting, or Unknown. Settings and wireless reads time out after 6 s, so a stalled request cannot hang silently.
- Dashboard polling: a key never has two requests in flight (stale after 6 s); the interval doubles while the link is slow and quadruples while unreachable, and returns to normal on the next success.
- AP recovery accounting (L2): AP restarts keep the existing fixed 5 s retry gate, so a failing AP is not pushed out to the 60 s backoff cap. Attempts and healthy outcomes are recorded for diagnostics. AP restarts are never counted against the window budget, which applies only to DHCP and Hosted restarts.
- DHCP recovery (L2): when the SoftAP is up but its DHCP server reports STOPPED for six consecutive 500 ms service ticks, only the DHCP server is restarted (`esp_netif_dhcps_stop/start`). The AP is never stopped by this path. The restart is budgeted as a disruptive action. Logged as `DHCP server stopped while AP is up`.
- Tiered recovery (P0-09), wired for L0 and accounting for L1: a DNS query that times out rebinds the upstream socket, gated by the per-domain backoff. Uplink reconnects keep the existing wifi_client backoff; the recovery layer only records attempts and outcomes (`staRecoveryActions`, `staRecoveryFailures`, `recoveryDnsActions`), because gating reconnects twice would stretch them. AP and DHCP restarts (L2) are not wired yet. The global budget applies only to disruptive actions.
- Tiered recovery policy (P0-09 policy, see above): each fault domain maps to its smallest action (DNS socket, uplink reconnect, AP restart, DHCP restart, Hosted session). Per-domain exponential backoff 5 s to 60 s, a global budget of 6 actions per 10 minutes, and Hosted session recovery is report-only unless the driver supports it. Whole-device reboot is never automatic.
- DNS reply cache (P0-07): 24 entries, replies up to 320 bytes, NOERROR answers only (no TC, no NXDOMAIN). Lifetime is the smallest answer TTL capped at 300 s. The allowlist decision runs before any cache lookup. The cache is flushed on any saved policy change and when the STA DNS server changes. Diagnostics report `cacheEntries`, `cacheHits`, `cacheMisses`, `cacheStored`, `cacheEvicted`.
- DNS forwarding (P0-08): one upstream socket and a 16-entry pending-transaction table replace the per-query socket and the blocking 1200 ms wait. Upstream IDs are random (esp_random); a reply is accepted only when ID, question and upstream source match. Unanswered queries get SERVFAIL at their deadline. Diagnostics report `upstreamInFlight`, `upstreamTimeouts`, `upstreamMismatched`, `upstreamFull`. EDNS and TCP fallback remain unsupported; truncated replies are passed through.
- DNS allowlist locking: the policy mutex now has a 200 ms bound instead of waiting forever, and a missing mutex is created on demand. When the policy cannot be read, the responder answers SERVFAIL (fail closed) and the HTTP handlers return 503. Saving rules writes NVS before updating RAM, so a failed write leaves the running policy unchanged.
- Network command queue (P0-02): fixed 8-slot queue for network intents with duplicate coalescing and drop counters. `POST /api/wifi/apply` writes the AP config to NVS, queues a SoftAP recycle and returns; the owner reloads the saved config and restarts the AP after the settle window (no credentials queued, repeats coalesce). `POST /api/wifi/sta/apply` now writes NVS, queues ENABLE/DISABLE and returns; the network owner applies the Wi-Fi change 150 ms later from the service tick. The handler no longer blocks on `delay()` or Wi-Fi mode changes. Queue full returns 503. Credentials are never queued.
- Network event log (P0-06): a fixed 128-entry ring records AP up/down/fail, client join/leave, STA join request/timeout/up/down (with Wi-Fi reason code), NAPT on/off/fail and Hosted failures. Read via `GET /api/network/events?since=N` (returns `missed` when older events were overwritten). `GET /api/network/status` consolidates AP/STA/NAPT/heap state. Both are read-only and contain no credentials.
- NAPT lifecycle: NAT state is tied to the SoftAP interface. Any AP up/down transition clears the cached NAT flag so it is re-applied on the new interface; failed enable/disable calls keep the previous state and retry on the 5 s gate. `/api/wifi/status` reports `naptState`, `naptFailures` and `naptAttempts`.
- Boot starts the AP first, then requests the STA join without blocking. The 20 s boot scan/wait loop is removed; the join outcome is handled by the service loop and the dashboard join path uses the same request.

- Add a DNS allowlist for AP clients on port 53. Only names that match the list resolve through the STA uplink; others get NXDOMAIN. Default list: 14 navigation domains (Tesla and Baidu map hosts). A connectivity-test button adds www.tesla.cn, tesla.cn, www.tesla.com, tesla.com and connman.vn.cloud.tesla.cn. Rules are editable in Settings > Internet Allowlist (rules are validated: names need two labels; `*.example.com` covers subdomains only) and are stored in NVS. DHCP hands out the AP address as DNS so lookups reach the filter.
- The AP stays up while the STA uplink is connected (AP+STA); NAPT is enabled on the AP only while the STA is up.
- Hotfix: the soft-AP DHCP server is no longer stopped and reconfigured on each AP start (this broke client address assignment on hardware). Clients that use the allowlist set their DNS to 192.168.4.1 manually. Add GET /api/dns/diag for AP/DHCP/responder status without serial access.
- Known limit: enforcement is DNS-only. Direct IP connections and DoH are not blocked, and the car may still reach hosts it knows by IP. Verify on hardware before relying on it.

# P4-CAN Universal v3.35.4 — Unreleased (CAN Research Capture)

- Add the RAW_CONTINUOUS CAN Research Capture mode. It records every RX frame from the three physical buses for a fixed run of 10–120 s (default 60 s) and stops at the time limit, when the archive is full, or on user stop. The recorder is RX only and never transmits. Dashboard: Settings > CAN Research Capture > CAPTURE MODE "CONTINUOUS", then Start continuous / Stop. API: POST /api/researchcapture/continuous/start?seconds=N and /continuous/stop; status adds continuousActive, continuousRemainingMs, continuousSeconds and continuousLastStop. CSV rows use phase CONTINUOUS.
- Enlarge the RAW archive to 1,048,576 entries (16 MiB PSRAM, from 163,840). Admission planning uses 4000 frames/s; the earlier 1000 frames/s estimate admitted runs that filled the archive in under 60 s.
- Keep the continuous-capture policy in can_research_capture_continuous_pure.h with host tests in tests/test_research_continuous_pure.cpp. can_research_capture.h includes it directly.
- Wi-Fi client (STA): at boot the device joins the enabled hotspot saved in NVS (or the legacy git-ignored compile-time fallback) and falls back to the AP. After a join, a link drop is retried with 5/15/60 s backoff and the AP starts if the link stays down for 30 s. `/api/wifi/status` reports STA connection and radio-reservation state.
- Known limits: a 120 s run can produce a CSV of tens of MB. An ID filter for battery frames is planned. The hotspot channel is shared with the AP. Wi-Fi/AP switching requires bench and vehicle validation.

# P4-CAN Universal v3.35.3 — 2026-11-19


- Fix R79 injection error after AP disengage/reengage.
- Add Lighting Features
- Add AP Forced High Beam and Dynamic Brake Light (Off / Light press / Hard press) to Lighting Features in standard and Chinese dashboards.
Isolate implementation in lighting/: reuse the supplied pure reference, persist settings in features/lighting, add /api/lighting/stats and /api/lighting/update, observe all three physical RX routes and service from a dedicated task. AP permission requires a driver PUSH, stops on AP exit/staleness, writes BODY 0x3E9 and can send four checksum-correct 0x249 PUSH frames on fresh dark feedback. Dynamic brake uses pedal input, fresh D/speed >8 km/h and only the 0x3E9 brake-request bit. Preserve transport/recovery gates and normal blinker priority. 
- Add Compile-P4-Variants.cmd / .ps1 to build postv3 and prev3 using the requested 32M flash, app3M_fat9M_16MB partition, PSRAM and USB options. Isolate firmware, compiler work files and logs in build_variants/<variant>; support dry run and report failures.

# P4-CAN Universal v3.35.2 — 2026-11-19
- Add S3XY actions AP Right Lane Change (UP_2=4) and AP Left Lane Change (DOWN_2=8), with saved button assignments. Use existing single/legacy blinker transport and TX gates on stalk profiles; retain normal Blinker/Auto Blinker commands. Update dashboard, demo and embedded HTML.
- Remove LAB Menu, the LAB landing page and LAB bottom navigation. Move CAN Research Capture into System directly below Diagnostics / Recovery with Settings back navigation. Remove its former LAB runtime/API gate, and decouple Auto Lane Change from that removed menu while retaining AP/feature/transport gating. 
- Add an Experimental Settings card between Features and System. Move FSD Visualisation (Experimental), SmartShift, Country / Map, Lane Change and Continuous AP  into it. Change the Lane Change row subtitle to "Off-Highway lane change", including live rendering. Update demo and embedded dashboard.
- Replace the Actions Menu by a clickable Battery Preheating Settings entry. Open the existing preheat/thermal controls as a Settings detail panel,
- Added experimental SmartShift feature from https://github.com/kl79613/P4Can-automatic-shifting
- Add the S3XY action FSD Visualisation. 
- Restore Settings > Auto Lane Change Enable. 
- Add S3XY button support for lane change on standard AP configuration: LEFT emits DOWN_2 (0x8), RIGHT emits UP_2 (0x4).

# P4-CAN Universal v3.35.0 — 2026-11-17

- Replace the Settings Firmware row with a clickable About page showing the current firmware version, the project source repository and Discord invitation. 
- Add Service mode. Enter Service Mode sends one frame per click, without automatic retry or replay.
- Add TLSSC Restore feature. 
- Add FSD visualisation settings.
- Generate dashboard_demo.html from the current source with standalone Model Y preview and local LAB navigation.

# P4-CAN Universal v3.34.9 — 2026-11-07

- Restore the shared final ULC snooze composer used by driver-door and S3XY Auto Blinker cancellation. It now reads the current epoch under the caller-owned TX barrier instead of trying to reacquire that nonrecursive mutex and validating the resulting failure sentinel epoch0. The defective nested snapshot was introduced with ULC final composition in v3.33.9.
- Preserve one-shot bit36 composition in R79 immediate/periodic and existing DMS/vision owners, the idle-only standalone clone, protected pending ULC, R79 priority and MUX fencing. Keep NOA/0x24A input gates, request expiry, both required bus freshness bits, non-Summon admission, payload policies, GPIOs, NVS, routing and dashboard unchanged.
- Strengthen native composition tests with the production epoch snapshot, the actual pure epoch/freshness predicate and a faithful nonrecursive mutex. Cover both application button entries, edge/resume behavior, 16 input/owner/congestion combinations, non-default epochs, each required freshness mask, stale/invalid NOA context, disabled/short door inputs and rejection/request retention. Update the dependent recovery harness to reuse the shared mutex hook.
- Host/native tests and local target compilation do not establish BLE delivery, door hardware input, ECU acceptance, controller behavior or road performance.

# P4-CAN Universal v3.34.8 — 2026-11-04

- Stop waiting on an initial R79 echo when a newer standard DATA MUX1 becomes queued during contention. Preserve one nonblocking authorized fallback and let the RX owner compose the newer input; immediate retry due/index and authority rules remain intact.
- Permit a final nonblocking admission attempt exactly at the selected wait budget in both guards. Do not extend the budget after an overslept tick; retain per-attempt permission, generation, cancellation and quiet hard-deadline checks, including rollover.
- Keep an independent IMMEDIATE recovery reservation when periodic quiet work is accepted. Periodic acceptance is not wire completion and cannot erase the longer-lived recovery if the pending periodic descriptor later loses its MUX window. Preserve retry due/index/budget and AP authority ownership.
- Load authorized tagged IMMEDIATE work before unrelated HAL RX parse/capture/queue work on direct idle and pending dispatch paths; retain bounded RX progress afterward. Keep pre-admission RX fencing for incoming or existing pending PERIODIC work, including protected ULC, and retain final periodic MUX/residual-RX checks and combined IRQ RX-first order.
- Preserve R79 native priority, PARTY gear/AP validity, VEHICLE CPU priority, active hardware nonpreemption, FIFO/counts, protected ULC, BUS_OFF/hold guards, payload transforms, GPIOs, bit timing, NVS and dashboard assets. Host ordering evidence is not proof of physical delivery or reduced Summon Range flicker.

# P4-CAN Universal v3.34.7 — 2026-11-04

- Defer an application IMMEDIATE recovery while a newer standard DATA MUX1 is successfully queued for processing. Preserve its due time, index and retry budget. Recheck input freshness at each bounded admission attempt and before yielding; if a new MUX1 arrives during contention, stop waiting and retain the reservation. Unrelated RX backlog does not defer recovery, and periodic MUX/deadline rules remain unchanged.
- Remove the native intentional latest-input handoff idle window and its reset-on-replacement state. An authorized R79 request loads immediately into free hardware instead of waiting for unprocessed input or a later expiry checkpoint. Busy hardware still retains the newest authorized unprotected pending request; protected ULC, active TX and ordinary FIFO are preserved.
- Preserve P/Summon and strict AP authority/generation/expiry validation through admission and native dispatch. No GPIO, bit timing, NVS, dashboard, transform or task-priority changes.
- Extend the actual scheduler plus guarded-transport regression across P/AP, queue positions0/8/63, barrier/native backpressure, arrivals during admission wait, retained reservation accounting and unrelated backlog. Native tests cover 300us queued bursts, immediate idle/completion loading, pending replacement, protected one-shots and cancellation.
- Availability tradeoff: an older already-authorized transformed R79 response can occupy a hardware frame before a newer unprocessed input. Only pending, untransmitted work is replaceable. No wire-atomic, hard latency, physical delivery or Summon Range improvement guarantee is claimed.

# P4-CAN Universal v3.34.6 — 2026-11-04

- Fix a v3.34.5 regression where due application retry work could spend its two-ms bounded admission wait before an already-queued latest MUX1 was dequeued. Probe RX without blocking first; process an available frame immediately. Only an empty timeout permits due service followed by the existing one-tick queue wait.
- Refresh the captured RX authority epoch after pre-wait service and before a blocking receive. Retain first-receive error handling, cumulative runnable fairness, eight-frame/one-ms checkpoints, native MUX fencing and retry budgets.
- Keep AP retry/authority protection, YL PARTY-first/BODY budgeting, R79 native and VEHICLE CPU priority, payload transforms, GPIOs, bit timing, NVS and dashboard unchanged.
- Add a production scheduler plus guarded-transport regression for queued latest input with an older due P retry, under barrier contention and native admission backpressure. Host-controlled comparison isolates the task order: v3.34.4 first newest admission at1005 versus v3.34.5 at1007; corrected queued-input cases have zero added pre-dequeue wait. This is software scheduling evidence, not a measured vehicle latency or Summon Range fix.

# P4-CAN Universal v3.34.5 — 2026-11-04

- Extend bounded R79 admission-failure recovery to fresh real DRIVE with fresh active AP and an allowed AP gate. Keep Summon traffic priority separate; manual/unknown/stale AP does not gain recovery. Preserve the existing relative 5/15/30ms cadence, three-attempt budget, final permission checks, native R79 priority and periodic MUX/hard-deadline rules.
- Bind AP-dependent reservations to a strict authority generation from creation through service, bounded admission waits and native pending dispatch. Publish a live minimum gear/DAS expiry in internal RAM; invalidate old work across AP/gear loss and unobserved freshness gaps, including when optional AP control is bypassed. A later valid observation does not revive an old reservation or native descriptor. Existing P/Summon recovery remains independent of this AP-only authority.
- Service due R79 retry/quiet work before the first bounded receive wait through the existing native-MUX and fresh-state checkpoint. Retain the one-tick queue wait on unresolved work, cumulative runnable fairness, 64-frame/four-ms VEHICLE batches and VEHICLE priority6 above PARTY/BODY5.
- On Model Y L, process required PARTY traffic before additional BODY diagnostic/drain work. Limit BODY drain to eight frames or one cooperative millisecond per loop while preserving progress. Non-YL retains its previous 32-frame extra-bus budget and ordering; callbacks are not preempted.
- Preserve ordinary FIFO, protected ULC one-shots, active hardware TX, BODY recovery isolation, GPIOs, bit timing, NVS, payload transforms and dashboard assets. Physical latency, CAN errors and Summon Range effects still require field validation.

# P4-CAN Universal v3.34.4 — 2026-11-04

- Replace CAN-B idle polling/sleep with a first receive wait of at most one RTOS tick, waking on queued RX. Keep subsequent draining nonblocking and carry the runnable epoch across short nonempty batches. Force a one-tick scheduler handoff after 64 frames, four milliseconds of cumulative runnable work, or a receive error; preserve YL VEHICLE priority 6, PARTY/BODY priority 5 and 8-frame/1ms R79 checkpoints.
- Attach native MUX1 sequence and FIFO observation time to RX queue items; capture dequeue time and carry the latest processed MUX1 origin through authorized R79 admission and lifecycle records. No physical wire timestamp or ECU acceptance is inferred.
- If a newer valid MUX1 was successfully queued, use zero admission wait for the older echo so it cannot spend two milliseconds blocking newer input processing. Retain an accepted older unprotected immediate response as fallback; defer its hardware load for up to a 1ms eligibility window while the application composes the newer response. Replace only through the existing authorized immediate admission. Processing completion without replacement, or the first native progress checkpoint after expiry, releases the still-authorized fallback. No autonomous microsecond timer or hard wire-latency bound is claimed.
- Preserve ULC-protected pending messages, active hardware TX, ordinary FIFO and native guard/deadline/cancellation checks. Dropped newer input and receive resets do not permanently suppress the older response; MUX0/2 alone do not cancel immediate recovery. Latest periodic-MUX readiness and BODY isolation remain intact.
- Service already-admitted native work independently of the application state-refresh lock at bounded checkpoints. New application retry/periodic admission still requires a successful refresh and existing PARTY/AP validity.
- Export optional tx.rxOrigin with decimal-string sequence, observedUs and dequeuedUs for tagged R79 requests. Maximum synthetic full-ring JSON is 412,493 bytes; raise the bounded export cap from 384 to 416 KiB. Fixed native diagnostic runtime plus snapshot is 79,549 bytes under the existing 96 KiB cap.
- Preserve GPIOs, bit timing, NVS, payload bit policies and dashboard design. Parallel vehicle original frames remain present; actual latency, bus errors and Summon Range effects require field validation.

# P4-CAN Universal v3.34.3 — 2026-11-04

- Service authorized R79 periodic additions and retries during unrelated RX backlog, at the existing bounded RX slice and batch checkpoints. Replace whole software queue-empty gating with a native relevant-MUX readiness check; preserve retry due/index while readiness or state refresh is unavailable.
- Track standard DATA 0x3FD/DLC8 MUX0/1/2 boundaries at native hardware receive, before queue admission. Carry a boundary token with each RX queue item. A periodic window is eligible only when the latest observed boundary has been delivered and is MUX2.
- Recheck native MUX readiness at periodic admission and capture the boundary in the priority slot. Recheck the captured boundary before actual hardware load, including HAL RX that arrived after the interrupt event snapshot. Record RX_BOUNDARY cancellation for obsolete queued periodic requests. Ordinary software RX backlog does not invalidate a boundary.
- If RX arrives during the bounded HAL snapshot drain, defer unclassified work without cancelling the accepted periodic slot. RX-only interrupts and task-side service resume priority dispatch (or the preserved ordinary FIFO after genuine cancellation). Admission returns timeout for unclassified residual RX; direct-load diagnostic cancellation uses RX_PENDING. No double retirement on combined RX/TX events.
- Invalidate boundary readiness on unknown hardware loss and RX queue lifecycle resets. A dropped boundary cannot be acknowledged by an older queued frame; a new latest delivered MUX2 permits resynchronization. RX queue elements add one 32-bit token, with fixed per-controller state and no new ISR allocation.
- Preserve immediate recovery, periodic hard deadlines, AP/PARTY validity, YL VEHICLE CPU priority 6 versus PARTY/BODY 5, native R79 priority, protected ULC one-shots, ordinary FIFO, BODY isolation, bit timing, GPIOs, NVS and dashboard. Already active hardware TX remains nonpreemptable. Hardware reception and TX-register writes are not wire-atomic; field delivery and Summon Range effects require vehicle testing.

# P4-CAN Universal v3.34.2 — 2026-11-04

- Give YL VEHICLE (logical B / physical CAN1) CPU task priority 6, above PARTY/BODY task priority 5 on core 1. Other profiles retain priority 4/5. Keep the task sleep and bounded RX work so PARTY can update vehicle state.
- Service immediate R79 recovery after eight RX frames or one elapsed millisecond, with a cooperative 64-frame/four-millisecond drain cap. Use nonblocking authorization refresh and preserve pending due/index on contention. Service R79 before lower-priority periodic features. Allow periodic R79 only after actual empty RX or fresh empty-queue status, so unread MUX boundaries cannot be bypassed.
- Replace an untransmitted native IMMEDIATE/PERIODIC R79 slot with a newer valid IMMEDIATE, recording REPLACED and a new request identity. Preserve active hardware TX, ordinary FIFO and message counts. A pending request carrying an accepted ULC one-shot is protected from replacement; subsequent requests retain ordinary bounded retry behavior.
- Separate live AP permission expiry from the fixed periodic hard deadline. Valid allowed observations atomically renew the internal-RAM permission deadline; stale/invalid permission revokes generation even in inactive NON_AP. Keep native hold/generation/expiry rechecks and never revive an already-cancelled request across invalid state.
- Preserve PARTY gear/AP rules, BODY isolation, Mode 1, R79 highest native priority, bit timing, GPIO, payload transforms and dashboard. Continuous RX saturation can defer periodic work; per-call latency and hardware-active transmission are not preempted. No physical bus-error, delivery or Summon Range improvement is claimed without vehicle evidence.

# P4-CAN Universal v3.34.1 — 2026-11-03

- Isolate additional BODY (physical CAN2) faults on Model Y L from authorized R79 on VEHICLE (physical CAN1). Only the explicit guarded R79 priority route requires VEHICLE and PARTY readiness without BODY; ordinary feature TX retains its existing all-controller gate.
- Keep BODY BUS OFF/recovery/start failures local. Preserve BODY error/recovery diagnostics and retry installed-controller recovery through the existing status service; do not invalidate VEHICLE/PARTY observations or request a whole-subsystem restart solely for BODY failure.
- Base YL supervisor acquisition/sleep/stale decisions on the required VEHICLE/PARTY pair. Permit startup and controlled recovery with that pair healthy if additional BODY initialization fails. Non-YL behavior remains unchanged.
- Preserve PARTY gear/AP validity policies, final permission/generation/deadline checks, native R79 highest priority, ordinary FIFO, Mode 1 settings, GPIOs, bit timing, payloads and dashboard. Global maintenance, explicit reinitialize and genuine required-bus/task faults retain their existing behavior.
- No live BODY handle teardown is introduced. Missing/unrecoverable BODY may remain degraded until controlled reinitialization. This contains software fault propagation; physical bus errors, wire delivery, ECU reception and Summon Range effects remain unverified.

# P4-CAN Universal v3.34.0 — 2026-11-03

- Remove R79 Mode 2 runtime, mode selector, delayed state and configurable API. Stock reception and service now always use Mode 1. Preserve Mode 1 bit18/wait/reinjection settings. Legacy stored mode/Mode2 bytes are ignored; the existing schema-1 blob layout is preserved and retired bytes are normalized on save. Retired API parameters are rejected before any write, including mixed requests.
- Classify transient R79 TX barrier contention as timeout backpressure; retain invalid-state rejection for a missing lock and all actual policy/generation/hold failures. The selected admission budget yields without holding the TX barrier.
- Reserve and account bounded recovery under the short R79 state lock, without reacquiring the contested transport barrier. Fresh PARK_STANDBY/READY/ACTIVE retain recovery; stale/unknown gear without Summon evidence does not. Keep relative 5/15/30 ms delays and at most three recovery attempts. Contention now advances failure/index/exhaustion bookkeeping.
- Preserve an existing immediate recovery due time and attempt index when fresh stock admission fails again. Periodic work cannot replace immediate recovery; promotion from periodic to immediate retains the earlier due time and remaining budget. Final admission and dispatch still enforce permission, cancellation generation and periodic deadlines.
- Move Continuous AP NVS begin/write/end outside the shared TX barrier. Publish configuration/generation and cancel pending gestures only after successful persistence, under the short barrier.
- Preserve the native R79 priority slot, ordinary FIFO contents, nonpreemptable active hardware TX, YL CAN1 VEHICLE route, GPIOs, bit timing and payload policies. No actual CAN/vehicle test is implied; bus-error elimination and Summon Range effects remain unverified.

# P4-CAN Universal v3.33.12 — 2026-11-03

- Extend existing Mode1 bounded R79 retry eligibility to fresh real PARK_STANDBY, alongside Summon READY/ACTIVE. Immediate echo admission failure and eligible MUX2 periodic failure can now schedule recovery while parked.
- Preserve relative retry intervals of 5, 15 and 30 ms, at most three recovery attempts, latest-stock recomposition, final R79 permission checks, generation/cycle cancellation and periodic hard deadlines. NORMAL, stale/unknown gear without Summon evidence and unsupported priority values remain ineligible. The legacy helper name does not authorize FIFO clearing.
- Preserve Mode2 zero-wait behavior, bit transforms, native priority/FIFO, profile/GPIO/bus timing and dashboard. This improves software recovery coverage; actual CAN delivery, ECU acceptance and Summon Range flicker effects remain unverified.

# P4-CAN Universal v3.33.11 — 2026-11-03

- Move synchronous NVS work for country/map, LAB, Visual Speed Control, DMS/ISA and R79 AP settings outside the shared CAN TX barrier. Existing serialized web ownership (startup migrations before CAN tasks) remains; only final publication and cancellation generations use the brief barrier. Failed saves leave live settings unchanged. Do not widen R79 permissions or retry policies.
- Bound SNAPSHOT capture critical sections to 16 rows at a time. Freeze a fixed RX census and TX state; preserve each first overwritten latest RX value in fixed PSRAM so a multi-chunk snapshot remains coherent. Add reset/owner, config/mode, export and LAB off/on cancellation checks; do not publish partial history or archive data. Add 110,592 bytes of fixed PSRAM shadow storage and include it in reported capture memory. Whole snapshot work remains synchronous and proportional to captured IDs/slots.
- Keep preheating auto-off persistence pending after write/open failure and retry no more often than once per second. Explicit ON supersedes pending OFF; maintenance immediately attempts to flush outstanding OFF even during backoff and reports failure. CAN task performs no flash I/O for this work.
- Preserve YL CAN1 VEHICLE/R79 route, GPIOs, bus timing, native TX priority/FIFO, all R79 bit and permission policies, and dashboard assets. P-state audit found no additional authorized R79 producer emitting stock bits19/47; ordinary PARK_STANDBY still does not reserve a Summon-only retry after a failed echo. Native vehicle stock traffic remains present on the parallel CAN attachment.
- Physical flash latency, field bus-error rates and Summon Range effects remain unverified.

# P4-CAN Universal v3.33.10 — 2026-11-03

- Prevent shared CAN-B ULC/DMS/Visual Speed Control stock clones from entering the ordinary FIFO and later following a newer R79 message with old R79 bits. Use a dedicated standard 0x3FD/DLC8/MUX1 native immediate-only API, atomically checked against hardware occupancy, message backlog and R79 pending state.
- Return ESP_ERR_TIMEOUT when busy, without waiting, queueing, deleting unrelated traffic or promoting an ordinary frame to R79 priority. ULC requests remain pending until accepted or their existing expiration; DMS/vision are recomposed from the next fresh stock frame. A pending ULC request can also merge into the next authorized R79 message.
- Preserve generic ordinary FIFO behavior, BODY vision, R79 priority/cancellation/authorization, active hardware TX, CAN profiles/GPIO/timing and the dashboard. No additional ISR loop, queue metadata or heap allocation.
- Busy ordinary clone attempts can increase TX rejected/timeout counters. This is software backpressure, not a CAN bus error. Sustained congestion can delay an overlay or allow a one-shot to expire under its existing policy.
- Require the new package-owned admission symbol in final link validation. Actual vehicle flicker/bus-error effects remain unverified.

# P4-CAN Universal v3.33.9 — 2026-11-03

- Compose one-shot ULC cancellation into the authorized R79 MUX1 final message, including Mode 1/2 and periodic admission, and into an existing DMS/vision clone. Prevent a second stock-based ULC clone for an already claimed frame. Preserve ULC NOA, both-bus freshness and non-Summon checks; retain the request on failed admission.
- Replace RAW Research Capture's up-to-512 KiB interrupt-disabled PRE copy with archive reservation and bounded web-task service: at most 32 frames/512 bytes per lock, 16 chunks/8 KiB per call. Producers preserve one pending row before overwrite. Add 16 bytes of metadata with no extra PSRAM allocation; use bounded binary search for chronological history windows. Block export/retrigger/mode changes until reserved PRE rows are valid.
- Add a 15-second idle-progress timeout to diagnostic/research downloads. Abort stalled requests and readers, release polling, and show an English retry message. Positive chunks renew the deadline even without a percent change; progressing downloads have no fixed total-duration limit.
- Preserve CAN timing, GPIOs, routing, BODY listen-only, native priority and ordinary FIFO policy. Preheat changes are excluded. No field bus-error or flicker improvement is claimed.
- Known limits: already-admitted ordinary MUX1 clones can still dispatch after a later R79 request; existing SNAPSHOT capture and Reset metadata critical sections are unchanged. These require separate design work.

# P4-CAN Universal v3.33.8 — 2026-11-03

- Record YL physical CAN2 BODY successful native RX observations around ECC errors: four bounded windows, 16 preceding/16 subsequent observations, fixed 100 ms post deadline, explicit error sequences, observation ordering, controller session and overwrite/partial status. This does not recover the failed RX identifier or prove a physical cause.
- Keep completed windows through controller reconfiguration; reset live prehistory and close partial windows at a new configuration session. Capture is fixed internal RAM with no ISR allocation or flash writes.
- Add eight hard-reinitialize lifecycle events with begin/result times, reasons, request ordinal and timestamped cached counter/epoch context. Preserve them across controller installation and Reset Stats; reboot clears them.
- Fix traffic and controller status age snapshots so a concurrent RX/status update cannot underflow the unsigned age and falsely report Offline. Preserve rollover handling and existing UI design.
- Preserve BODY 500 kbit/s, 87.5% and LISTEN_ONLY, other bus timing/modes, saved GPIOs, routes, payloads and R79 priority. No field error reduction or timing-overhead claim is made.

# P4-CAN Universal v3.33.7 — 2026-11-02

- Add a Model Y L physical CAN2 BODY-only 87.5% sample-point comparison at unchanged 500 kbit/s and LISTEN_ONLY.
- Use legal XTAL40/BRP10, 4 MHz quanta, TSEG1 6, TSEG2 1, SJW1. Other buses/profiles retain SDK 80% timing.
- Export the selected installation timing in System Stats and CAN Error JSON; distinguish configured timing from hardware readback.
- Preserve R79 priority/authorization, routing, saved GPIOs, payloads, queue/recovery policy and dashboard design. No vehicle improvement is claimed.

# P4-CAN Universal v3.33.6 — 2026-11-02

- Capture actual controller-loaded TX ID, payload, flags, explicit R79 source, request token and software load time alongside each native ECC error. Retain identity but clear active on completion/lifecycle termination.
- Add bounded R79 queue/load/completion/cancellation history with reasons, and decoded gear/AP/Summon evidence with observation timestamps. Extend CAN Error JSON additively; record overwrites and interpretation limits.
- Invalidate previous-cycle periodic R79 on valid stock MUX0/1/2 before immediate admission, including after the periodic policy consumed its pending flag. Apply the same native cancellation guard to Mode 2 delayed work.
- Preserve ordinary TX FIFO, explicit R79 priority, payload transforms, authorization, physical bus/GPIO mappings, bit timing, YL CAN2 LISTEN_ONLY and dashboard appearance.
- This diagnostic patch does not establish the physical cause or guarantee removal of field bus errors. No hardware access is performed.

# P4-CAN Universal v3.33.5.1 — 2026-11-02

Build-only correction: validate Arduino-copied priority headers with the same exact optional original-path #line directive check used for C sources. Reject changed bytes, incorrect path/line, duplicate prefixes and shadow dependencies. All runtime headers/C sources are byte-identical to reviewed v3.33.5. The v3.33.5 target compiled/linked but publication was blocked by the header-copy checker.

# P4-CAN Universal v3.33.5 — 2026-11-02

- Give explicitly authorized R79 frames the next native TX opportunity before ordinary FIFO traffic without deleting queued frames. Reject ordinary admission while a valid R79 is pending; do not replace a pending priority frame.
- Recheck copied generation/cancellation/hold/deadline guards (including AP-enabled DAS freshness expiry) at dispatch, cancel pending R79 when manual authorization closes, and reset priority accounting on controller lifecycle changes.
- Make ordinary queue insertion and message accounting atomic with native dispatch; positive wait budgets yield outside the driver lock.
- Preserve YL CAN1 VEHICLE/R79 routing, all profile/GPIO/mode/payload policies, existing zero/2 ms R79 admission budgets, RX guards and deferred automatic persistence.
- Current hardware TX and CAN identifier arbitration remain unchanged. Field latency and bus-error effects require device validation.

# P4-CAN Universal v3.33.4.1 — 2026-11-02

Build-only correction: accept only Arduino's exact leading #line 1 directive for the selected package source in compiled-source verification. All four runtime corrections remain byte-identical to v3.33.4. The v3.33.4 target compiled and linked but publication was blocked by this overly strict checker; fresh v3.33.4.1 validation and paired build evidence are required.

# P4-CAN Universal v3.33.4 — 2026-11-02

- Reject DLC > 8 in a minimally patched, pinned package-owned native TWAI receive function; verify actual linked driver ownership and unchanged upstream source outside the guard.
- Remove R79 destructive shared TX queue flushes; preserve bounded recovery scheduling, authorization and payloads.
- Keep zero/2 ms admission budgets with zero-wait submissions under the barrier and unlocked yields between authorized attempts.
- Defer automatic BUS OFF NVS writes until confirmed maintenance stop; retain RAM export, dirty/error tracking and reset semantics. Unexpected power loss can discard deferred records.
- Preserve dashboard, physical CAN routes, GPIO, bit timing and profile mode policy. Field error reduction remains unverified.

# P4-CAN Universal v3.33.3 — 2026-11-02

- Fix undefined RX-to-TX flag propagation: clear destination flags before native receive, normalize successful RX to EXT/RTR only, and value-initialize the CAN-B task message.
- Preserve received ID/DLC/data and explicit direct-TX flags while preventing stale SS/SELF/DLC_NON_COMP/reserved bits from selecting unintended transmission behavior.
- Model the installed SDK's partial flag writes in transport regressions; cover dirty/reused destinations, three controllers, four EXT/RTR combinations, RX-to-TX copies, error/timeout counters and intentional direct-TX flag preservation.
- Preserve GPIO/NVS, profiles, timing, mode policy, HAL/ISR, queue sizes and feature payload logic. The software defect is verified; field bus-error/BUS-OFF elimination is not yet verified.

# P4-CAN Universal v3.33.2 — 2026-10-30

- Add a controlled YL-only passive isolation policy: physical CAN2 BODY uses LISTEN_ONLY during boot and reinstall. Keep CAN1 VEHICLE/R79 and CAN3 PARTY NORMAL; retain USB passive-all behavior and standard-profile modes.
- Report the effective mode in boot logs/API and mark TEC/REC frozen in listen-only. Reuse the Diagnostics soft note to prevent zero counters being mistaken for corrected signaling.
- Preserve500kbit/s/80% timing, GPIO/controller identities, queues, saved settings, R79 routes/waits/payloads and existing HAL/ISR/error capture. This is a diagnostic experiment, not a proven root-cause repair.

# P4-CAN Universal v3.33.1 — 2026-10-29

- Correct Model Y L labels across Home, setup, CAN GPIO, Diagnostics, API, exports and documentation: CAN 1 VEHICLE (original VH), CAN 2 BODY (additional bus), CAN 3 PARTY. Preserve physical identities, saved/default GPIO maps and standard-profile names.
- Extend opt-in R79 Timing Capture schema2 with same-bus/mux RX references, driver-call duration, actual gate-branch reasons and adjacent controller readiness. Retain original CAN decisions, calls, waits, payload/retry/recovery policies.
- Import existing CAN 2 ISR error evidence in the web task into the same CSV, retaining ISR time, import time, error sequence/ECC/TEC/REC/status, boot identity and explicit source-loss/snapshot/saturation/pending-tail metadata. Preserve HAL/ISR and existing64-error source rings; handle late stop/expiry tails without ISR PSRAM work.
- Preserve original dashboard style/controls. Diagnostic overhead, wire completion and actual flicker causality remain unverified on hardware.

# P4-CAN Universal v3.33.0 — 2026-10-29

- Remove the eight-pin CAN GPIO whitelist. Offer the P4 GPIO0–54 range while preventing concurrent use of the actual C6 transport pins6/14–19/54 and required hardware USB CDC/JTAG pins24/25. Preserve six-way duplicate blocking and reject out-of-range/invalid input.
- Derive API allowed pins from the shared boot/POST/record validator; expand editable source, embedded suggestions and validation without redesigning Settings. Document board wiring/I/O voltage considerations for other shared pins.
- Preserve the16-byte CRC record/version and existing saved mappings, defaults, Save & Reboot flow, reset behavior and all CAN timing, routes and HAL capture.

# P4-CAN Universal v3.32.0 — 2026-10-29

- Add Settings > CAN GPIO with existing menu/detail/field controls, active mapping display, complete six-pin validation and explicit Save & Reboot. Keep English labels and original Settings design; no new configuration polling when closed.
- Store one versioned checked physical mapping, load it once at boot, and use the same effective pins for native TWAI install, recovery, boot logs and diagnostics. Defaults remain BODY20/21, VEHICLE50/49 and PARTY26/27. Keep controller identities, routes, bit timing and frame policies.
- Reject partial, reserved, duplicate and corrupt maps. A present invalid record blocks CAN startup while retaining dashboard correction. Preserve wiring configuration during feature/setup resets; Factory Reset clears it. Maintenance/save failures are visible and never hot-apply pins.

# P4-CAN Universal v3.31.8 — 2026-10-29

- Move physical CAN 2 CHASSIS (YL: VEHICLE) from TX22/RX23 to TX50/RX49 for user-requested GPIO-path comparison. CAN 1 stays TX20/RX21 and CAN 3 stays TX26/RX27.
- Preserve the v3.31.7 ECC capture, controller identities, all feature routes, CAN timing/waits/policies, dashboard and saved settings. GPIO selection remains driver initialization work, with no added per-frame processing.
- Reconnect the CAN 2 transceiver TXD input to P4 GPIO50 and RXD output to P4 GPIO49 with power off. GPIO labels are not connector pin numbers. Hardware results and latency changes remain unverified.

# P4-CAN Universal v3.31.7 — 2026-10-28

- Capture raw ECC/type/direction/segment and adjacent TEC/REC/status at the existing P4 HAL error consumer, preserving its single read, IRQ registration and original decoding/flags.
- Add fixed-DRAM per-physical-bus 64-record error-only history with first/latest retention, boot scope, saturation and overwrite metadata. Extend the existing CAN Error JSON without changing dashboard design or polling.
- Pin the package-local HAL to upstream v5.5.5 and the actual SDK ABI. Gate OTA artifacts on final ELF/map owners, capture IRAM and state DRAM while preserving the native driver and TinyCrypt verification.
- Preserve CAN policies, timing, waits/retries/routes, stored settings and the installed SDK. No physical cause or failed RX frame identity is inferred from an error code alone.

# P4-CAN Universal v3.31.6 — 2026-10-28

- Add bounded boot-only physical CAN error journals, preserved first/latest error and fresh BUS OFF evidence, counter epochs, and TX submission/result, RX/service and recovery context.
- Correlate application-owned NVS mutation windows without adding error-triggered persistence. Preserve NVS contents, CAN decisions, bit timing, driver waits/retries/routes and SDK.
- Add a bounded coherent CAN Error JSON download to the existing Logs & Recovery controls; preserve Settings and Diagnostics navigation and the v3.31.5 TX CSV correction.

# P4-CAN Universal v3.31.5 — 2026-10-28

- Correct small BUS OFF TX CSV downloads to serialize a complete bounded response before sending, retaining all existing CSV fields and frozen evidence.
- Add managed physical-bus TX trace downloads to Diagnostics using existing controls. Preserve restored Settings, inline Diagnostics and all CAN/runtime/storage policies.

# P4-CAN Universal v3.31.4 — 2026-10-28

- Replace Diagnostics category/bus/detail navigation with eight inline accordion sections in one Diagnostics screen. Each CAN section directly exposes status, traffic, errors and recovery metrics.
- Open one section at a time, query only its existing section endpoint, and fence obsolete responses when selection/visibility changes. Keep direct reset/reinitialize confirmations and explicit downloads.
- Add smooth 200ms accordion expansion/collapse with keyboard, ARIA and closed-content focus handling. Preserve restored Settings, all existing diagnostic fields and all runtime/backend/CAN behavior.

# P4-CAN Universal v3.31.3 — 2026-10-28

- Restore Settings from the hash-verified v3.29.1 original: inline toggles and theme/refresh choices, Firmware row, descriptions, original colors and detailed page title/hero structure. Preserve current feature additions and approved removals.
- Keep Actions Menu as an original-style inline visibility toggle, independently of preheat engine state. Preserve current Bluetooth master API synchronization and visible-page status reads.
- Compare actual root controls and existing detail headers against the portable original reference at 320/390/430 px in light/dark. Keep CAN, persistence, transport and backend implementation unchanged.

# P4-CAN Universal v3.31.2 — 2026-10-28

- Restore shared warning-red text on Reboot, Reset Feature Settings, Reset Setup · Keep S3XY and Factory Reset using the existing nvsDanger class. Preserve ordinary menu colors and all confirmation behavior.
- Add actual Chromium computed-color regression checks for these actions at 320/390/430 px in both themes. Runtime/backend source and CAN behavior are unchanged.

# P4-CAN Universal v3.31.1 — 2026-10-28

- Restore the original Settings Features/System headings and always-visible menu rows; remove the major-category accordion layer. Keep existing detail pages, direct reset confirmations and English labels.
- Restore ordinary Diagnostics navigation rows without category expansion. Keep selected physical CAN/detail polling and all current diagnostic fields.
- Preserve preheat/Actions/Thermal, S3XY, R79 capture, profile-card simplification, YL VEHICLE/VH naming and all CAN/runtime/backend behavior.

# P4-CAN Universal v3.31.0 — 2026-10-28

- Add the supplied 3dfx Battery Preheat engine as a formal feature, retaining learned trip-ID selection, fixed source payloads, startup/transport guards, cadence/reply limits, target/no-heat shutdown, persistence and S3XY action semantics. Integrate only the feature into the current P4 framework rather than replacing the older whole firmware.
- Retain the Actions page and Thermal schematic from the supplied feature with current dashboard styling and visibility-scoped polling. Menu visibility remains independent of engine enable.
- Restrict accordion behavior to major Settings/Diagnostics categories; restore feature detail pages and direct confirmation for single actions/resets. Add approximately 200ms category expand/collapse/fade/chevron animation, including when the device requests reduced motion.
- Split Diagnostics into category navigation and selected detail views. CAN Status/Traffic/Errors/Recovery fetch only the selected physical bus/view while complete stats downloads remain available.
- Display Model Y L CAN 2 as VEHICLE (VH when abbreviated), without changing physical pins, enums or routes. Remove P4 profile-card bus/STALK/capability chips and their divider; retain internal feature support checks.
- Preserve current BLE ECC/security fixes, R79 Timing Capture, normal TLSSC, short TX OK labels and corrected CAN/paragraph alignment. No hardware behavior is established by host/browser checks.

# P4-CAN Universal v3.30.1 — 2026-10-28

- Fix centered physical CAN status text: remove the obsolete 56px/7px badge constraint and use the full column width with readable text. Keep controller-state and traffic-state decisions unchanged.
- Align direct card notes with the telemetry body inset, including expanded Home Details. Reuse the same readable paragraph size.
- Replace overlapping flex/Diagnostics-only row fixes with one shared telemetry grid. At 320/390px labels and values stack with the same left edge; at 430px values share a right edge. Explanatory rows retain their full-width paragraph behavior.
- Add actual Chromium text-range, baseline, inset and row-geometry regressions at all three widths in both themes. These checks catch alignment errors that overflow-only assertions missed.
- Keep backend production headers, CAN policies, API payloads, settings, polling and interactions byte-identical to v3.30.0.

# P4-CAN Universal v3.30.0 — 2026-10-28

- Combine physical BODY/CHASSIS/PARTY CAN indicators into one equal-width Home card, with optional RX-age/terminology details and unchanged state logic. Retain the short TX OK label.
- Expand full Settings controls inline with one item open at a time, including nested Mode H tuning. Poll only the open item. Preserve auto-save/Apply semantics, capture persistence and reset behavior, with common save-result feedback and short English labels.
- Move AP Control into R79 Mode and retain Timing Capture. Remove the menu visibility flag requirement from AP Control configuration only; runtime AP/transport safety remains. Consolidate Bluetooth Master into Wireless and retain the Devices shortcut.
- Leave only CAN Research Capture in LAB. Remove the five retired LAB screens and its live status board while retaining their existing firmware implementations.
- Fully remove Banned Car/TLSSC Restore state, profile capabilities, APIs and dedicated 0x331 path; preserve ordinary TLSSC. Keep cfg3282 at 14 bytes, ignore retired offsets 2/4 and write zero without shifting active settings.
- Rework Diagnostics for P4, measured internal RAM/PSRAM, Hosted C6/Wi-Fi, BLE and three physical TWAI controllers. Add validated section-specific stats, actual configured bitrate and counter lifetime metadata. Mark unavailable/stale telemetry; distinguish queue acceptance from wire completion.
- Reuse shared detail components in inline cards, wrap narrow selectors, improve 320px diagnostic readability and supply dark tokens for an unknown AP state. Preserve pin map, active CAN policies/waits/routes, recorder and BLE ECC/security fixes.

# P4-CAN Universal v3.29.4 — 2026-10-27

- Add opt-in ten-minute R79 timing capture in PSRAM, with physical-bus raw MUX0/1/2 task RX observations, driver submission calls and exact acceptance/error returns.
- Distinguish guard rejection before a driver call from failed enqueue. Preserve CAN waits, routing, payload transformations, gates, retries, bit timing, pins, NVS and v3.29.3 BLE fixes.
- Reuse the existing R79 panel controls for Start, Stop, CSV and status JSON. Freeze recordings for export, fence Stop/restart races and expose overflow/allocation failure without blocking CAN work.
- All timestamps are CPU software observations. No wire completion, ECU acceptance, vehicle compatibility or Summon flicker resolution is claimed.

# P4-CAN Universal v3.29.3 — 2026-10-27

- Backport Espressif's complete P4 TinyCrypt ECC fix (`9fd7cb7e606a06111e1b14be7f4e00d77d9cf3dd`) as package-owned C objects. Correct native/peripheral conversion and regularized 257-bit ECDH handling associated with peer DHKey Check Failed (`1291`). Keep Secure Connections, native randomness and bonding enabled.
- Check the actual linked NimBLE DHKey path with the Bluetooth Core known-answer vector before allowing BLE operations. A failure stops the host and blocks pairing for the boot; API statistics retain the check result.
- Verify final ELF/map ownership and reject the old SDK ECC archive members before OTA artifact publication. Add actual-C arithmetic regressions, original-code failure evidence and failure-path lifecycle checks.
- Retain the v3.29.2 discovery speed improvements and bounded security behavior. Preserve the user-confirmed net2 wiring, CAN policies, NVS schema and dashboard bytes. The installed SDK and completed packages are unchanged.

# P4-CAN Universal v3.29.2 — 2026-10-27

- Repair the P4 NimBLE security flow with one native owner, actual-encryption verification, a bounded and cancellable ten-second security wait, one confirmed missing-key repair, and detailed failure codes. Preserve native SC bonding while preventing Arduino GATT errors from reentering its unbounded security helper.
- Stop manual discovery promptly after Pair selection, reuse recent typed discovery addresses and retain the fresh-scan fallback for missing or expired observations. Keep multi-candidate selection and existing dashboard interactions.
- Drain host callbacks before clearing scan results or reusing BLE state. Retain operational and probe diagnostics independently of heavy logging.
- Preserve the user-selected net2 CAN pin map, YL/other vehicle routes, CAN/NVS implementation and editable dashboard bytes. Create fresh paired artifacts rather than reusing the original archive's older BIN.

# Changements du portage P4 — 25 octobre 2026

## Correctif réseau et diagnostics — net2

- Séquence réseau reprise du sketch fonctionnel fourni : GPIO6 en entrée, initialisation SDIO avant Wi-Fi, contrôle des erreurs, IP 192.168.4.1, aucune désactivation Hosted au démarrage et Bluetooth autorisé après le premier point d'accès réussi.
- Messages de démarrage avant le journal USB ; conservation des identifiants NVS lors d'un échec temporaire.
- Démarrage TWAI dans l'ordre physique 0/1/2 ; réception native non bloquante commune aux trois bus et comptage avant les traitements véhicule.
- Échantillonnage des états à 100 ms ; Diagnostics / Recovery présente BODY, CHASSIS et PARTY avec erreurs, appels RX et files indépendantes.
- Aucun flash ni essai matériel ; la cause unique de l'absence de RX rapportée reste à confirmer sur la carte.

## Portage initial

- Trois contrôleurs TWAI natifs, bus physiques BODY 20/21, CHASSIS 22/23, PARTY 26/27.
- Tous les profils utilisent les trois bus ; ancien VH Y L raccordé à BODY.
- ESP-Hosted C6 par SDIO, configuré avant Wi-Fi et Bluetooth.
- Réception, récupération, maintenance et écoute seule couvrent les trois contrôleurs.
- Accueil web à trois bus, télémétrie physique, captures de recherche et USB protocole 2.
- Suppression du pilote CAN externe et de son ancien transport matériel.
- Les anciennes notes de validation et l'historique du projet initial sont préservés dans l'archive de sauvegarde externe créée avant modification. Leurs résultats ne constituent pas une validation du P4.

- Nom P4-CAN dans le projet, le dashboard, le SSID par défaut, le BLE, les exports et les identifiants internes.
- Retrait de 19 en-têtes inaccessibles depuis le sketch et les tests, ainsi que de la prévisualisation ancienne et des binaires préliminaires. Les deux en-têtes de structure toujours utilisés sont renommés.

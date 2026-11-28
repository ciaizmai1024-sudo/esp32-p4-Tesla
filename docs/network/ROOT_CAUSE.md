# P0 Boot Crash investigation

**Status: `ROOT_CAUSE = HIGH_CONFIDENCE_STATIC_HYPOTHESIS; BACKTRACE_UNCONFIRMED`**

**`HARDWARE_VALIDATION = NOT_RUN`**

## Matching image and build artifacts

The reported boot line `ELF file SHA256: 861c016a4` matches the first 9 hex digits of the local REV3.X ELF:

- Firmware: v3.36.2, `ChipVariant=postv3` (device reported P4 revision 3.2, which maps to REV3.X)
- Firmware-source commit: `ba04b02` (`build: prepare v3.36.2 fullflash recovery images`)
- ELF full SHA-256: `861c016a41cb90f52dd83b957132d5f4743f4fe42bda4f569ecff0973f473cb2`
- ELF: `/tmp/p4live-v3362-postv3/build/P4-CAN-Universal-v3.36.2.ino.elf`
- MAP: `/tmp/p4live-v3362-postv3/build/P4-CAN-Universal-v3.36.2.ino.map`
- sdkconfig: `/tmp/p4live-v3362-postv3/build/sdkconfig`
- Arduino-ESP32 3.3.12; local SDK build configuration has `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` and `CONFIG_APP_ROLLBACK_ENABLE=y`.

The provided serial excerpt contains the assertion, ELF prefix and reset reason, but no `Backtrace:` program-counter list. Therefore `addr2line` cannot yet identify the actual first caller, and this report does not claim a decoded stack trace.

## Probable root cause

The strongest source-level regression is the asynchronous network-owner split introduced in commit `372986f`. The Arduino `app_main`/`initArduino` path reaches the sketch `setup()`; no application code explicitly initializes lwIP there. In Arduino-ESP32 3.3.12, the first `WiFi.mode()` enters `wifiLowLevelInit()`, initializes ESP-Hosted, then calls `Network.begin()` (`esp_netif_init()` and default event loop) before creating default Wi-Fi netifs. The refactored sketch launched the HTTP task concurrently with this sequence.

The regression path is:

1. `setup()` creates `NetworkManagerTask` and `webTask` independently.
2. The new `webTask()` registers routes and calls `server.begin()` immediately.
3. `WebServer::begin()` calls `NetworkServer::begin()`, which creates/binds/listens on a BSD socket (`socket()`, `bind()`, `listen()`). Those calls enter lwIP and can reach `tcpip_send_msg_wait_sem()`.
4. At the same time, the network manager is only beginning `wifiApBootStart()` → `p4NetworkBeginWifi()` → `WiFi.mode()` → ESP-Hosted/Wi-Fi/Arduino `Network.begin()`/ESP-NETIF initialization. There was no readiness synchronization between these tasks.

The pre-split `webTask()` called `p4NetworkBeginWifi()` and completed an AP start before reaching `server.begin()`. The split removed that ordering guarantee. This race is consistent with the exact `Invalid mbox` assertion and repeated software resets, but still requires the missing backtrace for callsite confirmation.

### Static call-chain comparison

**Before the split (source at `372986f^`):**

```text
webTask -> p4NetworkBeginWifi -> WiFi.mode / ESP-Hosted / Network.begin
        -> wifiApActivate -> softAPConfig/softAP -> server.begin -> socket/lwIP
```

**After the split (v3.36.2):**

```text
setup -> create networkManagerTask
      -> create webTask
webTask -> server.begin -> socket/lwIP       [can win the scheduling race]
networkManagerTask -> p4NetworkBeginWifi -> WiFi.mode / ESP-Hosted / Network.begin
```

The serial excerpt did not include PCs, so a before/after **crash** backtrace comparison is unavailable. Symbol-level addr2line on the matching v3.36.2 ELF confirms the candidate path symbols: `0x4005a41e -> WebServer::begin()` (`WebServer.cpp:69`) and `0x40058134 -> NetworkServer::begin(unsigned short)` (`NetworkServer.cpp:75`). These are function entry addresses, not PCs from the reported crash. On the next capture, retain every line from `assert failed` through `Backtrace:` and reset; use the matching ELF above with `riscv32-esp-elf-addr2line -pfiaC -e <ELF> <PC...>`.

## Network initialization audit

- `p4NetworkPrepare()` only configures ESP-Hosted SDIO pins; it is not a lwIP readiness signal.
- `p4NetworkBeginWifi()` calls Arduino `WiFi.mode()`. The manager performs AP configuration/start after that returns; STA join is requested only after Hosted/Wi-Fi start. NAPT follows STA connection.
- DNS responder creation is downstream of successful AP startup. OTA is registered in the HTTP task, so it likewise depends on the HTTP listener.
- The unsafe consumer was the former HTTP listener start: `webTask()` called `server.begin()` without waiting for the manager. `WebServer::begin()` calls `NetworkServer::begin()` and opens a TCP socket. Those routines use lwIP and require the TCP/IP mailbox.
- No independent `app_main` networking initializer or stack-ready event existed. The v3.36.3 event group is signaled after successful AP start; HTTP waits for it. `HTTP_READY` is signaled only after `server.begin()`.
- Persistent Wi-Fi/AP/Hosted initialization failure is retried by the manager. It no longer intentionally reboots solely because the network manager or HTTP task could not be allocated. Pending OTA images are only confirmed after AP+HTTP readiness; the OTA health deadline requests rollback if readiness never arrives.

## v3.36.3 mitigation

- Create a FreeRTOS event group before starting network tasks.
- Signal `AP_READY` only after `p4NetworkStartAp()` succeeds. `webTask()` blocks on that event before `server.begin()`; no fixed delay is used as a readiness substitute.
- Signal `HTTP_READY` only after `server.begin()`. This is the OTA image health checkpoint.
- If network/web task allocation fails, or network startup does not reach AP+HTTP readiness, do not intentionally reboot a healthy CAN runtime. Keep the network manager retry/degraded path and serial diagnostics available.
- The ESP-IDF rollback-enabled build now defers the default early OTA confirmation, marks an OTA image valid after AP+HTTP readiness, and requests the prior OTA slot after a bounded health-failure deadline. This does not recover an image installed by a FULLFLASH that erased the previous OTA slot; it protects subsequent OTA updates with a valid prior slot.
- lwIP assertions and watchdogs are unchanged; no full NVS erase or partition-layout change is introduced.

## Verification limits and next evidence

- Host/static tests: `tests/test_network_stack_startup.py`, `tests/test_network_manager_owner.py`, and `tests/test_compile_defaults.py` PASS; DNS/CNAME and Dashboard Host tests PASS.
- Firmware compile: v3.36.3 Chinese REV3.X and REV1.X OTA both compile. Internal RAM reported 57% (REV3.X: 188,760 bytes used; REV1.X: 188,768 bytes used). The new strong `verifyRollbackLater` symbol is present in both ELFs; rollback options are enabled in both sdkconfigs.
- v3.36.3 REV3.X ELF SHA-256: `7827d2a44a273167d1bd10ec2352c7e850f62a52dbcd63748694345877294b98`; MAP: `e2083187045b83b24609d5d57736712f37465183481cd14f842559f73358ef07`.
- v3.36.3 REV1.X ELF SHA-256: `0b5f379f15fd620a29a81bf774d02aeda867387237ed9817309e7afee9e5974e`; MAP: `fc60c802ea7bb0beb7a90b27913019c77eaac3f29301f2dc59ba3e85bfbc1e46`.
- ELF/MAP/sdkconfig and USB component images are staged under `p4live/out/P0-BOOT-CRASH/v3.36.3/`; SHA-256 manifests verify. `nm` confirms a strong `verifyRollbackLater` symbol in both ELFs; both sdkconfigs enable bootloader/app rollback. Runtime rollback has not been exercised.
- `HARDWARE_VALIDATION = NOT_RUN`: this environment cannot access the user's Mac serial device `/dev/cu.wchusbserial5CF71819941`; the required isolated bench board is not attached here.
- The requested 30 cold starts, 30 software restarts, 100 AP client connect/disconnect cycles, two-hour soak, OTA rollback, and HTTP/DNS/AP checks remain **NOT RUN**. Do not treat compilation or host tests as hardware PASS.
- A full UART backtrace with PCs is still required to replace the static root-cause hypothesis with addr2line-confirmed caller evidence.
- To close the root-cause item, capture the complete panic backtrace from the matching board/ELF and verify the first caller with addr2line. To close the fix, perform the requested bench matrix and archive full UART logs.

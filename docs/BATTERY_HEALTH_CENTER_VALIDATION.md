# Battery Health Center validation report — v3.38.3

## Baseline

- Repository baseline: `main`, commit `7e222e9` (`v3.38.0`), matching the inspected remote baseline before this work.
- Device target: Tesla Model Y CATL LFP, 108 observed BMS brick groups.
- Three earlier CAN captures plus `can_capture/行驶.csv`, `can_capture/P4-CAN_BATTERY_CAPTURE.csv`, and `can_capture/P4-CAN_BATTERY_CAPTURE 静止加速动能回收.csv` were analyzed. The files remain local user data and are excluded from firmware staging. No raw captures or credentials are included in the report/build.

## Implemented and checked

- Passive battery telemetry and 108-brick voltage monitoring remain read-only; no CAN/UDS requests or control frames are added.
- Dashboard reports fresh-cell mean, median, P5/P95, MAD, and standard deviation. These are descriptive voltage-distribution statistics, not SOH or a fault diagnosis.
- Optional owner-entered reference capacity/type can be saved in the existing NVS namespace `batteryhealth`; there is no default reference. Saving a reference alone does not produce SOH.
- 0x292 BOL-like data is now required to be within the plausible 10–102.2 kWh range and stable within 0.5 kWh during a run; otherwise API/dashboard and decoded CSV field report it unavailable. Raw frames remain in the export.
- DBC-supported 0x3F2 mux 4–11 per-module counters are now decoded and exposed through the API/dashboard and battery CSV; Host tests cover module mapping.
- Added pure functions for fixed-point current/energy integration, capacity/SOH eligibility gates, and apparent-DCR event quality filters, including a 2 s low-load baseline requirement. Host synthetic tests cover arithmetic, rejection gates, and cell statistics.
- The offline replay tool supports both ResearchCapture and dedicated firmware Battery Capture CSVs, reports aggregates only, and supports synthetic DCR fixtures; local raw CSVs are not copied into firmware staging or repository history.
- Existing PSRAM ring capture, manual idle/charge/acceleration/regen labels, and CSV export remain the available dynamic-data acquisition path.
- `0x352` capacity values are deliberately N/A: observed selector values 0/1/2 conflict with the pinned DBC's non-multiplexed layout and generate physically inconsistent values if decoded directly.
- `tools/analyze_battery_capture.py` replays all three input schemas, including firmware battery exports. The charge and mixed-motion captures each contain 16,384 ring records; the mixed-motion capture has no manual phase markers (all rows `idle`).
- Drive evidence: integrated pack energy was +188.7 Wh / -23.5 Wh / +165.2 Wh net; drive/regen counters were +190.3 Wh / +28.4 Wh / +161.9 Wh net (about 2.1% difference). SOC fell 79.7%→79.5%; positive current supports discharge direction for that capture only.
- Charge evidence: current stayed -15.7..-15.2 A, and over 48 s its integral was -76.79 Wh while the AC counter increased 76 Wh (1.04% difference). This supports negative-current charging direction for this capture. Four module AC counters also summed to 0.059 kWh over their common interval, matching the system AC counter (0% reported mismatch).
- DCR evidence remains below quality gates: the drive trace's longest `<10 A` interval is 919 ms and its best pair coverage is 102/108 (94.4%); the charge trace has no low-current baseline or ≥30 A step; the mixed-motion trace has a 2.05 s baseline but only 84/108 pairs (77.8%). Exploratory estimates are not diagnostics.
- The mixed-motion trace has inferred stationary, acceleration, and negative-current deceleration segments: speed 0→85.3 km/h, then down; current peaks +390.4 A and reaches -124.2 A. Over the aligned counter interval, current energy is +166.7/-123.4 Wh (net +43.3), while drive/regen counters give +166/-122.6 Wh (net +43.4), about 0.28% difference. This supports positive current as discharge and negative as regen for this capture.
- Its simultaneous `0x332` BMS brick spread ranges 4–18 mV (median10 mV): around269 A discharge it is18 mV; during about−122 A regen it is10–12 mV; stationary it is4–6 mV. This is load-dependent observation, not a health threshold.
- Its BOL-like raw field cycles through 0.1, 25.7, 51.3, and 76.9 kWh, so is rejected as unstable. SOC UI remains 100.0%; these short traces are not capacity tests and produce no SOH.

## Not delivered in this build

This is a foundation milestone, **not** the requested complete v4.0.0 Battery Health Center. The following are not implemented and must not be described as complete:

- Live DCR event state machine, per-brick DCR history/median/MAD, and load-step presentation.
- Live charge/discharge session integration, measured full-capacity estimation, and SOH output.
- Persistent 365-day daily history, history APIs, and retention/restore behavior.
- Six-tab on-device analysis UI.

The supplied captures improve current-sign and energy-counter evidence, and exercise offline motion/DCR analysis. They still do not meet DCR coverage/rest gates or provide a sufficiently large SOC-range capacity session. They do not validate SOH or hardware runtime behavior.

## Validation status

- Battery DBC decoder/BOL consistency tests: `tests/test_battery_monitor_pure.cpp` — Host pass.
- Pure health tests: `tests/test_battery_health_pure.cpp` — Host pass.
- Offline replay tests: `tests/test_analyze_battery_capture.py` — Host pass for both CSV formats, charge/discharge sign cross-checks, 3F2 module counters, and DCR gates.
- Battery capture CSV schema/CRLF test: `tests/test_battery_capture_csv_schema.py` — Host pass.
- Dashboard behavior: `tests/test_battery_monitor_dashboard.js` — Host pass.
- Build-input exclusion: `tests/test_build_p4_excludes_capture.py` — pass; raw captures are absent from the staged sketch.
- Dashboard JavaScript/DOM, polling, and battery controls: selected Host tests pass. `tests/test_dashboard.py` still has stale settings-order/reference-provenance assertions against the current baseline; `tests/test_dashboard_layout.js` could not run because Playwright is not installed. Windows packaging path skipped because PowerShell is unavailable.
- Battery CSV exporter regression: `tests/test_battery_capture_export.py` — pass; rows are coalesced into 4 KiB HTTP chunks and unavailable decoded fields are formatted lazily.
- OTA compile: v3.38.3 Chinese REV1.X and REV3.X both passed; program use 51%, globals 57% (189,832 bytes).
- SHA-256 sidecars verified:
  - REV1.X: `c0cb12ad0602ad5415dfa3a12d0fa96f859aa40087262fe4b995eda20cd8fedf`
  - REV3.X: `6d79095350eae5d84c93ada1eb36a9e8e2fd5233984781cad5ff909ce2e3d76e`
- Hardware bench / vehicle validation: `NOT_RUN`.
- Do not install on a vehicle as evidence of health-analysis correctness. Any future hardware validation must use the correct REV on a CAN- and vehicle-isolated bench.

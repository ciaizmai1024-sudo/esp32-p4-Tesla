# P4-CAN Universal Unlock v3.35.3

[![Build OTA Firmware](https://github.com/ciaizmai1024-sudo/P4can-universal-unlock/actions/workflows/build-ota.yml/badge.svg)](https://github.com/ciaizmai1024-sudo/P4can-universal-unlock/actions/workflows/build-ota.yml)

The ultimate solution for accessing all features using an ESP32-P4/C6 board + 3 × SN65HVD230 CAN transceivers.

DOESN'T WORK CORRECTLY BEFORE 2026.20 Update

[Dashboard Simulation](https://06066060606060.github.io/T-Unleash_APP/dashboard_demo.html)  
[仪表板模拟](https://06066060606060.github.io/T-Unleash_APP/dashboard_demo.zh-CN.html)

**Update 3.35.3**  
- Added Lighting option (Experimental)  
- Added Fix R79 injection error after AP disengage/reengage.  
- 
**Update 3.35.2**
- Added GPIO Settings.
- Added Battery Preheating Beta.
- Added experimental SmartShift feature from github.com/kl79613/P4Can-automatic-shifting
- Add FSD visualisation settings. (This will block AP & cause some autopark error!)  
- Added the S3XY action FSD Visualisation.
- Added Service mode entry.
- Organized settings for a better overview
- Added S3XY actions AP Lane Change
- Added zh-CN Variant
  and many more improvements check the changelog.


**Highlights:**

- Nag-killer
- Advanced EAP (automatically activates the turn signal in NOA)
- EU unlock (bypass R79 EU restrictions)
- Summon Unlock (±85 m) — ESP32-P4 stability fix
- Activate TLSSC if unavailable in your region
- Continuous AP (experimental)
- ISA chime suppression
- Country / Map Region Spoof
- Vision Speed Control Settings
- Pedal map settings
- S3XY Button Bluetooth Support (some fixes still needed)
- Toggle to restore the “Confirm Free Lane Change” setting (doesn't work in the EU; use Auto Blinker)
- Option to disable Driver Monitoring

A valid EAP/FSD subscription is required for some features.

Multiple operating modes supporting five vehicle profiles for Model 3/Y/YL.

**Android mobile dashboard:** [Download the Android APK](https://github.com/06066060606060/t2can-universal-unlock/releases/tag/android_1.2.1)

## Wiring

| Physical bus | Controller | TX | RX |
| --- | --- | --- | --- |
| CAN 1 BODY | TWAI 0 | GPIO20 | GPIO21 |
| CAN 2 CHASSIS | TWAI 1 | GPIO22 | GPIO23 |
| CAN 3 PARTY | TWAI 2 | GPIO26 | GPIO27 |

<p align="left">
  <img width="300" alt="ESP32-P4 wiring diagram" src="https://github.com/user-attachments/assets/7cbf03c8-ebb4-41c9-b624-cad1b8879684">
</p>

### Recommended hardware setup

Recommended setup for maximum performance and stability:

- ESP32-P4 + 3 × SN65HVD230
- 120-ohm resistors removed
- High-speed mode enabled

<p align="left">
  <img width="165" alt="SN65HVD230 high-speed mode configuration" src="https://github.com/user-attachments/assets/de1fab24-3905-4dbf-b603-205c5784e361">
   <img width="200" alt="ESP32-P4 board" src="https://github.com/user-attachments/assets/b2f7f3c3-9c50-4bff-a29d-fbed4a528866">
</p>

Hardware links:

- [Amazon — link 1](https://link.amazon/B05fkkBto)
- [Amazon — link 2](https://link.amazon/B0eL8me5V)

## Build

For a local incremental build, run:

```bash
python3 tools/build_p4.py ota
```

The OTA command builds the Chinese dashboard by default. Add `--english` for an English OTA. The helper stages the sketch at `p4live/src/P4-CAN-Universal-v3.35.3/`, keeps the reusable Arduino build cache in `p4live/build/`, and exports the named OTA to `p4live/out/`. `p4live/src/` and `p4live/build/` are git-ignored; local commit protection prevents accidental submission of visible `p4live/out/` artifacts. Use `--clean` only when a full rebuild is required.

GitHub Actions automatically builds Chinese `REV3.X` and `REV1.X` OTA files for pushes and pull requests to `main`. Download the binaries and SHA-256 files from the workflow run's **Artifacts** section. The workflow can also be started manually with **Run workflow**.

Use Arduino-ESP32 3.3.12 with the following settings:

- Board: `ESP32P4 Dev Module`
- Chip variant: **Check your chip revision**
- Flash size: 32 MB
- Partition scheme: `app3M_fat16M_16MB`
- PSRAM: enabled
- USB mode: Hardware CDC/JTAG
- CDC on boot: enabled

postv3:
```text
esp32:esp32:esp32p4:ChipVariant=postv3,FlashSize=32M,PartitionScheme=app3M_fat9M_16MB,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio
```
prev3:
```text
esp32:esp32:esp32p4:ChipVariant=prev3,FlashSize=32M,PartitionScheme=app3M_fat9M_16MB,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio
```

### Chip revision

Check your ESP32-P4 chip revision and build with correct settings: **V1.X or V3.X**.

<p align="left">
  <img width="150" alt="ESP32-P4 chip revision reference" src="https://github.com/user-attachments/assets/31ea6408-9702-4741-8c8c-eb6e9a7402b7">
   <img width="150" alt="ESP32-P4 revision screenshot" src="https://github.com/user-attachments/assets/fd9561af-b6ea-43ff-9279-cd1bedd10084">
</p>


## Firmware update and CAN research capture

- **Over-the-air update:** open Settings > Firmware Update in the dashboard and upload a `*.OTA.*.bin` file. The board reboots after a successful flash. OTA rewrites only the application partition; NVS settings are kept. Bootloader, partition table and the C6 coprocessor firmware are not changed. Upload only while the vehicle is parked.
- **Continuous CAN capture (RX only):** open Settings > CAN Research Capture, choose CAPTURE MODE "CONTINUOUS", pick a duration (10–120 s, default 60 s) and press Start continuous. Download the CSV after the run. Switch the mode back to RAW TRANSITION to use the A–D markers.

## ☕ Support the Project

<p align="left">
  <a href="https://tesla-mods.fkey.id/">
    <img height="30" alt="Donate with Crypto" src="https://img.shields.io/badge/Crypto-Donate-F7931A?style=for-the-badge&amp;logo=bitcoin&amp;logoColor=white">
  </a>
  <a href="https://www.paypal.com/donate/?hosted_button_id=Q2YMMMJYTAPJE">
    <img height="30" alt="Donate with PayPal" src="https://img.shields.io/badge/PayPal-Donate-00457C?style=for-the-badge&amp;logo=paypal&amp;logoColor=white">
  </a>
  <a href="https://www.buymeacoffee.com/xbmod">
    <img height="30" alt="Buy Me a Coffee" src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png">
  </a>
</p>

  **各位，开发这个很不容易，费了好大劲，请大家适当赞赏，让我有持续更新的动力**  
<p align="left">
<img width="250" alt="368" src="https://github.com/user-attachments/assets/003791f1-f670-44b9-8728-73e8b48a24a6" />

</p>


## Discord

[Join the project Discord server](https://discord.gg/euPbYG8Npc)

## License

GNU GPL v3 or later. See [LICENSE](LICENSE).

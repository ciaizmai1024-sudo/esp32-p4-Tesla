# v3.35.4 网络稳定性：基线记录

- 分支：`refactor/v3.35.4-network-stability`
- 基线提交：`fad6251`（main）；本分支首个提交为 README 中文化
- 基线固件版本：v3.35.3；本轮网络稳定性目标版本：v3.35.4
- Arduino CLI：1.6.0
- Arduino-ESP32：3.3.12（`esp32:esp32`，本地已安装）
- 本机 Arduino-ESP32 3.3.12 随附 ESP-IDF：v5.5.5；ESP-Hosted host library：2.12.13（本机 SDK `versions.txt`）。C6 从设备固件版本仍未在硬件读取
- C6 固件版本：未在本次基线中读取（串口日志 `Req_GetCoprocessorFwVersion` 仍未解决）
- 编译参数：`ChipVariant=postv3|prev3,FlashSize=32M,PartitionScheme=app3M_fat9M_16MB,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc,FlashMode=qio`

## 固件大小（编译输出）

| 产物 | 大小 |
| --- | --- |
| postv3 OTA（zh-CN） | 1,582,032 字节 |
| prev3 OTA（zh-CN） | 1,580,288 字节 |
| 程序存储占用 | 约 50%（上限 3,145,728） |
| 动态内存占用 | 165,096 字节（约 50%） |

## 网络相关代码规模

- `web_api.h` 6945 行，`p4_network.h` 107 行，`wifi_boot_sta.h` 208 行，`dns_allowlist.h` 310 行

## 宿主测试基线（修改前 HEAD）

- `test_wifi_boot_sta_host`、`test_network`、`test_dns_allowlist_pure`、`test_wifi_client_pure`：通过
- `test_p4_crypto_lifecycle.py`：通过
- `test_dashboard.py`：失败（HEAD 上即存在的既有断言问题，与本次改动无关）
- `test_variant_build_packaging.py`：需要 `powershell.exe`，本 Linux 环境无法运行

## 硬件测试

未进行。所有网络结论目前仅为静态分析与宿主测试结果。

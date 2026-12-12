# AP network address migration — v3.38.4

## Target and implementation

- SoftAP IPv4/gateway: `100.64.66.1`
- Netmask: `255.255.255.0` (`/24`)
- Explicit DHCP lease start: `100.64.66.2`; ESP32 Arduino 3.3.12 derives the bounded lease end as start + 10 (`100.64.66.12`). All are inside `100.64.66.0/24`; `.0` is network, `.1` is AP/gateway, `.255` is broadcast.
- DNS policy, upstream forwarding/cache/CNAME handling, and the existing manual/unknown DHCP DNS policy are unchanged. The DNS UDP socket now binds to the runtime `WiFi.softAPIP()`.
- SSID/password and STA hotspot data remain in their existing NVS namespaces. The AP address is a firmware default, not stored in NVS; no NVS erase or migration is performed.
- NAPT continues to use the SoftAP netif. If a connected STA subnet overlaps the AP subnet, the AP and STA are left up, NAPT is disabled, and `/api/wifi/status`, `/api/network/status`, and `/api/network/diag/status` report the conflict. The network manager does not restart either interface solely because of overlap; it retries NAPT only after the relation is disjoint.
- AP readiness gating, startup race protection, network-manager ownership, and OTA health/rollback behavior are unchanged.

## Address audit

Active defaults, AP startup, Dashboard fallback, demo data, and network tests use `100.64.66.1`. `WiFi.softAPIP()` remains the runtime source for API/DNS status. No integer/hex hard-coded form of `192.168.4.1` was found in active code.

Remaining old-address text is intentionally historical: old changelog entries, the pre-migration French `VALIDATION.md` record, and `tests/fixtures/settings_v3291_reference.html`, a frozen baseline fixture. Historical entries are not runtime configuration.

## Validation

- Host tests cover AP IP/gateway/netmask/DHCP lease start, non-overlapping and overlapping STA subnets (including a broader CGNAT `/10`), NAPT suppression without AP restart, and diagnostic rendering.
- Firmware build matrix: all four REV3.X/REV1.X × Chinese/English OTA targets compiled successfully. SHA-256:
  - Chinese REV3.X (default target, rebuilt separately): `dfa74810129a579ba078899941f4700acb942c01d21d4a57dedc93bd83aa04b4`
  - Chinese REV1.X: `850e21890ca07a6594a28c1ce42b22ff2fe69cea7086556d27c8bfa48fd6d8dc`
  - English REV3.X: `b338e6343f6f20094ba4bf1282036c7b3f666488860833e9040b06d3b53a50ff`
  - English REV1.X: `989e1d3157e3979194dda41008a6375300af4fc9a715abe00ef93a386fe5894f`
- Normal/default build policy remains Chinese REV3.X OTA only; other targets require explicit selection.
- `HARDWARE_VALIDATION = NOT_RUN`. No AP/DHCP/DNS/NAPT behavior has been asserted on hardware. No board or vehicle was flashed/tested as part of this change. Verify the new address on an isolated bench before use. After OTA, clients may need to forget/rejoin the AP or renew DHCP to obtain a `100.64.66.x` lease.

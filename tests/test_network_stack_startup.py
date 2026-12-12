"""Guard the P0 lwIP startup race and failed-network degradation path."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
api = (ROOT / "web_api.h").read_text().replace("\r\n", "\n")
sketch = next(ROOT.glob("*.ino")).read_text()

def between(text, start, end):
    a = text.index(start)
    b = text.index(end, a)
    return text[a:b]

web = between(api, "static void webTask(void *arg)", "\n}")
assert web.index("networkWaitApReady()") < web.index("server.begin()")
assert "portMAX_DELAY" in between(api, "static bool networkWaitApReady()", "static portMUX_TYPE networkDiagMux")

ap_start = between(api, "static bool wifiApStartOnce(", "static constexpr uint8_t WIFI_AP_FALLBACK_AFTER_FAILURES")
assert ap_start.index("p4NetworkStartAp(") < ap_start.index("networkSignalApReady()")
assert ap_start.index("networkSignalApReady()") < ap_start.index("dnsAllowOnApStarted()")
assert "networkSignalHttpReady()" in web

manager = between(api, "static void networkManagerTask(void *arg)", "static bool networkManagerStart()")
assert "otaBootHealthService()" in manager

setup = sketch[sketch.index("void setup()") : sketch.index("void loop()")]
assert setup.index("networkReadyEventInit()") < setup.index("networkManagerStart()")
assert "if (!networkManagerStart()) restartP4CanSafely();" not in setup
assert "verifyRollbackLater(void) { return true; }" in sketch
assert "esp_ota_mark_app_valid_cancel_rollback()" in sketch
assert "esp_ota_mark_app_invalid_rollback_and_reboot()" in sketch
ap_config=(ROOT/"ap_network_config_pure.h").read_text()
p4_network=(ROOT/"p4_network.h").read_text()
dns=(ROOT/"dns_allowlist.h").read_text()
assert "P4_AP_IPV4[4] = {100, 64, 66, 1}" in ap_config
assert "P4_AP_NETMASK_IPV4[4] = {255, 255, 255, 0}" in ap_config
assert "P4_AP_DHCP_LEASE_START_IPV4[4] = {100, 64, 66, 2}" in ap_config
assert "WiFi.softAPConfig(p4NetworkApAddress()" in p4_network
assert "udp.begin(apAddress,53)" in dns
print("PASS: HTTP waits for AP readiness, OTA confirmation waits for HTTP readiness, AP uses shared 100.64.66.0/24 config, DNS binds AP IP, and network failures degrade without reboot")

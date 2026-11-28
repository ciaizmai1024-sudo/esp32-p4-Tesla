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
print("PASS: HTTP waits for AP readiness, OTA confirmation waits for HTTP readiness, network failures degrade without reboot")

"""Static ownership checks for the NetworkManagerTask/WebServer split."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
api = (ROOT / "web_api.h").read_text().replace("\r\n", "\n")
sketch = next(ROOT.glob("*.ino")).read_text()

def section(start, end):
    a = api.index(start)
    b = api.index(end, a)
    return api[a:b]

web = section("static void webTask(void *arg)", "\n}")
manager = section("static void networkManagerTask(void *arg)", "\nstatic bool networkManagerStart()")
assert "server.handleClient()" in web
assert "wifiBootStaService" not in web and "wifiApBootStart" not in web
assert "WiFi." not in web and "p4NetworkBeginWifi" not in web
assert "wifiApBootStart()" in manager and "wifiBootStaService()" in manager
assert "wifiNetworkSnapshotPublish()" in manager

for start, end in [
    ("static void systemWirelessWriteStatus(", "static void systemRecoveryWriteStatus("),
    ("static String wifiApStatusJson()", "static String networkStatusJson()"),
    ("static String networkStatusJson()", "// GET /api/network/events"),
]:
    body = section(start, end)
    assert "wifiNetworkSnapshotRead()" in body
    assert "WiFi." not in body

assert "wifiBootStaPersistConfig(ssid.c_str()" in api
apply = section("static void wifiBootStaApplyCommand(", "static void httpWifiStaApply(")
assert "wifiBootStaReloadConfig()" in apply
assert "networkManagerStart()" in sketch
assert sketch.count("networkManagerStart()") == 3
print("PASS: Wi-Fi/Hosted control is isolated from HTTP; diagnostic routes read the manager snapshot")

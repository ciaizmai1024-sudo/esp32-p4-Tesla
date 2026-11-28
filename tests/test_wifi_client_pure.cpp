// Host test for wifi_client_pure.h (no hardware, no firmware build).
// Build: g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I. tests/test_wifi_client_pure.cpp
#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include "../wifi_client_pure.h"

static bool ssid(const char *s) { return wifiClientSsidValidPure(s, std::strlen(s)); }
static bool pass(const char *s) { return wifiClientPasswordValidPure(s, std::strlen(s)); }
static bool allowed(const char *q, const char *list) {
  return wifiClientDomainAllowedPure(q, std::strlen(q), list, std::strlen(list));
}
static bool listValid(const char *l) { return wifiClientAllowlistValidPure(l, std::strlen(l)); }
static bool normalize(const char *in, char *out, size_t *n) {
  return wifiClientDomainNormalizePure(in, std::strlen(in), out, WIFI_CLIENT_DOMAIN_BUF_LEN, n);
}

static void testSsid() {
  // Length bounds: 1..32 accepted, 0 and 33 rejected.
  assert(!ssid(""));
  assert(ssid("a"));
  assert(ssid("abcdefghijklmnopqrstuvwxyz012345"));  // 32 bytes
  assert(!ssid("abcdefghijklmnopqrstuvwxyz0123456"));  // 33 bytes
  // Control characters rejected anywhere in the name.
  assert(!ssid("bad\nname"));
  assert(!ssid("bad\tname"));
  assert(!ssid("\x7F"));
  assert(!wifiClientSsidValidPure("a\0b", 3));  // embedded NUL is a control character
  // Spaces and UTF-8 bytes are allowed.
  assert(ssid("My iPhone"));
  assert(ssid("\xE6\x89\x8B\xE6\x9C\xBA"));  // 6 bytes of UTF-8
  assert(!wifiClientSsidValidPure(nullptr, 1));
}

static void testPassword() {
  assert(pass(""));                       // open network
  assert(!pass("1234567"));               // 7 bytes: below WPA minimum
  assert(pass("12345678"));               // 8 bytes
  assert(pass("123456789012345678901234567890123456789012345678901234567890123"));  // 63 bytes
  assert(!pass("1234567890123456789012345678901234567890123456789012345678901234"));  // 64 bytes
  assert(!pass("passw\x01rd"));
  assert(!wifiClientPasswordValidPure(nullptr, 8));
}

static void testBackoff() {
  assert(wifiClientBackoffMsPure(0) == 30000u);
  assert(wifiClientBackoffMsPure(1) == 30000u);
  assert(wifiClientBackoffMsPure(2) == 30000u);
  assert(wifiClientBackoffMsPure(255) == 30000u);
}

static void testPeriodicJoinRetry() {
  WifiClientState s=wifiClientInitPure(true,true);
  assert(wifiClientBeginAttemptPure(s,1000,false));
  assert(wifiClientOnFailedPure(s,21000));
  wifiClientSchedulePeriodicRetryPure(s,21000,1000,30000);
  assert(s.nextAttemptMs==31000u);  // 30 s between attempt starts, not after timeout
  assert(!wifiClientBeginAttemptPure(s,30999,false));
  assert(wifiClientBeginAttemptPure(s,31000,false));

  // A late service tick schedules a full interval, never a burst of retries.
  assert(wifiClientOnFailedPure(s,61000));
  wifiClientSchedulePeriodicRetryPure(s,61000,31000,30000);
  assert(s.nextAttemptMs==91000u);

  // The fixed retry schedule remains wrap-safe.
  WifiClientState w=wifiClientInitPure(true,true);
  assert(wifiClientBeginAttemptPure(w,0xFFFFFFF0u,false));
  assert(wifiClientOnFailedPure(w,0x00000004u));
  wifiClientSchedulePeriodicRetryPure(w,0x00000004u,0xFFFFFFF0u,30u);
  assert(w.nextAttemptMs==0x0000000Eu);
  assert(!wifiClientBeginAttemptPure(w,0x0000000Du,false));
  assert(wifiClientBeginAttemptPure(w,0x0000000Eu,false));
}

static void testStateConnectSuccess() {
  WifiClientState s = wifiClientInitPure(true, true);
  assert(s.phase == WIFI_CLIENT_DISCONNECTED && s.autoConnect);
  assert(wifiClientBeginAttemptPure(s, 1000, false));  // boot auto-connect
  assert(s.phase == WIFI_CLIENT_CONNECTING);
  assert(!wifiClientBeginAttemptPure(s, 1001, true));  // already connecting
  assert(wifiClientOnConnectedPure(s));
  assert(s.phase == WIFI_CLIENT_CONNECTED && s.failures == 0);
  assert(!wifiClientBeginAttemptPure(s, 2000, true));  // already connected
  assert(!wifiClientOnConnectedPure(s));               // not connecting any more
}

static void testStateNoAutoAtBoot() {
  WifiClientState s = wifiClientInitPure(true, false);
  assert(s.phase == WIFI_CLIENT_DISCONNECTED && !s.autoConnect);
  assert(!wifiClientBeginAttemptPure(s, 1000, false));  // auto disabled
  assert(s.phase == WIFI_CLIENT_DISCONNECTED);
  assert(wifiClientBeginAttemptPure(s, 1000, true));    // manual connect still works
}

static void testStateNoCredentials() {
  WifiClientState s = wifiClientInitPure(false, true);
  assert(s.phase == WIFI_CLIENT_NO_CREDENTIALS && !s.autoConnect);
  assert(!wifiClientBeginAttemptPure(s, 1000, false));
  assert(!wifiClientBeginAttemptPure(s, 1000, true));  // nothing to connect with
}

static void testStateRetryBackoff() {
  WifiClientState s = wifiClientInitPure(true, true);
  assert(wifiClientBeginAttemptPure(s, 0, false));
  assert(wifiClientOnFailedPure(s, 0));                 // fixed 30 s retry cadence
  assert(s.phase == WIFI_CLIENT_RETRY_WAIT && s.failures == 1 && s.nextAttemptMs == 30000u);
  assert(!wifiClientBeginAttemptPure(s, 29999, false));
  assert(wifiClientBeginAttemptPure(s, 30000, false));
  assert(wifiClientOnFailedPure(s, 30000));
  assert(s.nextAttemptMs == 60000u);
  assert(wifiClientBeginAttemptPure(s, 60000, false));
  assert(wifiClientOnFailedPure(s, 60000));
  assert(s.nextAttemptMs == 90000u);
  assert(wifiClientBeginAttemptPure(s, 90000, false));
  assert(wifiClientOnFailedPure(s, 90000));
  assert(s.nextAttemptMs == 120000u);
  assert(!wifiClientBeginAttemptPure(s, 119999, false));
  // Manual connect ignores the timer; success resets the failure count.
  assert(wifiClientBeginAttemptPure(s, 100000, true));
  assert(wifiClientOnConnectedPure(s) && s.failures == 0);
}

static void testStateManualRetryWhileAutoDisabled() {
  WifiClientState s = wifiClientInitPure(true, false);
  assert(wifiClientBeginAttemptPure(s, 0, true));
  assert(wifiClientOnFailedPure(s, 0));
  // Auto flag only controls the start from DISCONNECTED; a failed attempt keeps retrying.
  assert(!wifiClientBeginAttemptPure(s, 29999, false));
  assert(wifiClientBeginAttemptPure(s, 30000, false));
}

static void testStateDropAndReconnect() {
  WifiClientState s = wifiClientInitPure(true, true);
  assert(wifiClientBeginAttemptPure(s, 0, false));
  assert(wifiClientOnConnectedPure(s));
  assert(!wifiClientOnFailedPure(s, 100));              // not connecting: ignored
  assert(wifiClientOnLostPure(s, 10000));               // link dropped
  assert(s.phase == WIFI_CLIENT_RETRY_WAIT && s.nextAttemptMs == 40000u);  // retry after 30 s
  assert(!wifiClientOnLostPure(s, 10001));              // already waiting
  assert(!wifiClientBeginAttemptPure(s, 39999, false));
  assert(wifiClientBeginAttemptPure(s, 40000, false));  // reconnect
  assert(wifiClientOnConnectedPure(s));
}

static void testStateForgetAndResave() {
  WifiClientState s = wifiClientInitPure(true, true);
  assert(wifiClientBeginAttemptPure(s, 0, false));
  assert(wifiClientOnFailedPure(s, 0));
  wifiClientForgetPure(s);
  assert(s.phase == WIFI_CLIENT_NO_CREDENTIALS && !s.hasCredentials && !s.autoConnect);
  assert(s.failures == 0 && s.nextAttemptMs == 0);
  assert(!wifiClientBeginAttemptPure(s, 999999, true));
  assert(!wifiClientOnFailedPure(s, 0));  // nothing in flight

  wifiClientSaveCredentialsPure(s, true);
  assert(s.phase == WIFI_CLIENT_DISCONNECTED && s.hasCredentials && s.autoConnect);
  assert(wifiClientBeginAttemptPure(s, 0, false));
}

static void testStateChangeSsidWhileConnected() {
  WifiClientState s = wifiClientInitPure(true, true);
  assert(wifiClientBeginAttemptPure(s, 0, false));
  assert(wifiClientOnConnectedPure(s));
  wifiClientSaveCredentialsPure(s, true);  // caller drops the link first
  assert(s.phase == WIFI_CLIENT_DISCONNECTED);
  assert(wifiClientBeginAttemptPure(s, 100, true));  // new SSID attempt allowed
}

static void testStateMillisWrap() {
  WifiClientState s = wifiClientInitPure(true, true);
  const uint32_t nearWrap = 0xFFFFFFFFu - 1000u;
  assert(wifiClientBeginAttemptPure(s, nearWrap, false));
  assert(wifiClientOnFailedPure(s, nearWrap));          // next = nearWrap + 30000 (wraps)
  assert(!wifiClientBeginAttemptPure(s, nearWrap + 1000u, false));
  assert(!wifiClientBeginAttemptPure(s, nearWrap + 29999u, false));
  assert(wifiClientBeginAttemptPure(s, nearWrap + 30000u, false));
}

static void testLinkSync() {
  // Link comes up from DISCONNECTED (boot join done elsewhere): becomes CONNECTED.
  WifiClientState s = wifiClientInitPure(true, true);
  assert(!wifiClientSyncLinkPure(s, true, 0));
  assert(s.phase == WIFI_CLIENT_CONNECTED && s.failures == 0);
  // Drop reports true exactly once and schedules the 30 s retry.
  assert(wifiClientSyncLinkPure(s, false, 1000));
  assert(s.phase == WIFI_CLIENT_RETRY_WAIT && s.nextAttemptMs == 31000u);
  assert(!wifiClientSyncLinkPure(s, false, 2000));  // still down: no new drop
  assert(s.nextAttemptMs == 31000u);
  // Link returns while a retry is pending: back to CONNECTED.
  assert(!wifiClientSyncLinkPure(s, true, 3000));
  assert(s.phase == WIFI_CLIENT_CONNECTED);
  // Link up while CONNECTING (attempt succeeded) moves to CONNECTED too.
  assert(wifiClientBeginAttemptPure(s, 4000, true) == false);  // already connected
  WifiClientState c = wifiClientInitPure(true, true);
  assert(wifiClientBeginAttemptPure(c, 0, true));
  assert(!wifiClientSyncLinkPure(c, false, 100));  // not connected yet: no drop
  assert(c.phase == WIFI_CLIENT_CONNECTING);
  assert(!wifiClientSyncLinkPure(c, true, 200));
  assert(c.phase == WIFI_CLIENT_CONNECTED);
  // Forgotten credentials are not revived by a link that is already up.
  WifiClientState f = wifiClientInitPure(false, false);
  assert(!wifiClientSyncLinkPure(f, true, 0));
  assert(f.phase == WIFI_CLIENT_NO_CREDENTIALS);
}

static void testAttemptAndApFallback() {
  assert(!wifiClientAttemptExpiredPure(1000, 20999, WIFI_CLIENT_CONNECT_TIMEOUT_MS));
  assert(wifiClientAttemptExpiredPure(1000, 21000, WIFI_CLIENT_CONNECT_TIMEOUT_MS));
  // Wrap-safe: attempt started just before the millis() rollover.
  assert(wifiClientAttemptExpiredPure(0xFFFFFFF0u, 0x00000010u, 0x20u));

  // AP is needed only after the grace period, only while the link is down and no AP is up.
  assert(!wifiClientApFallbackDuePure(false, true, 1000, 30999, WIFI_CLIENT_AP_FALLBACK_MS));
  assert(wifiClientApFallbackDuePure(false, true, 1000, 31000, WIFI_CLIENT_AP_FALLBACK_MS));
  assert(!wifiClientApFallbackDuePure(true, true, 1000, 99999, WIFI_CLIENT_AP_FALLBACK_MS));  // AP already up
  assert(!wifiClientApFallbackDuePure(false, false, 1000, 99999, WIFI_CLIENT_AP_FALLBACK_MS));  // link up
}

static void testDomainNormalize() {
  char buf[WIFI_CLIENT_DOMAIN_BUF_LEN];
  size_t n = 0;
  assert(normalize("Example.COM", buf, &n) && n == 11 && !std::strcmp(buf, "example.com"));
  assert(normalize("  example.com.  ", buf, &n) && !std::strcmp(buf, "example.com"));
  assert(normalize("a-b.c9.example", buf, &n));
  assert(!normalize("", buf, &n));
  assert(!normalize(".", buf, &n));
  assert(!normalize("example", buf, &n));           // single label: rejected
  assert(!normalize("*.example.com", buf, &n));     // wildcard syntax rejected
  assert(!normalize("exa mple.com", buf, &n));
  assert(!normalize("_sip.example.com", buf, &n));  // underscore rejected
  assert(!normalize("-bad.example.com", buf, &n));
  assert(!normalize("bad-.example.com", buf, &n));
  assert(!normalize("a..example.com", buf, &n));    // empty label
  assert(!normalize(".example.com", buf, &n));
  assert(!normalize("example.com..", buf, &n));     // only one trailing dot is stripped
  assert(!normalize("ex\xC3\xA4mple.com", buf, &n));  // non-ASCII rejected
  assert(!normalize("example..com.", buf, &n));

  // Label length: 63 accepted, 64 rejected.
  char l63[64 + 8];
  std::memset(l63, 'a', 63);
  std::memcpy(l63 + 63, ".com", 5);
  assert(normalize(l63, buf, &n));
  std::memset(l63, 'a', 64);
  std::memcpy(l63 + 64, ".com", 5);
  assert(!normalize(l63, buf, &n));

  // Total length: 253 accepted, 254 rejected.
  // Labels: 3, 63, 63, 63, 57 characters plus 4 dots = 253 bytes.
  char longName[WIFI_CLIENT_DOMAIN_MAX_LEN + 2];
  std::memset(longName, 'a', 253);
  for (int i : {3, 67, 131, 195}) longName[i] = '.';  // labels: 3,63,63,63,61 chars
  longName[253] = '\0';
  assert(normalize(longName, buf, &n) && n == 253);
  char tooLong[WIFI_CLIENT_DOMAIN_MAX_LEN + 3];
  std::memset(tooLong, 'a', 254);
  for (int i : {3, 67, 131, 195}) tooLong[i] = '.';
  tooLong[254] = '\0';
  assert(!normalize(tooLong, buf, &n));

  // Output buffer must be large enough.
  char small[16];
  assert(!wifiClientDomainNormalizePure("example.com", 11, small, sizeof(small), &n));
}

static void testAllowlistValidation() {
  assert(listValid(""));                                  // empty list is valid
  assert(listValid("example.com"));
  assert(listValid("example.com\nexample.org\n\n  tesla.cn  \n"));  // blank lines skipped
  assert(!listValid("example.com\nbad name\n"));
  assert(!listValid("*.example.com"));
  assert(!listValid("com"));

  // Entry count: 64 accepted, 65 rejected.
  char list[64 * 20];
  size_t len = 0;
  for (int i = 0; i < 64; i++) len += (size_t)std::snprintf(list + len, sizeof(list) - len, "h%d.example.com\n", i);
  assert(wifiClientAllowlistValidPure(list, len));
  len += (size_t)std::snprintf(list + len, sizeof(list) - len, "extra.example.com\n");
  assert(!wifiClientAllowlistValidPure(list, len));
}

static void testAllowlistMatch() {
  const char *list = "example.com\ntesla.cn";
  assert(allowed("example.com", list));
  assert(allowed("a.example.com", list));
  assert(allowed("deep.a.example.com", list));
  assert(allowed("EXAMPLE.com", list));                  // case-insensitive
  assert(allowed("example.com.", list));                 // trailing dot ignored
  assert(allowed("api.TESLA.cn", list));
  assert(!allowed("badexample.com", list));              // suffix must start at a label
  assert(!allowed("example.com.evil.net", list));
  assert(!allowed("example.org", list));
  assert(!allowed("evil.com", list));
  assert(!allowed("example.co", list));
  assert(!allowed("", list));
  assert(!allowed("example.com", ""));                    // empty allowlist blocks everything
  assert(!allowed("_sip.example.com", list));            // invalid query fails closed
  assert(!allowed("*.example.com", list));
  // A list entry with invalid syntax never matches.
  assert(!allowed("bad.com", "com"));
  // Blank and whitespace-padded lines still match.
  assert(allowed("x.example.org", "\n  example.org \n"));
}

int main() {
  testSsid();
  testPassword();
  testBackoff();
  testPeriodicJoinRetry();
  testStateConnectSuccess();
  testStateNoAutoAtBoot();
  testStateNoCredentials();
  testStateRetryBackoff();
  testStateManualRetryWhileAutoDisabled();
  testStateDropAndReconnect();
  testStateForgetAndResave();
  testStateChangeSsidWhileConnected();
  testStateMillisWrap();
  testLinkSync();
  testAttemptAndApFallback();
  testDomainNormalize();
  testAllowlistValidation();
  testAllowlistMatch();
  std::puts("wifi client pure: OK");
  return 0;
}

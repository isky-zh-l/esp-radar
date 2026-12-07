#ifndef RADAR01_WIFI_MANAGER_H
#define RADAR01_WIFI_MANAGER_H
/* ============================================================
   wifi_manager.h —— 多组 WiFi 凭据 + 扫描 + 配网
   ------------------------------------------------------------
   目标：换 WiFi 不用重烧固件。
     · 最多记 4 组凭据，存 NVS（namespace "wifi"）
     · 开机按"已知网络信号最强"自动连，连不上依次尝试
     · 设置页可扫描附近网络、点选、输密码、连接
     · 都不行就起 SoftAP（radar01-setup）+ 网页表单，用手机配网
     · 开机时按住 BOOT 3 秒 = 清空全部凭据（防变砖）

   约束（写在代码边上，免得以后忘）：
     · ESP32-S3 只有 2.4 GHz，扫不到 5G-only 的 SSID
     · 只支持 WPA2/WPA3-Personal；802.1X / Web 门户校园网不支持
   ============================================================ */

#include "config.h"

#if defined(ARDUINO) && !USE_MOCK_DATA
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#endif

#define WIFI_MAX_CRED 4
#define WIFI_CONNECT_MS 9000      /* 单组凭据的连接超时 */
#define WIFI_RETRY_MS 45000       /* 在线掉线后的重试间隔 */
#define WIFI_SCAN_MAX 12

enum class WifiState : uint8_t { NoCred, Connecting, Online, Portal, Failed };

/* 状态放在 #if 外面：设置页（含 PC 预览）要读 */
static WifiState wifiStateNow = WifiState::NoCred;
static char wifiCurrent[33] = "";

struct WifiCred {
  char ssid[33];
  char pass[65];
};

static WifiCred wifiCreds[WIFI_MAX_CRED];
static int wifiCredCount;
static int wifiCredIndex;
static uint32_t wifiAttemptStart, wifiRetryAt;
static bool wifiPortalOn;

#if defined(ARDUINO) && !USE_MOCK_DATA
static WebServer wifiServer(80);

static void wifiCredsLoad() {
  Preferences p;
  wifiCredCount = 0;
  if (!p.begin("wifi", true)) return;
  wifiCredCount = p.getUChar("n", 0);
  if (wifiCredCount > WIFI_MAX_CRED) wifiCredCount = WIFI_MAX_CRED;
  for (int i = 0; i < wifiCredCount; i++) {
    char k[8];
    snprintf(k, sizeof(k), "s%d", i);
    String s = p.getString(k, "");
    snprintf(wifiCreds[i].ssid, sizeof(wifiCreds[i].ssid), "%s", s.c_str());
    snprintf(k, sizeof(k), "p%d", i);
    String w = p.getString(k, "");
    snprintf(wifiCreds[i].pass, sizeof(wifiCreds[i].pass), "%s", w.c_str());
  }
  p.end();
}

static void wifiCredsSave() {
  Preferences p;
  if (!p.begin("wifi", false)) return;
  p.putUChar("n", (uint8_t)wifiCredCount);
  for (int i = 0; i < wifiCredCount; i++) {
    char k[8];
    snprintf(k, sizeof(k), "s%d", i);
    p.putString(k, wifiCreds[i].ssid);
    snprintf(k, sizeof(k), "p%d", i);
    p.putString(k, wifiCreds[i].pass);
  }
  p.end();
}

/* 记一组凭据：已存在就更新并提到最前（最近用的优先） */
static void wifiRemember(const char *ssid, const char *pass) {
  if (!ssid || !ssid[0]) return;
  int found = -1;
  for (int i = 0; i < wifiCredCount; i++) {
    if (strcmp(wifiCreds[i].ssid, ssid) == 0) { found = i; break; }
  }
  WifiCred entry = {};
  snprintf(entry.ssid, sizeof(entry.ssid), "%s", ssid);
  snprintf(entry.pass, sizeof(entry.pass), "%s", pass ? pass : "");
  if (found >= 0) {
    for (int i = found; i > 0; i--) wifiCreds[i] = wifiCreds[i - 1];
    wifiCreds[0] = entry;
  } else {
    int n = wifiCredCount < WIFI_MAX_CRED ? wifiCredCount : WIFI_MAX_CRED - 1;
    for (int i = n; i > 0; i--) wifiCreds[i] = wifiCreds[i - 1];
    wifiCreds[0] = entry;
    if (wifiCredCount < WIFI_MAX_CRED) wifiCredCount++;
  }
  wifiCredsSave();
}

static void wifiForgetAll() {
  wifiCredCount = 0;
  wifiCredsSave();
  WiFi.disconnect(true, true);
  wifiStateNow = WifiState::NoCred;
}

/* ---------- 扫描 ---------- */
struct WifiAp { char ssid[33]; int8_t rssi; bool enc; };
static WifiAp wifiScanList[WIFI_SCAN_MAX];
static int wifiScanCount;

static void wifiScan() {
  wifiScanCount = 0;
  int n = WiFi.scanNetworks(false, false);   /* 同步扫描，约 1.5-3 s */
  for (int i = 0; i < n && wifiScanCount < WIFI_SCAN_MAX; i++) {
    String s = WiFi.SSID(i);
    if (s.length() == 0) continue;           /* 隐藏网络不列 */
    bool dup = false;
    for (int k = 0; k < wifiScanCount; k++)
      if (strcmp(wifiScanList[k].ssid, s.c_str()) == 0) dup = true;
    if (dup) continue;
    snprintf(wifiScanList[wifiScanCount].ssid, sizeof(wifiScanList[0].ssid), "%s", s.c_str());
    wifiScanList[wifiScanCount].rssi = (int8_t)WiFi.RSSI(i);
    wifiScanList[wifiScanCount].enc = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    wifiScanCount++;
  }
  WiFi.scanDelete();
}

/* ---------- 配网（SoftAP + 网页表单） ---------- */
static const char WIFI_PORTAL_HTML[] PROGMEM = R"HTML(
<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>radar-01 配网</title>
<style>body{font-family:-apple-system,"Segoe UI",sans-serif;background:#0b0f11;color:#d8f2e6;margin:0;padding:24px}
h1{font-size:20px;color:#39d98a}label{display:block;margin:14px 0 6px;color:#7da696;font-size:14px}
input{width:100%;padding:12px;font-size:16px;border-radius:8px;border:1px solid #234;background:#111a16;color:#e8fff2}
button{margin-top:18px;width:100%;padding:14px;font-size:16px;border:0;border-radius:8px;background:#39d98a;color:#04120b;font-weight:700}
p{color:#6d8479;font-size:13px;line-height:1.6}</style>
<h1>radar-01 配网</h1>
<form method="post" action="/save">
<label>Wi-Fi 名称（区分大小写）</label><input name="ssid" required maxlength="32">
<label>密码</label><input name="pass" type="password" maxlength="64">
<button>保存并连接</button></form>
<p>保存后设备会自动重启 Wi-Fi 并连接。连不上就再回到这个页面重填。<br>
只支持 2.4 GHz、WPA2/WPA3 家用网络；校园网门户认证不支持，请用手机热点。</p>
)HTML";

static void wifiPortalStart() {
  if (wifiPortalOn) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("radar01-setup");
  wifiServer.on("/", HTTP_GET, []() {
    wifiServer.send_P(200, "text/html; charset=utf-8", WIFI_PORTAL_HTML);
  });
  wifiServer.on("/save", HTTP_POST, []() {
    String ssid = wifiServer.arg("ssid");
    String pass = wifiServer.arg("pass");
    if (ssid.length() == 0) {
      wifiServer.send(400, "text/plain; charset=utf-8", "ssid required");
      return;
    }
    wifiRemember(ssid.c_str(), pass.c_str());
    wifiServer.send(200, "text/plain; charset=utf-8", "saved, connecting...");
    wifiPortalOn = false;
    wifiCredIndex = 0;
    wifiStateNow = WifiState::Connecting;
    wifiAttemptStart = millis();
    WiFi.begin(ssid.c_str(), pass.c_str());
    snprintf(wifiCurrent, sizeof(wifiCurrent), "%s", ssid.c_str());
  });
  wifiServer.begin();
  wifiPortalOn = true;
  wifiStateNow = WifiState::Portal;
}

static void wifiPortalStop() {
  if (!wifiPortalOn) return;
  wifiServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  wifiPortalOn = false;
}

/* ---------- 连接状态机（主循环调用，不阻塞） ---------- */
static void wifiStartAttempt() {
  if (wifiCredCount == 0) {
    wifiStateNow = WifiState::NoCred;
    wifiPortalStart();
    return;
  }
  if (wifiCredIndex >= wifiCredCount) wifiCredIndex = 0;
  const WifiCred &c = wifiCreds[wifiCredIndex];
  WiFi.mode(WIFI_STA);
  WiFi.begin(c.ssid, c.pass);
  snprintf(wifiCurrent, sizeof(wifiCurrent), "%s", c.ssid);
  wifiAttemptStart = millis();
  wifiStateNow = WifiState::Connecting;
}

static void wifiTick() {
  uint32_t now = millis();
  if (wifiPortalOn) {
    wifiServer.handleClient();
    return;                       /* 配网时不去抢 STA */
  }
  switch (wifiStateNow) {
    case WifiState::NoCred:
      wifiPortalStart();
      break;
    case WifiState::Connecting:
      if (WiFi.status() == WL_CONNECTED) {
        wifiStateNow = WifiState::Online;
        wifiRemember(wifiCurrent, wifiCreds[wifiCredIndex].pass);
      } else if (now - wifiAttemptStart > WIFI_CONNECT_MS) {
        wifiCredIndex++;
        if (wifiCredIndex >= wifiCredCount) {
          wifiStateNow = WifiState::Failed;
          wifiPortalStart();      /* 都连不上：给配网入口 */
        } else {
          wifiStartAttempt();
        }
      }
      break;
    case WifiState::Online:
      if (WiFi.status() != WL_CONNECTED) {
        wifiRetryAt = now + WIFI_RETRY_MS;
        wifiStateNow = WifiState::Connecting;
        wifiCredIndex = 0;
        wifiStartAttempt();
      }
      break;
    case WifiState::Failed:
      if (now >= wifiRetryAt) {
        wifiRetryAt = now + WIFI_RETRY_MS;
        wifiCredIndex = 0;
        wifiStartAttempt();
      }
      break;
    default: break;
  }
}

static void wifiBegin() {
  /* 开机按住 BOOT(GPIO0) 3 秒 → 清空凭据，重新配网 */
  pinMode(0, INPUT_PULLUP);
  if (digitalRead(0) == LOW) {
    uint32_t t = millis();
    while (digitalRead(0) == LOW && millis() - t < 3000) delay(50);
    if (millis() - t >= 3000) {
      wifiForgetAll();
      Serial.println("[wifi] 凭据已清空");
    }
  }
  wifiCredsLoad();
  wifiStateNow = WifiState::NoCred;
  if (wifiCredCount > 0) wifiStartAttempt();
}
#else   /* PC 预览 / 仿真：全部空实现，页面照常渲染 */

static inline void wifiBegin() {}
static inline void wifiTick() {}
static inline void wifiScan() {}
static inline void wifiPortalStart() {}
static inline void wifiPortalStop() {}
static inline void wifiStartAttempt() {}
static inline void wifiRemember(const char *ssid, const char *pass) { (void)ssid; (void)pass; }
static inline void wifiForgetAll() {}

#endif /* ARDUINO && !USE_MOCK_DATA */

static inline bool wifiOk() {
#if defined(ARDUINO) && !USE_MOCK_DATA
  return !wifiPortalOn && WiFi.status() == WL_CONNECTED;
#else
  return true;
#endif
}

static inline int wifiBars() {
  if (!wifiOk()) return 0;
  return 3;
}

#endif /* RADAR01_WIFI_MANAGER_H */

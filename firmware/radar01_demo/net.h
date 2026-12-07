#ifndef RADAR01_NET_H
#define RADAR01_NET_H
/* ============================================================
   net.h —— 传输层：WiFi / 定位 / 抓取
   ------------------------------------------------------------
   只负责"取到数据"。取失败返回 false，由调用方决定用缓存还是兜底。
   不含任何缓存逻辑，也不认识界面。
   ============================================================ */

#include "config.h"
#include "model.h"
#include "flight_data.h"
#include "settings.h"
#include "wifi_manager.h"

#if defined(HOST_PREVIEW) || USE_MOCK_DATA

/* ---------- 仿真 / 调试：不联网 ---------- */
static inline bool netConnectWifi() { return true; }   /* 真机改用 wifiBegin() */
static inline bool netLocate(float *lat, float *lon, char *city, int cap) {
  *lat = HOME_LAT; *lon = HOME_LON;
  strncpy(city, "CHANGSHA", cap - 1); city[cap - 1] = 0;
  return true;
}
static inline bool netFetch(float lat, float lon, FlightList &out) {
  (void)lat; (void)lon; (void)out;
  return false;                 /* 由 store.h 的 demoData 兜底 */
}

#else

#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <time.h>

static inline bool netClockReady() { return time(nullptr) >= 1704067200; }

/* 连接逻辑在 wifi_manager.h：多组凭据 + 扫描 + SoftAP 配网，
   这里只保留 httpsGet 之类的取数工具。 */

/* ---------- 通用 HTTPS GET ---------- */
static inline bool httpsGet(const char *host, const String &path, String &body, int timeout = 8000) {
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  client.setTimeout(timeout);
  client.setHandshakeTimeout(timeout / 1000);

  HTTPClient http;
  if (!http.begin(client, host, 443, path)) return false;
  http.setTimeout(timeout);
  http.setConnectTimeout(timeout);
  int code = http.GET();
  bool ok = (code == 200);
  if (ok) body = http.getString();
  else Serial.printf("[http] %s status=%d error=%s heap=%u\n", host, code,
                     HTTPClient::errorToString(code).c_str(), (unsigned)ESP.getFreeHeap());
  http.end();
  return ok;
}

/* ---------- 定位 ---------- */
static inline bool netLocate(float *lat, float *lon, char *city, int cap) {
  if (!wifiOk()) return false;
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(String("http://") + GEO_HOST + GEO_PATH)) return false;
  int code = http.GET();
  bool ok = false;
  if (code == 200) {
    String body = http.getString();
    const char *b = body.c_str(), *e = b + body.length();
    char status[16] = {0};
    float la, lo;
    if (jStr(b, e, "status", status, sizeof(status)) && !strcmp(status, "success") &&
        jNum(b, e, "lat", la) && jNum(b, e, "lon", lo) &&
        fabsf(la) <= 90 && fabsf(lo) <= 180) {
      *lat = la; *lon = lo;
      if (!jStr(b, e, "city", city, cap)) strncpy(city, "?", cap - 1);
      ok = true;
    }
  }
  http.end();
  return ok;
}

/* ---------- 抓取：主源失败自动切备源 ---------- */
static inline bool fetchFrom(const char *host, const char *fmt, FlightSource source, int radiusNm,
                             float lat, float lon, FlightList &out) {
  char path[96];
  snprintf(path, sizeof(path), fmt,
           String(lat, 4).c_str(), String(lon, 4).c_str(), radiusNm);

  String body;
  if (!httpsGet(host, String(path), body)) {
    Serial.printf("[net] %s 失败（连接）\n", host);
    return false;
  }
  int n = parseAircraft(body.c_str(), body.length(), out);
  if (n < 0) return false;
  out.updatedMs = millis();
  out.ok = true;
  out.source = source;
  Serial.printf("[net] %s → %d 架\n", host, n);
  return true;
}

/* 两个源做成运行期可切：g_settings.source 决定先打哪一个，失败再切另一个 */
static inline bool netFetchRadius(float lat, float lon, int radiusNm, FlightList &out) {
  if (!wifiOk()) return false;

  struct Src { const char *host, *path; FlightSource tag; };
  static const Src kSources[2] = {
      {ADSB_1_HOST, ADSB_1_PATH, FlightSource::AdsbLol},
      {ADSB_2_HOST, ADSB_2_PATH, FlightSource::AdsbFi},
  };
  int first = g_settings.source == 1 ? 1 : 0;
  int second = 1 - first;

  bool primary = fetchFrom(kSources[first].host, kSources[first].path, kSources[first].tag,
                           radiusNm, lat, lon, out);
  if (primary && out.count > 0) return true;
  if (fetchFrom(kSources[second].host, kSources[second].path, kSources[second].tag,
                radiusNm, lat, lon, out)) return true;
  return primary;
}

static inline bool netFetch(float lat, float lon, FlightList &out) {
  return netFetchRadius(lat, lon, (int)(g_settings.rangeKm / 1.852f) + 5, out);
}

static inline void netLookup(const FlightLookupKey &key, FlightLookup &out) {
  out = {};
  out.key = key;
  if (!wifiOk()) return;
  String body;
  if (key.callsign[0] &&
      httpsGet("api.adsbdb.com", String("/v0/callsign/") + key.callsign, body, 3500)) {
    out.hasRoute = parseFlightRoute(body.c_str(), body.c_str() + body.length(), out);
  }
  if (key.hex[0] &&
      httpsGet("hexdb.io", String("/api/v1/aircraft/") + key.hex, body, 3500)) {
    out.hasAircraft = parseAircraftRegistry(body.c_str(), body.c_str() + body.length(), out);
  }
  Serial.printf("[lookup] callsign=%s route=%d aircraft=%d destination=%s\n",
                key.callsign, out.hasRoute, out.hasAircraft,
                out.hasRoute ? out.destination.code : "");
}

#endif

#endif /* RADAR01_NET_H */

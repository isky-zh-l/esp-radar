#ifndef RADAR01_STORE_H
#define RADAR01_STORE_H
/* ============================================================
   store.h —— 本地缓存 + 兜底数据
   ------------------------------------------------------------
   分层设计：
     net.h   只会"取"，取失败就返回 false
     store.h 管"上次的成功结果"和"完全没有数据时的假数据"

   这样一来：断网 → 用上次缓存；第一次就没网 → 用 demo 数据。
   界面永远有东西可画。
   ============================================================ */

#include "model.h"

#if !defined(HOST_PREVIEW)
#include <Preferences.h>
#endif

/* ---------------- 缓存（NVS，掉电不丢） ---------------- */
static inline bool storeSave(const FlightList &l) {
#if defined(HOST_PREVIEW)
  (void)l; return false;
#else
  Preferences p;
  if (!p.begin("radar01", false)) return false;
  p.putUShort("count", (uint16_t)l.count);
  p.putUInt("ts", l.updatedMs);
  p.putBytes("items", l.items, sizeof(Flight) * (size_t)l.count);
  p.end();
  return true;
#endif
}

static inline bool storeLoad(FlightList &l) {
#if defined(HOST_PREVIEW)
  (void)l; return false;
#else
  Preferences p;
  if (!p.begin("radar01", true)) return false;
  uint16_t n = p.getUShort("count", 0);
  size_t sz = p.getBytesLength("items");
  if (n == 0 || n > MAX_FLIGHTS || sz != sizeof(Flight) * n) { p.end(); return false; }
  p.getBytes("items", l.items, sz);
  l.count = n;
  l.updatedMs = p.getUInt("ts", 0);
  l.ok = false;          /* 缓存不算"新鲜"，界面上要能看出来 */
  l.source = FlightSource::None;
  memset(l.telemetry, 0, sizeof(l.telemetry));
  p.end();
  return true;
#endif
}

/* ---------------- 兜底假数据 ---------------- */
static inline void demoData(float lat, float lon, FlightList &out) {
  static const struct { const char *cs; float dLat, dLon; int alt, gs, trk; } M[] = {
    {"MU1582",  0.045f,  0.030f, 33100, 469,  37},
    {"CZ6131", -0.030f,  0.070f, 33500, 461, 250},
    {"MU3230",  0.100f, -0.055f, 20900, 280, 118},
    {"CZ8549", -0.090f, -0.080f, 29000, 421, 305},
    {"HU7725",  0.140f,  0.150f, 36000, 478,  15},
    {"3U8888", -0.150f,  0.020f, 11500, 240, 200},
  };
  int n = sizeof(M) / sizeof(M[0]);
  out.count = 0;
  for (int i = 0; i < n && i < MAX_FLIGHTS; i++) {
    Flight &f = out.items[out.count++];
    memset(&f, 0, sizeof(f));
    strncpy(f.cs, M[i].cs, 8);
    f.lat = lat + M[i].dLat;
    f.lon = lon + M[i].dLon;
    f.altFt = (int32_t)M[i].alt;
    f.gsKt = (int16_t)M[i].gs;
    f.trackDeg = (int16_t)M[i].trk;
    f.valid = true;
  }
  out.updatedMs = millis();
  out.ok = false;
  out.source = FlightSource::Demo;
  memset(out.telemetry, 0, sizeof(out.telemetry));
}


/* ---------------- 仿真用：让假飞机按航向飞 ----------------
   真机不需要（数据本来就在动）。Wokwi 里如果不加这个，
   历史点永远在同一个位置，画不出轨迹。 */
#if defined(WOKWI_SIM) || defined(HOST_PREVIEW) || USE_MOCK_DATA
static inline void demoAdvance(FlightList &l, float dtSec) {
  for (int i = 0; i < l.count; i++) {
    Flight &f = l.items[i];
    if (!f.valid) continue;
    float km = (float)f.gsKt * 1.852f * dtSec / 3600.0f;
    float h = f.trackDeg * 0.0174533f;
    f.lat += (km * cosf(h)) / 110.57f;
    float coslat = cosf(f.lat * 0.0174533f);
    if (coslat < 0.05f) coslat = 0.05f;
    f.lon += (km * sinf(h)) / (111.32f * coslat);
  }
  l.updatedMs = millis();
}
#endif

#endif /* RADAR01_STORE_H */

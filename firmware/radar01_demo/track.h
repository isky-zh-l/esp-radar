#ifndef RADAR01_TRACK_H
#define RADAR01_TRACK_H
/* ============================================================
   track.h —— 历史轨迹记录（定长内存池，不做动态分配）
   ------------------------------------------------------------
   · 每架飞机一个槽位，按呼号匹配
   · 每架最多 TRK_POINTS 个点，满了就从头覆盖（环形）
   · 只保留最近 5 分钟，超时的点直接丢弃
   · 静止的目标不会刷点（位移小于阈值就不记），节省内存

   内存占用：12 槽 × 24 点 × 12 字节 ≈ 3.4 KB，开机就定死。
   ============================================================ */

#include "model.h"

#define TRK_SLOTS      MAX_FLIGHTS
#define TRK_WINDOW_MS  (5UL * 60UL * 1000UL)   /* 5 分钟 */
#define TRK_MIN_KM     0.03f                   /* 位移小于 30 米不记点 */
#define TRK_MIN_MS     1500UL                  /* 至少间隔 1.5 秒 */

struct TrkSlot {
  char     cs[9];
  TrkPoint pts[TRK_POINTS];
  uint8_t  n;       /* 有效点数 */
  uint8_t  head;    /* 下一个写入位置 */
  uint32_t last;    /* 上一次记录时间 */
  bool     used;
};

static TrkSlot g_trk[TRK_SLOTS];

static inline void trackReset() {
  for (int i = 0; i < TRK_SLOTS; i++) { g_trk[i].used = false; g_trk[i].n = 0; g_trk[i].head = 0; }
}

static inline TrkSlot *trackSlot(const char *cs, bool create) {
  if (!cs || !cs[0]) return nullptr;
  for (int i = 0; i < TRK_SLOTS; i++) {
    if (g_trk[i].used && strncmp(g_trk[i].cs, cs, 8) == 0) return &g_trk[i];
  }
  if (!create) return nullptr;
  for (int i = 0; i < TRK_SLOTS; i++) {
    if (!g_trk[i].used) {
      g_trk[i].used = true;
      g_trk[i].n = 0;
      g_trk[i].head = 0;
      g_trk[i].last = 0;
      strncpy(g_trk[i].cs, cs, 8);
      g_trk[i].cs[8] = 0;
      return &g_trk[i];
    }
  }
  return nullptr;   /* 池满：丢掉新目标，不扩容 */
}

/* 往槽里塞一个点 */
static inline void trackPush(TrkSlot *s, float lat, float lon, int32_t alt, uint32_t now) {
  if (!s) return;
  s->pts[s->head].lat = lat;
  s->pts[s->head].lon = lon;
  s->pts[s->head].altFt = alt;
  s->pts[s->head].t = now;
  s->head = (uint8_t)((s->head + 1) % TRK_POINTS);
  if (s->n < TRK_POINTS) s->n++;
  s->last = now;
}

/* 每帧调用：把当前所有飞机的位置记进去，并清理过期点 */
static inline void trackUpdate(const FlightList &list, uint32_t now) {
  for (int i = 0; i < list.count; i++) {
    const Flight &f = list.items[i];
    const char *key = flightTrackKey(f, list.telemetry[i]);
    if (!f.valid || !key[0] || strcmp(key, "????") == 0) continue;

    TrkSlot *s = trackSlot(key, true);
    if (!s) continue;

    bool need = (s->n == 0) || (now - s->last >= TRK_MIN_MS);
    if (need && s->n > 0) {
      /* 位移太小就不记（静止/抖动） */
      TrkPoint &p = s->pts[(s->head + TRK_POINTS - 1) % TRK_POINTS];
      float dLat = (f.lat - p.lat) * 110.57f;
      float dLon = (f.lon - p.lon) * 111.32f * cosf(f.lat * 0.0174533f);
      if (sqrtf(dLat * dLat + dLon * dLon) < TRK_MIN_KM) need = false;
    }
    if (need) trackPush(s, f.lat, f.lon, f.altFt, now);
  }

  /* 过期裁剪：5 分钟以前的和窗口外的扔掉 */
  for (int i = 0; i < TRK_SLOTS; i++) {
    TrkSlot &s = g_trk[i];
    if (!s.used) continue;
    uint8_t kept = 0;
    TrkPoint tmp[TRK_POINTS];
    for (int k = 0; k < s.n; k++) {
      int idx = (s.head + TRK_POINTS - s.n + k) % TRK_POINTS;
      if (now - s.pts[idx].t <= TRK_WINDOW_MS) tmp[kept++] = s.pts[idx];
    }
    for (int k = 0; k < kept; k++) s.pts[k] = tmp[k];
    s.n = kept;
    s.head = kept % TRK_POINTS;
    if (!kept) s.used = false;
  }
}

/* 取出某架飞机的历史（按时间从旧到新），返回点数 */
static inline int trackGet(const char *cs, TrkPoint *out, int max) {
  TrkSlot *s = trackSlot(cs, false);
  if (!s || s->n == 0) return 0;
  int n = s->n;
  if (n > max) n = max;
  for (int k = 0; k < n; k++) {
    int idx = (s->head + TRK_POINTS - s->n + k) % TRK_POINTS;
    out[k] = s->pts[idx];
  }
  return n;
}

#endif /* RADAR01_TRACK_H */

#ifndef RADAR01_WIND_DATA_H
#define RADAR01_WIND_DATA_H
/* ============================================================
   wind_data.h —— 风场数据与解析（纯数据，不联网、不画图）
   ------------------------------------------------------------
   数据源：open-meteo 的 current=wind_speed_10m,wind_direction_10m
   一次批量请求 8×8 = 64 个坐标，返回按请求顺序排的数组。

   注意 wind_direction_10m 是**来向**：0° 表示风从北边吹来。
   画箭头要用 θ = dir + 180°。这里统一换算成 (u, v)：
     u = 速度 × sin(θ)   （东向分量）
     v = 速度 × cos(θ)   （北向分量）
   画到屏幕上时 dx = u，dy = -v。
   ============================================================ */

#include <math.h>
#include <stdint.h>
#include <string.h>
#include "jsonlite.h"

#define WIND_N 8                       /* 8×8 个采样点 */
#define WIND_CELLS 16                  /* 画成 16×16 根风羽 */
#define WIND_POINTS (WIND_N * WIND_N)

enum class WindState : uint8_t { Offline, Loading, Ready, Cached, Error };

struct WindField {
  uint16_t speed10[WIND_POINTS];       /* 风速 × 10，m/s */
  uint16_t dir[WIND_POINTS];           /* 来向，度 0..359 */
  char     time[18];                   /* 观测时刻，如 2026-11-06T13:15 */
  uint32_t fetchedMs;
  int      count;
  bool     ok;
};

/* 解析 open-meteo 的批量返回。顺序即请求顺序（行优先）。 */
static inline bool windParse(const char *body, size_t len, WindField &out) {
  out = {};
  const char *p = body, *end = body + len;
  int n = 0;
  while (n < WIND_POINTS) {
    const char *cur = strstr(p, "\"current\"");
    if (!cur || cur >= end) break;
    const char *brace = strchr(cur, '{');
    if (!brace || brace >= end) break;
    const char *close = jMatchBrace(brace, end);
    if (!close || close > end) break;

    float spd = 0, dir = 0;
    if (!jNum(brace, close, "wind_speed_10m", spd) ||
        !jNum(brace, close, "wind_direction_10m", dir)) break;

    if (n == 0) {
      char t[24] = {};
      if (jStr(brace, close, "time", t, sizeof(t))) {
        strncpy(out.time, t, sizeof(out.time) - 1);
      }
    }
    out.speed10[n] = (uint16_t)lroundf(fmaxf(0.0f, spd) * 10.0f);
    float d = fmodf(fmodf(dir, 360.0f) + 360.0f, 360.0f);
    out.dir[n] = (uint16_t)lroundf(d);
    n++;
    p = close;
  }
  out.count = n;
  out.ok = n == WIND_POINTS;
  return out.ok;
}

/* 双线性取 (u,v)：u 东向、v 北向，单位 m/s。gx/gy ∈ [0, WIND_N-1] */
static inline void windVectorAt(const WindField &f, float gx, float gy,
                                float &u, float &v) {
  if (gx < 0) gx = 0;
  if (gy < 0) gy = 0;
  if (gx > WIND_N - 1) gx = WIND_N - 1;
  if (gy > WIND_N - 1) gy = WIND_N - 1;

  int x0 = (int)gx, y0 = (int)gy;
  int x1 = x0 + 1 < WIND_N ? x0 + 1 : x0;
  int y1 = y0 + 1 < WIND_N ? y0 + 1 : y0;
  float fx = gx - x0, fy = gy - y0;

  auto uv = [&](int x, int y, float &ou, float &ov) {
    int i = y * WIND_N + x;
    float spd = f.speed10[i] / 10.0f;
    float toward = (f.dir[i] + 180.0f) * 0.0174532925f;
    ou = spd * sinf(toward);
    ov = spd * cosf(toward);
  };

  float u00, v00, u10, v10, u01, v01, u11, v11;
  uv(x0, y0, u00, v00);
  uv(x1, y0, u10, v10);
  uv(x0, y1, u01, v01);
  uv(x1, y1, u11, v11);

  u = (u00 * (1 - fx) + u10 * fx) * (1 - fy) + (u01 * (1 - fx) + u11 * fx) * fy;
  v = (v00 * (1 - fx) + v10 * fx) * (1 - fy) + (v01 * (1 - fx) + v11 * fx) * fy;
}

#endif /* RADAR01_WIND_DATA_H */

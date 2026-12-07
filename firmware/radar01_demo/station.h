#ifndef RADAR01_STATION_H
#define RADAR01_STATION_H
/* ============================================================
   station.h —— 站点（机场）选择
   ------------------------------------------------------------
   站点表是 OurAirports（公有领域）里筛出来的：
     · 中国（含港澳台）有 IATA 且定期航班的机场
     · 外加 40 多个国际枢纽
   坐标是机场的真实经纬度；空代码表示"跟着 IP 定位走"。
   ============================================================ */

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "stations.h"

static inline const Station *stationFind(const char *code) {
  if (!code || !code[0]) return nullptr;
  for (int i = 0; i < STATION_COUNT; i++) {
    if (strncmp(STATIONS[i].code, code, 3) == 0) return &STATIONS[i];
  }
  return nullptr;
}

/* 把站点写成坐标 + 显示名（"HFE" / "Hefei"）。返回是否成功 */
static inline bool stationApply(const char *code, float &lat, float &lon,
                                char *label, int cap) {
  const Station *s = stationFind(code);
  if (!s) return false;
  lat = s->lat100 / 100.0f;
  lon = s->lon100 / 100.0f;
  snprintf(label, cap, "%s", s->code);   /* 页面上只显示三字代码，省地方 */
  return true;
}

/* 按当前坐标找最近的 n 个站点（返回数量）；距离用等距圆柱近似 */
static inline int stationNearest(float lat, float lon, int *idx, float *distKm, int n) {
  int count = 0;
  for (int i = 0; i < STATION_COUNT; i++) {
    float dLat = STATIONS[i].lat100 / 100.0f - lat;
    float dLon = (STATIONS[i].lon100 / 100.0f - lon) * cosf(lat * 0.0174533f);
    float d = sqrtf(dLat * dLat + dLon * dLon) * 111.32f;

    int pos;
    if (count < n) {
      pos = count++;
    } else if (d < distKm[n - 1]) {
      pos = n - 1;
    } else {
      continue;
    }
    while (pos > 0 && distKm[pos - 1] > d) {
      distKm[pos] = distKm[pos - 1];
      idx[pos] = idx[pos - 1];
      pos--;
    }
    distKm[pos] = d;
    idx[pos] = i;
  }
  return count;
}

#endif /* RADAR01_STATION_H */

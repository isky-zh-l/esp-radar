#ifndef RADAR01_SCENE_H
#define RADAR01_SCENE_H
/* ============================================================
   scene.h —— 场景层：把"经纬度"换算成"屏幕坐标"
   ------------------------------------------------------------
   纯数学，不含任何绘图调用，可以在 PC 上单独跑单元测试。
   换 UI 风格（雷达圆盘 / 地图 / 列表）时，这一层可以复用，
   只需要改 rangeKm / 画布尺寸。
   ============================================================ */

#include "model.h"
#include <math.h>

#define MAX_BLIPS MAX_FLIGHTS

struct Blip {
  int    x, y;        /* 屏幕像素坐标 */
  int    heading;     /* 航迹角，0=北，顺时针，-1=未知 */
  int    altFt;
  int    gsKt;
  float  distKm;      /* 距中心的距离，用于优先级判断 */
  float  lat, lon;    /* 原始经纬度，画历史/预测轨迹要用 */
  const char *label;  /* 指向 FlightList 里的 cs，不拷贝 */
  const char *key;
  const FlightTelemetry *telemetry;
};

struct Scene {
  Blip   blips[MAX_BLIPS];
  int    count;
  int    cx, cy;       /* 画布中心 */
  int    radiusPx;     /* 量程对应的像素半径 */
  float  rangeKm;      /* 量程，公里 */
  bool   empty;
  int    order[MAX_BLIPS];   /* 按距离升序的索引 */
  int    orderCount;
};

static inline int scopeRadiusPx(int width, int height) {
  // Leave dedicated bands for the status and scale, and room for the compass bezel.
  int horizontal = width / 2 - (width >= 360 ? 24 : 15);
  int vertical = height / 2 - (width >= 360 ? 69 : 58);
  return horizontal < vertical ? horizontal : vertical;
}

/* 经纬度 → 以 (lat0, lon0) 为原点的东北向偏移（公里，近似平面） */
static inline void geoOffsetKm(float lat, float lon, float lat0, float lon0,
                               float *eastKm, float *northKm) {
  const float KM_PER_DEG_LAT = 110.57f;
  const float KM_PER_DEG_LON = 111.32f;
  *northKm = (lat - lat0) * KM_PER_DEG_LAT;
  *eastKm  = remainderf(lon - lon0, 360.0f) * KM_PER_DEG_LON * cosf(lat0 * 0.0174532925f);
}

/* 构建场景：北向上，等距投影 */
static inline void sceneBuild(const FlightList &list, float lat0, float lon0,
                              int canvasW, int canvasH, float rangeKm, Scene &out) {
  out.cx = canvasW / 2;
  out.cy = canvasH / 2;
  out.radiusPx = scopeRadiusPx(canvasW, canvasH);
  out.rangeKm = rangeKm;
  out.count = 0;
  out.empty = (list.count == 0);

  for (int i = 0; i < list.count && out.count < MAX_BLIPS; i++) {
    const Flight &f = list.items[i];
    if (!f.valid) continue;

    float east, north;
    geoOffsetKm(f.lat, f.lon, lat0, lon0, &east, &north);

    float dist = sqrtf(east * east + north * north);
    if (dist > rangeKm * 1.02f) continue;      /* 出圈的不画 */

    float scale = (float)out.radiusPx / rangeKm;   /* 像素 / 公里 */
    int x = out.cx + (int)(east * scale);
    int y = out.cy - (int)(north * scale);

    Blip &b = out.blips[out.count++];
    b.x = x;
    b.y = y;
    b.heading = f.trackDeg;
    b.altFt = f.altFt;
    b.gsKt = f.gsKt;
    b.distKm = dist;
    b.lat = f.lat; b.lon = f.lon;
    b.label = f.cs;
    b.key = flightTrackKey(f, list.telemetry[i]);
    b.telemetry = list.source == FlightSource::AdsbLol || list.source == FlightSource::AdsbFi
                  ? &list.telemetry[i] : nullptr;
  }

  /* 按距离排序：列表页、详情页、选中项都读这一份，避免各自排序导致选中漂移 */
  out.orderCount = out.count;
  bool used[MAX_BLIPS] = {false};
  for (int k = 0; k < out.count; k++) {
    int best = -1;
    for (int i = 0; i < out.count; i++) {
      if (used[i]) continue;
      if (best < 0 || out.blips[i].distKm < out.blips[best].distKm) best = i;
    }
    used[best] = true;
    out.order[k] = best;
  }
}

#endif /* RADAR01_SCENE_H */

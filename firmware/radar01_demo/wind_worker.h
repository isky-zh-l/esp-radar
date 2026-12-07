#ifndef RADAR01_WIND_WORKER_H
#define RADAR01_WIND_WORKER_H
/* ============================================================
   wind_worker.h —— 风场抓取（后台任务 + 断电缓存）
   ------------------------------------------------------------
   一次批量请求 8×8 个坐标，open-meteo 免 key、国内可直连。
   节奏按 NEXT-风粒子.md：开机拉一次，之后每 10 分钟静默刷新；
   失败保留上次值并带时间戳；超过 1 小时按 NO DATA 处理。
   ============================================================ */

#include "config.h"
#include "net.h"
#include "wind_data.h"
#include "cloud_data.h"
#include <time.h>

static WindField windField;
static bool windLoading, windFailed, windCached;
static uint32_t windLastAttempt;

#if !USE_MOCK_DATA
#include <Preferences.h>
#include <freertos/queue.h>
#include <freertos/task.h>

static QueueHandle_t windResults;

struct WindSite {
  int32_t lat, lon; // degrees × 10,000, matching the query precision
};

static WindSite windSite, windRequest;
static bool windSiteSet, windAttempted;

static bool windSameSite(WindSite a, WindSite b) {
  return a.lat == b.lat && a.lon == b.lon;
}

struct WindResult {
  WindField field;
  WindSite site;
  bool ok;
};

/* 8×8 个坐标，行优先；顺序必须和绘制时的 (i,j) 一致 */
static void windBuildQuery(String &path, float lat, float lon) {
  float dLat = WIND_SPAN_KM / 110.574f;
  float dLon = WIND_SPAN_KM / (111.320f * cosf(lat * 0.0174532925f));
  path = "/v1/forecast?latitude=";
  for (int j = 0; j < WIND_N; j++) {
    for (int i = 0; i < WIND_N; i++) {
      char b[12];
      snprintf(b, sizeof(b), "%.4f", lat + dLat * 0.5f - dLat * j / (WIND_N - 1));
      path += b;
      if (j * WIND_N + i < WIND_POINTS - 1) path += ",";
    }
  }
  path += "&longitude=";
  for (int j = 0; j < WIND_N; j++) {
    for (int i = 0; i < WIND_N; i++) {
      char b[12];
      snprintf(b, sizeof(b), "%.4f", lon - dLon * 0.5f + dLon * i / (WIND_N - 1));
      path += b;
      if (j * WIND_N + i < WIND_POINTS - 1) path += ",";
    }
  }
  path += "&current=wind_speed_10m,wind_direction_10m&wind_speed_unit=ms&timezone=UTC";
}

static void windSave(const WindResult &result) {
  Preferences prefs;
  if (!prefs.begin("wind", false)) return;
  prefs.putBytes("site_v1", &result, sizeof(result));
  prefs.end();
}

static void windSetStation(float lat, float lon) {
  WindSite site = {(int32_t)lroundf(lat * 10000.0f), (int32_t)lroundf(lon * 10000.0f)};
  if (windSiteSet && windSameSite(site, windSite)) return;
  windSite = site;
  windSiteSet = true;
  windAttempted = windFailed = windCached = false;
  windField = {};

  Preferences prefs;
  if (!prefs.begin("wind", true)) return;
  WindResult saved = {};
  if (prefs.getBytesLength("site_v1") == sizeof(saved) &&
      prefs.getBytes("site_v1", &saved, sizeof(saved)) == sizeof(saved) &&
      saved.ok && saved.field.ok && saved.field.count == WIND_POINTS &&
      windSameSite(site, saved.site)) {
    windField = saved.field;
    windField.fetchedMs = millis();
    windCached = true;
  }
  prefs.end();
}

static WindResult windFetch(WindSite site) {
  WindResult r = {};
  r.site = site;
  String path, body;
  windBuildQuery(path, site.lat / 10000.0f, site.lon / 10000.0f);
  if (!httpsGet("api.open-meteo.com", path, body, 12000)) {
    Serial.println("[wind] 取数失败");
    return r;
  }
  r.ok = windParse(body.c_str(), body.length(), r.field);
  r.field.fetchedMs = millis();
  Serial.printf("[wind] %d 点 %s\n", r.field.count, r.ok ? "OK" : "解析失败");
  return r;
}

static void windTask(void *) {
  WindResult r = windFetch(windRequest);
  xQueueOverwrite(windResults, &r);
  vTaskDelete(nullptr);
}

static void windSchedule(uint32_t now) {
  if (!windSiteSet || windLoading || !wifiOk() || !netClockReady()) return;
  /* 失败不要等满 10 分钟：1 分钟就重试，免得整页一直 NO DATA */
  uint32_t interval = windFailed ? 60000UL : WIND_POLL_MS;
  if (windAttempted && now - windLastAttempt < interval) return;
  windLastAttempt = now;
  windAttempted = true;
  if (!windResults) windResults = xQueueCreate(1, sizeof(WindResult));
  windRequest = windSite;
  windLoading = windResults && xTaskCreate(windTask, "wind", 8192, nullptr, 1, nullptr) == pdPASS;
  windFailed = !windLoading;
}

static bool windReceive() {
  WindResult r;
  if (!windResults || xQueueReceive(windResults, &r, 0) != pdTRUE) return false;
  windLoading = false;
  if (!windSameSite(r.site, windSite)) return false;
  if (r.ok) {
    windField = r.field;
    windFailed = windCached = false;
    windSave(r);
  } else {
    windFailed = true;
  }
  return true;
}

static int64_t windObservationEpoch(const char *t) {
  if (strlen(t) < 16 || t[4] != '-' || t[7] != '-' || t[10] != 'T' || t[13] != ':') return 0;
  char stamp[15];
  snprintf(stamp, sizeof(stamp), "%.4s%.2s%.2s%.2s%.2s00", t, t + 5, t + 8, t + 11, t + 14);
  return cloudEpoch(stamp);
}
#endif /* !USE_MOCK_DATA */

static WindState windStatus() {
#if !USE_MOCK_DATA
  uint32_t age = windField.ok ? millis() - windField.fetchedMs : 0;
  if (windField.ok) {
    int64_t observed = windObservationEpoch(windField.time);
    if (age > WIND_STALE_MS || (observed && (int64_t)time(nullptr) - observed > WIND_STALE_MS / 1000))
      return WindState::Offline;
    if (windCached || windFailed || !wifiOk() || age > WIND_POLL_MS * 2) return WindState::Cached;
  }
  if (windLoading) return WindState::Loading;
  if (windField.ok) return WindState::Ready;
  if (windFailed) return WindState::Error;
#endif
  return WindState::Offline;
}

#if USE_MOCK_DATA
static void windSetStation(float, float) {}
static inline void windSchedule(uint32_t) {}
static inline bool windReceive() { return false; }
#endif

#endif /* RADAR01_WIND_WORKER_H */

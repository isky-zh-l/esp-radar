#ifndef RADAR01_METAR_WORKER_H
#define RADAR01_METAR_WORKER_H

#include "metar.h"
#include "airport_layout.h"
#include "net.h"

#if !USE_MOCK_DATA
#include <freertos/queue.h>
#include <freertos/task.h>

static QueueHandle_t metarResults;
static char metarRequest[5];
static uint32_t metarLastStart;
static bool metarAttempted, metarLoading;
static struct MetarCacheEntry {
  Metar report;
  uint32_t attemptedAt;
  bool lastSucceeded;
} metarCache[4];
static unsigned metarNext;

static MetarCacheEntry *metarEntry(const char *icao) {
  if (icao && icao[0]) {
    for (auto &entry : metarCache)
      if (strcmp(entry.report.icao, icao) == 0) return &entry;
  }
  return nullptr;
}

static const Metar *metarFor(const char *icao) {
  const auto *entry = metarEntry(icao);
  return entry && entry->report.utc ? &entry->report : nullptr;
}

static bool metarPendingFor(const char *icao) {
  return metarLoading && icao && strcmp(icao, metarRequest) == 0;
}

static void metarTask(void *) {
  Metar report = {};
  snprintf(report.icao, sizeof(report.icao), "%s", metarRequest);
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(5);
  HTTPClient http;
  char path[72];
  snprintf(path, sizeof(path), "/api/data/metar?ids=%s&format=json", metarRequest);
  if (http.begin(client, "aviationweather.gov", 443, path)) {
    http.setUserAgent("radar-01 airport display");
    http.setConnectTimeout(5000);
    http.setTimeout(6000);
    if (http.GET() == HTTP_CODE_OK && http.getSize() <= 8192) {
      String body = http.getString();
      if (body.length() <= 8192) metarParse(body.c_str(), body.length(), metarRequest, report);
    }
    http.end();
  }
  xQueueOverwrite(metarResults, &report);
  vTaskDelete(nullptr);
}

static void metarTick(uint32_t now, const char *icao) {
  Metar result;
  if (metarResults && xQueueReceive(metarResults, &result, 0) == pdTRUE) {
    Serial.printf("[metar] %s %s observed=%lu\n", result.icao,
                  result.utc ? "OK" : "FAILED", (unsigned long)result.utc);
    metarLoading = false;
    auto *entry = metarEntry(result.icao);
    if (!entry) {
      entry = &metarCache[metarNext++ % 4];
      entry->report = result;
    } else if (result.utc >= entry->report.utc) {
      entry->report = result;
    }
    entry->attemptedAt = now;
    entry->lastSucceeded = result.utc != 0;
  }
  if (!airportIcaoValid(icao) || !wifiOk() || time(nullptr) < 1704067200 || metarLoading ||
      (metarAttempted && now - metarLastStart < 2000)) return;
  const auto *entry = metarEntry(icao);
  if (entry && now - entry->attemptedAt < (entry->lastSucceeded ? 600000UL : 120000UL)) return;
  metarAttempted = true;
  metarLastStart = now;
  if (!metarResults) metarResults = xQueueCreate(1, sizeof(Metar));
  snprintf(metarRequest, sizeof(metarRequest), "%s", icao);
  metarLoading = metarResults && xTaskCreate(metarTask, "metar", 8192, nullptr, 1, nullptr) == pdPASS;
}
#else
static const Metar *metarFor(const char *) { return nullptr; }
static bool metarPendingFor(const char *) { return false; }
static void metarTick(uint32_t, const char *) {}
#endif

#endif

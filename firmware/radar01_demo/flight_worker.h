#ifndef RADAR01_FLIGHT_WORKER_H
#define RADAR01_FLIGHT_WORKER_H

#include "net.h"
#include "scene.h"

#if !defined(HOST_PREVIEW) && !USE_MOCK_DATA
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

struct FlightRequest {
  bool lookup;
  float lat, lon;
  FlightLookupKey key;
};

static QueueHandle_t flightRequests, flightSnapshots, flightLookups;
static bool flightPollPending, flightLookupPending;
static float flightPollLat, flightPollLon;
static struct {
  FlightLookup value;
  uint32_t time;
  bool used;
} flightCache[4];
static unsigned flightCacheNext;

static void flightWorker(void *) {
  static FlightList snapshot;
  FlightRequest request;
  for (;;) {
    if (xQueueReceive(flightRequests, &request, portMAX_DELAY) != pdTRUE) continue;
    if (request.lookup) {
      FlightLookup result;
      netLookup(request.key, result);
      xQueueOverwrite(flightLookups, &result);
    } else {
      snapshot.ok = netFetch(request.lat, request.lon, snapshot);
      xQueueOverwrite(flightSnapshots, &snapshot);
    }
  }
}

static inline void flightWorkerBegin() {
  flightRequests = xQueueCreate(2, sizeof(FlightRequest));
  flightSnapshots = xQueueCreate(1, sizeof(FlightList));
  flightLookups = xQueueCreate(1, sizeof(FlightLookup));
  if (flightRequests && flightSnapshots && flightLookups &&
      xTaskCreate(flightWorker, "flight-net", 12288, nullptr, 1, nullptr) == pdPASS) return;
  if (flightRequests) vQueueDelete(flightRequests);
  if (flightSnapshots) vQueueDelete(flightSnapshots);
  if (flightLookups) vQueueDelete(flightLookups);
  flightRequests = flightSnapshots = flightLookups = nullptr;
}

static inline void flightSchedulePoll(float lat, float lon) {
  FlightRequest request = {false, lat, lon, {}};
  if (flightRequests && netClockReady() && !flightPollPending &&
      xQueueSend(flightRequests, &request, 0) == pdTRUE) {
    flightPollPending = true;
    flightPollLat = lat;
    flightPollLon = lon;
  }
}

static inline bool flightReceivePoll(FlightList &out, float lat, float lon) {
  if (!flightSnapshots || xQueueReceive(flightSnapshots, &out, 0) != pdTRUE) return false;
  flightPollPending = false;
  return flightPollLat == lat && flightPollLon == lon;
}

static inline void flightReceiveLookup(uint32_t now) {
  FlightLookup result;
  if (!flightLookups || xQueueReceive(flightLookups, &result, 0) != pdTRUE) return;
  auto &entry = flightCache[flightCacheNext++ % 4];
  entry.value = result;
  entry.time = now;
  entry.used = true;
  flightLookupPending = false;
}

static inline const FlightLookup *flightLookupFor(const Blip &b, uint32_t now, bool &pending) {
  if (!flightRequests) return nullptr;
  FlightRequest request = {true, 0, 0, {}};
  if (b.label && lookupToken(b.label, false)) strcpy(request.key.callsign, b.label);
  if (b.telemetry && lookupToken(b.telemetry->hex, true)) {
    strcpy(request.key.hex, b.telemetry->hex);
    for (char &c : request.key.hex) if (c >= 'a' && c <= 'f') c -= 'a' - 'A';
  }
  if (!request.key.callsign[0] && !request.key.hex[0]) return nullptr;
  for (const auto &entry : flightCache) {
    if (!entry.used || strcmp(entry.value.key.callsign, request.key.callsign) != 0 ||
        strcmp(entry.value.key.hex, request.key.hex) != 0) continue;
    uint32_t ttl = entry.value.hasRoute || entry.value.hasAircraft ? 600000 : 60000;
    if (now - entry.time < ttl) return &entry.value;
  }
  if (!wifiOk() || !netClockReady()) return nullptr;
  if (!flightLookupPending)
    flightLookupPending = xQueueSend(flightRequests, &request, 0) == pdTRUE;
  pending = flightLookupPending;
  return nullptr;
}
#endif

#endif /* RADAR01_FLIGHT_WORKER_H */

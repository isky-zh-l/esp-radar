#ifndef RADAR01_AIRSPACE_H
#define RADAR01_AIRSPACE_H

#include "scene.h"
#include <string.h>

struct OwnPosition {
  float lat, lon;
  bool known, viaIp;
};

static inline float groundDistance(float lat, float lon, float refLat, float refLon) {
  float east, north;
  geoOffsetKm(lat, lon, refLat, refLon, &east, &north);
  return hypotf(east, north);
}

struct Approach {
  const Blip *flight;
  float seconds, distance, east, north;
};

static inline Approach findApproach(const Scene &scene, OwnPosition own, float snapshotAge) {
  Approach best = {};
  if (!own.known || snapshotAge < 0 || snapshotAge > 30) return best;
  for (int i = 0; i < scene.count; ++i) {
    const Blip &b = scene.blips[i];
    const FlightTelemetry *t = b.telemetry;
    if (!t || t->onGround || !t->hasGroundSpeed || b.gsKt < 50 ||
        b.heading < 0 || b.heading > 360 || !(t->fields & (1UL << TM_SEEN_POS))) continue;
    float age = t->values[TM_SEEN_POS] + snapshotAge;
    if (age < 0 || age > 30) continue;
    float east, north;
    geoOffsetKm(b.lat, b.lon, own.lat, own.lon, &east, &north);
    float heading = b.heading * 0.0174532925f;
    float speed = b.gsKt * (1.852f / 3600);
    float vx = speed * sinf(heading), vy = speed * cosf(heading);
    float seconds = -(east * vx + north * vy) / (speed * speed) - age;
    if (seconds <= 0 || seconds > 300) continue;
    east += (seconds + age) * vx;
    north += (seconds + age) * vy;
    float distance = hypotf(east, north);
    if (distance > 5 || (best.flight && distance >= best.distance)) continue;
    best = {&b, seconds, distance, east, north};
  }
  return best;
}

struct EncounterFix {
  char key[9], callsign[9];
  float lat, lon, nearest;
  int altFt, speed, course;
  uint32_t seenMs, seenUtc, receivedMs;
  bool baro, ground, hasSpeed;
};

struct RecentFlight {
  EncounterFix fix;
  TrkPoint history[TRK_POINTS];
  int count;
  FlightTelemetry telemetry;
};

#endif

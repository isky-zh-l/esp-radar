#ifndef RADAR01_ENCOUNTERS_H
#define RADAR01_ENCOUNTERS_H

#include "airspace.h"
#include "track.h"
#include <stdio.h>

static constexpr int RECENT_MAX = 12;
static constexpr uint32_t RECENT_TTL = 6UL * 3600000;
static EncounterFix encounterLive[MAX_FLIGHTS];
static RecentFlight recentFlights[RECENT_MAX];
static const RecentFlight *recentRows[RECENT_MAX];
static int encounterCount, recentCount;

static void encounterReset(bool clearRecent = true) {
  encounterCount = 0;
  if (clearRecent) recentCount = 0;
  trackReset();
}

static void encounterArchive(const EncounterFix &fix) {
  int index = 0;
  while (index < recentCount && strcmp(recentFlights[index].fix.key, fix.key) != 0) ++index;
  if (index == recentCount) {
    if (recentCount < RECENT_MAX) ++recentCount;
    else --index;
  }
  for (int i = index; i > 0; --i) recentFlights[i] = recentFlights[i - 1];
  RecentFlight &r = recentFlights[0];
  r = {};
  r.fix = fix;
  r.telemetry.hasBaroAlt = fix.baro;
  r.telemetry.onGround = fix.ground;
  r.telemetry.hasGroundSpeed = fix.hasSpeed;
  r.count = trackGet(fix.key, r.history, TRK_POINTS);
}

// Called only after a successful ADS-B snapshot. A failed request never creates a departure.
static void encounterUpdate(const Scene &scene, OwnPosition own, uint32_t now, uint32_t utc) {
  EncounterFix next[MAX_FLIGHTS] = {};
  int count = 0;
  for (int i = 0; i < scene.count; ++i) {
    const Blip &b = scene.blips[i];
    if (!b.key || !b.key[0] || strcmp(b.key, "????") == 0) continue;
    const FlightTelemetry *t = b.telemetry;
    float age = t && (t->fields & (1UL << TM_SEEN_POS)) ? t->values[TM_SEEN_POS] : 0;
    if (!(age >= 0 && age <= 45)) continue;
    EncounterFix &f = next[count++];
    snprintf(f.key, sizeof(f.key), "%s", b.key);
    snprintf(f.callsign, sizeof(f.callsign), "%s", b.label ? b.label : b.key);
    f.lat = b.lat; f.lon = b.lon; f.altFt = b.altFt; f.speed = b.gsKt; f.course = b.heading;
    f.seenMs = now - (uint32_t)(age * 1000);
    f.seenUtc = utc ? utc - (uint32_t)age : 0;
    f.receivedMs = now;
    f.nearest = own.known ? groundDistance(b.lat, b.lon, own.lat, own.lon) : b.distKm;
    f.baro = !t || t->hasBaroAlt;
    f.ground = t && t->onGround;
    f.hasSpeed = !t || t->hasGroundSpeed;
    for (int j = 0; j < encounterCount; ++j) {
      if (strcmp(f.key, encounterLive[j].key) == 0)
        f.nearest = fminf(f.nearest, encounterLive[j].nearest);
    }
  }
  for (int i = 0; i < encounterCount; ++i) {
    const EncounterFix &f = encounterLive[i];
    bool seen = false;
    for (int j = 0; j < count; ++j) if (strcmp(next[j].key, f.key) == 0) seen = true;
    if (seen) continue;
    // A single missing packet batch is common. Wait for another successful snapshot.
    if (now - f.receivedMs >= 28000) encounterArchive(f);
    else if (count < MAX_FLIGHTS) next[count++] = f;
  }
  encounterCount = count;
  memcpy(encounterLive, next, count * sizeof(next[0]));
}

static void recentScene(Scene &out, float lat, float lon, uint32_t now) {
  out.count = out.orderCount = 0;
  for (int i = 0; i < recentCount; ++i) {
    RecentFlight &r = recentFlights[i];
    if (now - r.fix.seenMs > RECENT_TTL) continue;
    Blip &b = out.blips[out.count];
    b = {};
    b.label = r.fix.callsign; b.key = r.fix.key; b.telemetry = &r.telemetry;
    b.lat = r.fix.lat; b.lon = r.fix.lon; b.altFt = r.fix.altFt;
    b.gsKt = r.fix.speed; b.heading = r.fix.course;
    b.distKm = groundDistance(b.lat, b.lon, lat, lon);
    recentRows[out.count] = &r;
    out.order[out.orderCount++] = out.count++;
  }
}

static const RecentFlight *recentFind(const char *key) {
  if (key) for (int i = 0; i < recentCount; ++i)
    if (strcmp(recentFlights[i].fix.key, key) == 0) return &recentFlights[i];
  return nullptr;
}

#endif

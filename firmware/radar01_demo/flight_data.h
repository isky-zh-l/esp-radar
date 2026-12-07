#ifndef RADAR01_FLIGHT_DATA_H
#define RADAR01_FLIGHT_DATA_H

#include <math.h>
#include "model.h"
#include "jsonlite.h"

static inline bool lookupToken(const char *text, bool hex) {
  size_t n = strlen(text);
  if (!n || (hex && n != 6)) return false;
  for (; *text; ++text) {
    char c = *text;
    if (c >= '0' && c <= '9') continue;
    if (hex ? ((c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))
            : ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) continue;
    return false;
  }
  return true;
}

static inline int parseAircraft(const char *buf, int len, FlightList &out) {
  const char *end = buf + len;
  const char *p = jKey(buf, end, "ac");
  if (!p) p = jKey(buf, end, "aircraft");
  if (!p || *p != '[') return -1;
  const char *arrayEnd = jMatchBrace(p, end);
  if (arrayEnd == end) return -1;

  static const char *const keys[TM_COUNT] = {
    "alt_geom", "baro_rate", "geom_rate", "ias", "tas", "mach", "true_heading",
    "mag_heading", "track_rate", "roll", "wd", "ws", "oat", "nav_altitude_mcp",
    "nav_altitude_fms", "nav_heading", "nav_qnh", "seen_pos", "seen", "rssi",
    "messages", "nic", "nac_p", "nac_v", "sil", "rc", "version", "sda", "gva",
    "nic_baro", "alert", "spi"
  };
  out.count = 0;
  for (p = jSkipWs(p + 1); p < arrayEnd && out.count < MAX_FLIGHTS;) {
    if (*p != '{') break;
    const char *e = jMatchBrace(p, arrayEnd);
    if (e == arrayEnd) break;
    float lat, lon;
    if (jNum(p, e, "lat", lat) && jNum(p, e, "lon", lon) &&
        fabsf(lat) <= 90 && fabsf(lon) <= 180) {
      Flight &f = out.items[out.count];
      FlightTelemetry &t = out.telemetry[out.count++];
      f = {};
      t = {};
      f.lat = lat;
      f.lon = lon;
      f.valid = true;
      if (!jStr(p, e, "flight", f.cs, sizeof(f.cs)) || !f.cs[0]) strcpy(f.cs, "????");
      float value;
      t.hasBaroAlt = jNum(p, e, "alt_baro", value) && fabsf(value) <= 100000;
      if (t.hasBaroAlt) f.altFt = (int32_t)value;
      else {
        char alt[8];
        t.onGround = jStr(p, e, "alt_baro", alt, sizeof(alt)) && strcmp(alt, "ground") == 0;
      }
      t.hasGroundSpeed = jNum(p, e, "gs", value) && value >= 0 && value <= 3000;
      if (t.hasGroundSpeed) f.gsKt = (int16_t)value;
      f.trackDeg = jNum(p, e, "track", value) && value >= 0 && value <= 360
                   ? (int16_t)value : -1;
      jStr(p, e, "hex", t.hex, sizeof(t.hex));
      jStr(p, e, "r", t.registration, sizeof(t.registration));
      jStr(p, e, "t", t.typeCode, sizeof(t.typeCode));
      jStr(p, e, "desc", t.description, sizeof(t.description));
      jStr(p, e, "squawk", t.squawk, sizeof(t.squawk));
      jStr(p, e, "category", t.emitter, sizeof(t.emitter));
      jStr(p, e, "type", t.messageType, sizeof(t.messageType));
      jStr(p, e, "emergency", t.emergency, sizeof(t.emergency));
      jStr(p, e, "sil_type", t.silType, sizeof(t.silType));
      for (int i = 0; i < TM_COUNT; ++i) {
        if (jNum(p, e, keys[i], value) && isfinite(value)) {
          t.values[i] = value;
          t.fields |= 1UL << i;
        }
      }
    }
    p = jSkipWs(e + 1);
    if (*p != ',') break;
    p = jSkipWs(p + 1);
  }
  return out.count;
}

static inline const char *lookupObject(const char *b, const char *e, const char *key,
                                       const char *&end) {
  const char *p = jKey(b, e, key);
  if (!p || *p != '{') return nullptr;
  end = jMatchBrace(p, e);
  return end == e ? nullptr : p;
}

static inline bool parseAirport(const char *b, const char *e, const char *key, AirportInfo &a) {
  const char *end;
  const char *p = lookupObject(b, e, key, end);
  if (!p) return false;
  jStr(p, end, "iata_code", a.code, sizeof(a.code));
  jStr(p, end, "icao_code", a.icao, sizeof(a.icao));
  if (!a.code[0]) snprintf(a.code, sizeof(a.code), "%s", a.icao);
  jStr(p, end, "name", a.name, sizeof(a.name));
  jStr(p, end, "municipality", a.city, sizeof(a.city));
  jStr(p, end, "country_name", a.country, sizeof(a.country));
  return a.code[0] || a.name[0];
}

static inline bool parseFlightRoute(const char *b, const char *e, FlightLookup &l) {
  const char *end, *routeEnd;
  const char *response = lookupObject(b, e, "response", end);
  if (!response) return false;
  const char *route = lookupObject(response, end, "flightroute", routeEnd);
  if (!route) return false;
  if (!parseAirport(route, routeEnd, "origin", l.origin) ||
      !parseAirport(route, routeEnd, "destination", l.destination)) return false;
  parseAirport(route, routeEnd, "midpoint", l.midpoint);
  jStr(route, routeEnd, "callsign_iata", l.flightNumber, sizeof(l.flightNumber));
  const char *airline = lookupObject(route, routeEnd, "airline", end);
  if (airline) jStr(airline, end, "name", l.airline, sizeof(l.airline));
  return true;
}

static inline bool parseAircraftRegistry(const char *b, const char *e, FlightLookup &l) {
  char hex[8] = {};
  if (!jStr(b, e, "ModeS", hex, sizeof(hex))) return false;
  for (size_t i = 0; hex[i]; ++i) {
    if (hex[i] >= 'a' && hex[i] <= 'f') hex[i] -= 'a' - 'A';
  }
  if (strcmp(hex, l.key.hex) != 0) return false;
  jStr(b, e, "Registration", l.registration, sizeof(l.registration));
  jStr(b, e, "ICAOTypeCode", l.typeCode, sizeof(l.typeCode));
  jStr(b, e, "Type", l.model, sizeof(l.model));
  jStr(b, e, "Manufacturer", l.manufacturer, sizeof(l.manufacturer));
  jStr(b, e, "RegisteredOwners", l.owner, sizeof(l.owner));
  jStr(b, e, "OperatorFlagCode", l.operatorCode, sizeof(l.operatorCode));
  return l.registration[0] || l.typeCode[0] || l.model[0] || l.owner[0];
}

#endif /* RADAR01_FLIGHT_DATA_H */

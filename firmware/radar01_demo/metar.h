#ifndef RADAR01_METAR_H
#define RADAR01_METAR_H

#include "jsonlite.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>

struct Metar {
  char icao[5], windDir[5], visibility[12], raw[240];
  int windKt, gustKt, ceilingFt;
  uint32_t utc;
};

static inline bool metarParse(const char *body, size_t size, const char *icao, Metar &out) {
  const char *end = body + size;
  const char *p = jSkipWs(body);
  if (p >= end || *p++ != '[') return false;
  Metar latest = {};
  for (p = jSkipWs(p); p < end && *p == '{';) {
    const char *close = jMatchBrace(p, end);
    if (close == end) return false;
    Metar report = {};
    if (jStr(p, close, "icaoId", report.icao, sizeof(report.icao)) &&
        strcmp(report.icao, icao) == 0 &&
        jStr(p, close, "rawOb", report.raw, sizeof(report.raw)) && report.raw[0]) {
      // JSON obsTime is Unix seconds. strtoul keeps full precision at this magnitude.
      const char *obs = jKey(p, close, "obsTime");
      if (obs && *obs >= '0' && *obs <= '9') {
        unsigned long t = strtoul(obs, nullptr, 10);
        if (t >= 1704067200UL && t <= UINT32_MAX) report.utc = (uint32_t)t;
      }
      float v;
      report.windKt = jNum(p, close, "wspd", v) && v >= 0 && v < 300 ? (int)v : -1;
      report.gustKt = jNum(p, close, "wgst", v) && v >= 0 && v < 300 ? (int)v : -1;
      if (jNum(p, close, "wdir", v) && v >= 0 && v <= 360)
        snprintf(report.windDir, sizeof(report.windDir), "%03d", (int)v);
      else jStr(p, close, "wdir", report.windDir, sizeof(report.windDir));
      if (jNum(p, close, "visib", v) && v >= 0 && v < 100)
        snprintf(report.visibility, sizeof(report.visibility), "%.1f km", v * 1.609344);
      else {
        char miles[8];
        if (jStr(p, close, "visib", miles, sizeof(miles)) && miles[0])
          snprintf(report.visibility, sizeof(report.visibility), "%s SM", miles);
      }
      const char *cavok = strstr(report.raw, " CAVOK");
      if (cavok && (cavok[6] == ' ' || cavok[6] == '=' || !cavok[6]))
        snprintf(report.visibility, sizeof(report.visibility), ">=10 km");
      report.ceilingFt = -1;
      const char *c = jKey(p, close, "clouds");
      if (c && *c == '[') {
        const char *layers = jMatchBrace(c, close);
        for (c = jSkipWs(c + 1); c < layers && *c == '{';) {
          const char *last = jMatchBrace(c, layers);
          if (last == layers) break;
          char cover[5];
          if (jStr(c, last, "cover", cover, sizeof(cover)) &&
              (!strcmp(cover, "BKN") || !strcmp(cover, "OVC") || !strcmp(cover, "VV")) &&
              jNum(c, last, "base", v) && v >= 0 && v < 60000 &&
              (report.ceilingFt < 0 || v < report.ceilingFt)) report.ceilingFt = (int)v;
          c = jSkipWs(last + 1);
          if (*c != ',') break;
          c = jSkipWs(c + 1);
        }
      }
      if (report.utc && report.utc >= latest.utc) latest = report;
    }
    p = jSkipWs(close + 1);
    if (*p != ',') break;
    p = jSkipWs(p + 1);
  }
  if (!latest.utc) return false;
  out = latest;
  return true;
}

#endif

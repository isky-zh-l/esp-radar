#ifndef RADAR01_AIRPORT_LAYOUT_H
#define RADAR01_AIRPORT_LAYOUT_H

#include <string.h>
#include "runway_catalog.h"

static inline bool airportIcaoValid(const char *code) {
  return code && strlen(code) == 4 && strspn(code, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") == 4;
}

static inline const AirportLayout *airportLayoutFind(const char *code) {
  if (!code || !code[0]) return nullptr;
  size_t first = 0, end = sizeof(AIRPORT_LAYOUT_KEYS) / sizeof(AIRPORT_LAYOUT_KEYS[0]);
  while (first < end) {
    size_t mid = first + (end - first) / 2;
    const auto &key = AIRPORT_LAYOUT_KEYS[mid];
    int order = strcmp(code, key.code);
    if (!order) return &AIRPORT_LAYOUTS[key.index];
    if (order < 0) end = mid;
    else first = mid + 1;
  }
  return nullptr;
}

#endif

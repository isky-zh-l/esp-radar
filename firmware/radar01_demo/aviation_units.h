#ifndef RADAR_AVIATION_UNITS_H
#define RADAR_AVIATION_UNITS_H

#include <math.h>
#include <stdio.h>

/* Exact international nautical mile; internal geographic calculations stay in km. */
static constexpr float KM_PER_NM = 1.852f;
static inline float kmToNm(float km) { return km / KM_PER_NM; }
static inline float nmToKm(float nm) { return nm * KM_PER_NM; }
static inline float msToKt(float ms) { return ms * (3600.0f / 1852.0f); }
static inline void formatRangeNm(char *buf, size_t size, float km) {
  float nm = kmToNm(km);
  if (fabsf(nm - roundf(nm)) < 0.01f) snprintf(buf, size, "%.0f NM", nm);
  else snprintf(buf, size, "%.1f NM", nm);
}

#endif

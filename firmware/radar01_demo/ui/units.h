#ifndef RADAR_UI_UNITS_H
#define RADAR_UI_UNITS_H
#include "../settings.h"

static inline float uiDistanceValue(float km) { return g_settings.metricDistance ? km : kmToNm(km); }
static inline const char *uiDistanceUnit() { return g_settings.metricDistance ? "km" : "NM"; }
static inline float uiSpeedValue(float kt) { return g_settings.metricSpeed ? kt * KM_PER_NM : kt; }
static inline const char *uiSpeedUnit() { return g_settings.metricSpeed ? "km/h" : "kt"; }
static inline float uiAltitudeValue(float ft) { return g_settings.metricAltitude ? ft * 0.3048f : ft; }
static inline const char *uiAltitudeUnit() { return g_settings.metricAltitude ? "m" : "ft"; }
static inline float uiVerticalValue(float ftMin) { return g_settings.metricAltitude ? ftMin * 0.00508f : ftMin; }
static inline const char *uiVerticalUnit() { return g_settings.metricAltitude ? "m/s" : "ft/min"; }
static inline float uiWindValue(float ms) { return g_settings.metricWind ? ms : msToKt(ms); }
static inline const char *uiWindUnit() { return g_settings.metricWind ? "m/s" : "kt"; }
static inline void uiRange(char *buf, size_t size, float km) {
  float value = uiDistanceValue(km);
  snprintf(buf, size, fabsf(value - roundf(value)) < 0.01f ? "%.0f %s" : "%.1f %s", value, uiDistanceUnit());
}
#endif

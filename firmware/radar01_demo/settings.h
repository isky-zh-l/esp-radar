#ifndef RADAR01_SETTINGS_H
#define RADAR01_SETTINGS_H
#include "aviation_units.h"
/* ============================================================
   settings.h —— 运行期设置（掉电保存）
   ------------------------------------------------------------
   亮度、数据源、量程、风粒子开关、夜间自动亮度。
   WiFi 凭据在 wifi_manager.h 里单独存（多组），互不干扰。
   ============================================================ */

#if defined(ARDUINO)
#include <Preferences.h>
#endif

struct Settings {
  uint8_t  brightness;   /* 0..255 */
  uint8_t  source;       /* 0 = adsb.lol，1 = adsb.fi */
  float    rangeKm;      /* internal km; selectable ranges are 10/25/50/100 NM */
  bool     particles;    /* 风场粒子开关 */
  bool     nightAuto;    /* 22:00-07:00 自动降亮度 */
  char     station[5];   /* IATA 站点；空 = 自动（IP） */
  bool     ownManual;
  float    ownLat, ownLon;
  bool     chinese;
  bool     metricDistance, metricSpeed, metricAltitude, metricWind;
};

static Settings g_settings = {230, 0, 25 * KM_PER_NM, true, true, ""};
struct PositionSetting { float lat, lon; uint8_t manual; };

#if defined(ARDUINO)
static void settingsLoad() {
  Preferences p;
  if (!p.begin("cfg", true)) return;
  g_settings.brightness = p.getUChar("bright", g_settings.brightness);
  g_settings.source = p.getUChar("source", g_settings.source);
  /* Keep the exact physical range from older firmware until the user changes it. */
  float range = p.getFloat("range_km", p.isKey("range") ? (float)p.getUShort("range", 25) : g_settings.rangeKm);
  if (isfinite(range) && range >= 1 && range <= 1000) g_settings.rangeKm = range;
  g_settings.particles = p.getBool("particles", g_settings.particles);
  g_settings.nightAuto = p.getBool("nightAuto", g_settings.nightAuto);
  g_settings.chinese = p.getBool("zh", false);
  g_settings.metricDistance = p.getBool("u_dist", false);
  g_settings.metricSpeed = p.getBool("u_speed", false);
  g_settings.metricAltitude = p.getBool("u_alt", false);
  g_settings.metricWind = p.getBool("u_wind", false);
  String st = p.getString("station", "");
  snprintf(g_settings.station, sizeof(g_settings.station), "%s", st.c_str());
  PositionSetting position = {};
  if (p.getBytesLength("position") == sizeof(position) &&
      p.getBytes("position", &position, sizeof(position)) == sizeof(position) &&
      position.lat >= -90 && position.lat <= 90 && position.lon >= -180 && position.lon <= 180) {
    g_settings.ownManual = position.manual == 1;
    g_settings.ownLat = position.lat;
    g_settings.ownLon = position.lon;
  }
  p.end();
}

static void settingsSave() {
  Preferences p;
  if (!p.begin("cfg", false)) return;
  p.putUChar("bright", g_settings.brightness);
  p.putUChar("source", g_settings.source);
  p.putFloat("range_km", g_settings.rangeKm);
  p.putBool("particles", g_settings.particles);
  p.putBool("nightAuto", g_settings.nightAuto);
  p.putBool("zh", g_settings.chinese);
  p.putBool("u_dist", g_settings.metricDistance);
  p.putBool("u_speed", g_settings.metricSpeed);
  p.putBool("u_alt", g_settings.metricAltitude);
  p.putBool("u_wind", g_settings.metricWind);
  p.putString("station", g_settings.station);
  PositionSetting position = {};
  position.lat = g_settings.ownLat;
  position.lon = g_settings.ownLon;
  position.manual = g_settings.ownManual;
  p.putBytes("position", &position, sizeof(position));
  p.end();
}
#else
static void settingsLoad() {}
static void settingsSave() {}
#endif

#endif /* RADAR01_SETTINGS_H */

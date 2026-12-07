#ifndef RADAR01_DETAIL_INFO_H
#define RADAR01_DETAIL_INFO_H

#include <stdarg.h>
#include "airport_brief.h"

enum DetailSection { DT_ROUTE, DT_AIRFRAME, DT_KINEMATICS, DT_AVIONICS, DT_SIGNAL, DT_SECTIONS };
static lv_obj_t *dt_info[DT_SECTIONS];
static lv_obj_t *dt_infoTitles[DT_SECTIONS];
static lv_obj_t *dt_routeCodes;
static lv_obj_t *dt_arrivalCard;
static AirportBrief dt_arrival;

static lv_obj_t *detailCard(lv_obj_t *stack) {
  lv_obj_t *card = lv_obj_create(stack);
  lv_obj_remove_style_all(card);
  lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(card, 12, 0);
  lv_obj_set_style_pad_row(card, 6, 0);
  lv_obj_set_style_radius(card, 8, 0);
  lv_obj_set_style_bg_color(card, COL_PANEL, 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(card, 1, 0);
  lv_obj_set_style_border_color(card, DT_GRID, 0);
  lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  return card;
}

static void detailInfoCreate(int w, int h, int pad) {
  lv_obj_t *stack = lv_obj_create(dt_scroll);
  lv_obj_remove_style_all(stack);
  lv_obj_set_size(stack, w - 2 * pad, LV_SIZE_CONTENT);
  lv_obj_set_pos(stack, pad, h + 4);
  lv_obj_set_flex_flow(stack, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(stack, 9, 0);
  lv_obj_set_style_pad_bottom(stack, 32, 0);
  lv_obj_clear_flag(stack, LV_OBJ_FLAG_SCROLLABLE);

  for (int i = 0; i < DT_SECTIONS; ++i) {
    lv_obj_t *card = detailCard(stack);
    dt_infoTitles[i] = detailLabel(card, "", fontS(), DT_FLOWN, LV_ALIGN_TOP_LEFT, 0, 0);
    if (i == DT_ROUTE) {
      dt_routeCodes = detailLabel(card, "", fontM(), DT_PRED, LV_ALIGN_TOP_LEFT, 0, 0);
      lv_obj_add_flag(dt_routeCodes, LV_OBJ_FLAG_HIDDEN);
    }
    dt_info[i] = detailLabel(card, "", fontS(), COL_TEXT, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_width(dt_info[i], LV_PCT(100));
    lv_label_set_long_mode(dt_info[i], LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(dt_info[i], 5, 0);
    if (i == DT_ROUTE) {
      dt_arrivalCard = detailCard(stack);
      abCreate(dt_arrival, dt_arrivalCard, w);
      lv_obj_add_flag(dt_arrivalCard, LV_OBJ_FLAG_HIDDEN);
    }
  }
}

struct DetailLines {
  char text[1024] = {};
  size_t used = 0;

  void add(const char *format, ...) {
    if (used + 2 >= sizeof(text)) return;
    if (used) text[used++] = '\n';
    va_list args;
    va_start(args, format);
    int n = vsnprintf(text + used, sizeof(text) - used, format, args);
    va_end(args);
    if (n > 0) used += (size_t)n < sizeof(text) - used ? (size_t)n : sizeof(text) - used - 1;
  }

  void field(const char *name, const char *value) {
    if (value && value[0]) add("%s  %s", name, value);
  }
};

static void detailAirport(DetailLines &lines, const char *role, const AirportInfo &airport) {
  if (!airport.code[0] && !airport.name[0]) return;
  lines.add("%s  %s", role, airport.code);
  lines.field("", airport.name);
  if (airport.city[0] && airport.country[0]) lines.add("%s, %s", airport.city, airport.country);
  else if (airport.city[0] || airport.country[0]) lines.add("%s%s", airport.city, airport.country);
}

static void detailTelemetry(DetailLines &lines, const FlightTelemetry *t, int from, int end) {
  if (!t) return;
  static const char *const formats[TM_COUNT] = {
    "Geometric altitude  %.0f ft", "Baro vertical rate  %+.0f ft/min",
    "Geom vertical rate  %+.0f ft/min", "IAS  %.0f kt", "TAS  %.0f kt",
    "Mach  %.3f", "True heading  %.0f deg T", "Magnetic heading  %.0f deg M",
    "Track rate  %+.2f deg/s", "Bank angle  %+.1f deg", "Wind from  %.0f deg",
    "Wind speed  %.0f kt", "Outside air  %+.0f deg C", "MCP/FCU target  %.0f ft",
    "FMS target  %.0f ft", "Selected heading  %.0f deg", "Altimeter setting  %.1f hPa",
    "Position age at feed  %.1f s", "Last message at feed  %.1f s", "RSSI  %.1f dBFS",
    "Messages  %.0f", "NIC  %.0f", "NACp  %.0f", "NACv  %.0f", "SIL  %.0f",
    "Containment radius  %.0f m", "ADS-B version  %.0f", "SDA  %.0f",
    "GVA  %.0f", "NIC baro  %.0f", "Alert flag  %.0f", "SPI flag  %.0f"
  };
  for (int i = from; i < end; ++i) {
    if (!(t->fields & (1UL << i))) continue;
    float value = t->values[i];
    if (i == TM_GEOM_ALT || i == TM_NAV_ALT || i == TM_FMS_ALT) {
      lines.add("%s  %.0f %s", i == TM_GEOM_ALT ? "Geometric altitude" : i == TM_NAV_ALT ? "MCP/FCU target" : "FMS target",
                uiAltitudeValue(value), uiAltitudeUnit());
    } else if (i == TM_BARO_RATE || i == TM_GEOM_RATE) {
      lines.add(g_settings.metricAltitude ? "%s  %+.1f %s" : "%s  %+.0f %s", i == TM_BARO_RATE ? "Baro vertical rate" : "Geom vertical rate",
                uiVerticalValue(value), uiVerticalUnit());
    } else if (i == TM_IAS || i == TM_TAS) {
      lines.add("%s  %.0f %s", i == TM_IAS ? "IAS" : "TAS", uiSpeedValue(value), uiSpeedUnit());
    } else if (i == TM_WIND_SPEED) {
      lines.add("Wind speed  %.1f %s", uiWindValue(value * (1852.0f / 3600.0f)), uiWindUnit());
    } else lines.add(formats[i], value);
  }
}

static const char *detailSource(const UiModel &m) {
  switch (m.source) {
    case FlightSource::AdsbLol: return m.live ? "adsb.lol / LIVE" : "adsb.lol / STALE";
    case FlightSource::AdsbFi:  return m.live ? "adsb.fi / LIVE" : "adsb.fi / STALE";
    case FlightSource::Demo:    return "DEMO DATA";
    default:                   return "SAVED SNAPSHOT";
  }
}

static bool detailCanProject(const UiModel &m) {
  if (m.recentMode || !m.focus || m.focus->heading < 0 || m.focus->heading > 360 || m.focus->gsKt <= 0 ||
      (!m.live && m.source != FlightSource::Demo)) return false;
  const FlightTelemetry *t = m.focus->telemetry;
  return !t || (!t->onGround && (!(t->fields & (1UL << TM_SEEN_POS)) || t->values[TM_SEEN_POS] <= 30));
}

static void detailInfoUpdate(const UiModel &m, float ringKm) {
  uiLocal(dt_infoTitles[DT_ROUTE], "01   ROUTE LOOKUP", "01   航线查询");
  uiLocal(dt_infoTitles[DT_AIRFRAME], "02   AIRFRAME", "02   机身资料");
  uiLocal(dt_infoTitles[DT_KINEMATICS], "03   FLIGHT DATA", "03   飞行数据");
  uiLocal(dt_infoTitles[DT_AVIONICS], "04   AVIONICS", "04   航电");
  uiLocal(dt_infoTitles[DT_SIGNAL], "05   RECEPTION & SITE", "05   信号与站点");
  const Blip *b = m.focus;
  const FlightTelemetry *t = b ? b->telemetry : nullptr;
  const FlightLookup *lookup = m.lookup;
  DetailLines lines;
  if (b && lookup && lookup->hasRoute) {
    char codes[24];
    snprintf(codes, sizeof(codes), "%s  " LV_SYMBOL_RIGHT "  %s",
             lookup->origin.code[0] ? lookup->origin.code : "--",
             lookup->destination.code[0] ? lookup->destination.code : "--");
    detailText(dt_routeCodes, codes);
    lv_obj_clear_flag(dt_routeCodes, LV_OBJ_FLAG_HIDDEN);
    lines.field("Flight", lookup->flightNumber);
    lines.field("Airline", lookup->airline);
    detailAirport(lines, "DEP", lookup->origin);
    detailAirport(lines, "VIA", lookup->midpoint);
    detailAirport(lines, "ARR", lookup->destination);
    lines.add("%s", m.source == FlightSource::Demo ? "Demo route" : "ADSBDB / callsign match");
    const auto &airport = lookup->destination;
    abUpdate(dt_arrival, airport.code, m.destinationIcao, airport.name, true,
             m.metar, m.utcNow, m.metarLoading);
    lv_obj_clear_flag(dt_arrivalCard, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(dt_routeCodes, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(dt_arrivalCard, LV_OBJ_FLAG_HIDDEN);
    lines.add("%s", !b ? "No tracked target" : m.lookupPending ? "Looking up callsign..."
                                                       : "Route unavailable");
  }
  detailText(dt_info[DT_ROUTE], lines.text);

  lines = {};
  if (b) {
    lines.field("Callsign", b->label);
    if (t) {
      lines.field("Mode S", t->hex);
      lines.field("Emitter category", t->emitter);
    }
    if (lookup && lookup->hasAircraft) {
      lines.field("Registration", lookup->registration[0] ? lookup->registration
                                                          : t ? t->registration : nullptr);
      lines.field("ICAO type", lookup->typeCode[0] ? lookup->typeCode : t ? t->typeCode : nullptr);
      lines.field("Model", lookup->model[0] ? lookup->model : t ? t->description : nullptr);
      lines.field("Manufacturer", lookup->manufacturer);
      lines.field("Registered owner", lookup->owner);
      lines.field("Operator code", lookup->operatorCode);
      lines.add("%s", m.source == FlightSource::Demo ? "Demo airframe" : "HexDB / Mode S match");
    } else {
      if (t) {
        lines.field("Registration", t->registration);
        lines.field("ICAO type", t->typeCode);
        lines.field("Model", t->description);
      }
      lines.add("%s", m.lookupPending ? "Looking up registry..." : "Registry unavailable");
    }
  } else lines.add("No tracked target");
  detailText(dt_info[DT_AIRFRAME], lines.text);

  lines = {};
  if (b) {
    lines.add("Position  %.4f, %.4f", b->lat, b->lon);
    float east, north;
    geoOffsetKm(b->lat, b->lon, m.stationLat, m.stationLon, &east, &north);
    float heading = fmodf(atan2f(east, north) / DT_RAD + 360.0f, 360.0f);
    lines.add("To %s  %.1f %s", m.stationCode ? m.stationCode : "scope center", uiDistanceValue(b->distKm), uiDistanceUnit());
    if (m.own.known) lines.add("To me%s  %.1f %s", m.own.viaIp ? " (approx.)" : "",
        uiDistanceValue(groundDistance(b->lat, b->lon, m.own.lat, m.own.lon)), uiDistanceUnit());
    if (m.recent) lines.add("Closest sampled  %.1f %s", uiDistanceValue(m.recent->fix.nearest), uiDistanceUnit());
    if (b->distKm >= 0.01f) lines.add("Bearing from site  %03d deg T", (int)lroundf(heading) % 360);
    if (t && t->onGround) lines.add("Surface position");
    if (!t || t->hasBaroAlt) lines.add("Barometric altitude  %.0f %s", uiAltitudeValue(b->altFt), uiAltitudeUnit());
    if (!t || t->hasGroundSpeed) lines.add("Ground speed  %.0f %s", uiSpeedValue(b->gsKt), uiSpeedUnit());
    if (b->heading >= 0) lines.add("Ground track  %03d deg T", b->heading % 360);
    if (detailCanProject(m))
      lines.add("5 min projected leg  %.1f %s", uiDistanceValue(nmToKm(b->gsKt / 12.0f)), uiDistanceUnit());
    if (detailCanProject(m)) {
      lines.add("Projection: constant GS + true track");
      lines.add("Cone: schematic +/-12 deg");
    }
    if (m.histCount > 0) lines.add("History  %d fixes / last 5 min", m.histCount);
    detailTelemetry(lines, t, TM_GEOM_ALT, TM_NAV_ALT);
  } else lines.add("No tracked target");
  detailText(dt_info[DT_KINEMATICS], lines.text);

  lines = {};
  if (t) {
    lines.field("Squawk", t->squawk);
    lines.field("Emergency", t->emergency);
    detailTelemetry(lines, t, TM_NAV_ALT, TM_SEEN_POS);
  }
  if (!lines.used) lines.add("No avionics fields received");
  detailText(dt_info[DT_AVIONICS], lines.text);

  lines = {};
  lines.add("%s", m.recentMode ? "LAST RECORDED POSITION" : detailSource(m));
  if (t) lines.field("Message source", t->messageType);
  if (m.snapshotAge >= 0 && !m.recentMode) lines.add("Snapshot received  %.0f s ago", m.snapshotAge);
  detailTelemetry(lines, t, TM_SEEN_POS, TM_COUNT);
  if (t) lines.field("SIL basis", t->silType);
  lines.add("Site  %.4f, %.4f", m.stationLat, m.stationLon);
  lines.add("%s", m.stationCode ? m.stationCode : m.stationViaIp ? "IP geolocation (approx.)" : "Scope center");
  if (m.own.known) lines.add("My position%s  %.4f, %.4f", m.own.viaIp ? " (IP)" : "",
                            m.own.lat, m.own.lon);
  if (m.stationViaIp && m.city && strcmp(m.city, "?") != 0) lines.field("City", m.city);
  char interval[24];
  uiRange(interval, sizeof(interval), ringKm);
  lines.add("Scope interval  %s per ring", interval);
  detailText(dt_info[DT_SIGNAL], lines.text);
}

#endif /* RADAR01_DETAIL_INFO_H */

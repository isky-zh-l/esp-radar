#ifndef RADAR01_AIRPORT_BRIEF_H
#define RADAR01_AIRPORT_BRIEF_H

#include <math.h>
#include "../airport_layout.h"
#include "../metar.h"
#include "language.h"

struct AirportBrief {
  const AirportLayout *layout = nullptr;
  int windTrue = -1;
  lv_obj_t *title, *codes, *assignment, *name, *chart, *source, *components;
  lv_obj_t *legend, *metarTitle, *summary, *raw;
};
static const lv_color_t AB_GOLD = lv_color_hex(0xF5C478);
static const lv_color_t AB_MUTED = lv_color_hex(0x92AEB0);
static const lv_color_t AB_GRID = lv_color_hex(0x20393C);

static void abLine(lv_layer_t *layer, lv_point_t a, lv_point_t b, lv_color_t color, int width) {
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.p1 = {(lv_value_precise_t)a.x, (lv_value_precise_t)a.y};
  line.p2 = {(lv_value_precise_t)b.x, (lv_value_precise_t)b.y};
  line.color = color;
  line.width = width;
  lv_draw_line(layer, &line);
}

static void abDrawText(lv_layer_t *layer, lv_point_t p, const char *text, lv_color_t color) {
  lv_draw_label_dsc_t label;
  lv_draw_label_dsc_init(&label);
  label.font = fontS();
  label.color = color;
  label.text = text;
  lv_area_t area = {p.x, p.y, p.x + 48, p.y + 17};
  lv_draw_label(layer, &label, &area);
}

struct AbChartLabels {
  lv_area_t used[24];
  unsigned count = 0;

  void add(lv_area_t box) {
    if (count < sizeof(used) / sizeof(used[0])) used[count++] = box;
  }

  bool fits(lv_area_t box, const lv_area_t &chart) const {
    if (box.x1 < chart.x1 || box.x2 > chart.x2 || box.y1 < chart.y1 || box.y2 > chart.y2)
      return false;
    for (unsigned i = 0; i < count; ++i) {
      const auto &other = used[i];
      if (box.x1 <= other.x2 && box.x2 >= other.x1 && box.y1 <= other.y2 && box.y2 >= other.y1)
        return false;
    }
    return true;
  }
};

static void abRunwayLabel(lv_layer_t *layer, const lv_area_t &chart, AbChartLabels &labels,
                          lv_point_t end, bool left, const char *text) {
  int width = lv_text_get_width(text, strlen(text), fontS(), 0);
  static const int offsets[] = {0, -15, 15, -30, 30, -45, 45};
  const bool sides[] = {left, !left};
  for (bool placeLeft : sides) {
    int x = placeLeft ? end.x - width - 7 : end.x + 7;
    for (int offset : offsets) {
      int y = end.y - 8 + offset;
      lv_area_t box = {x - 2, y, x + width + 2, y + 14};
      if (!labels.fits(box, chart)) continue;
      labels.add(box);
      if (offset) abLine(layer, end, {placeLeft ? box.x2 : box.x1, y + 8}, AB_MUTED, 1);
      abDrawText(layer, {x, y}, text, AB_GOLD);
      return;
    }
  }
}

static void abDraw(lv_event_t *event) {
  const auto &brief = *(const AirportBrief *)lv_event_get_user_data(event);
  lv_layer_t *layer = lv_event_get_layer(event);
  lv_area_t area;
  lv_obj_get_coords(brief.chart, &area);
  int cx = (area.x1 + area.x2) / 2;
  int cy = (area.y1 + area.y2) / 2;
  AbChartLabels labels;
  for (int x = cx; x > area.x1; x -= 24) abLine(layer, {x, area.y1}, {x, area.y2}, AB_GRID, 1);
  for (int x = cx + 24; x < area.x2; x += 24) abLine(layer, {x, area.y1}, {x, area.y2}, AB_GRID, 1);
  for (int y = cy; y > area.y1; y -= 24) abLine(layer, {area.x1, y}, {area.x2, y}, AB_GRID, 1);
  for (int y = cy + 24; y < area.y2; y += 24) abLine(layer, {area.x1, y}, {area.x2, y}, AB_GRID, 1);
  abDrawText(layer, {area.x1 + 10, area.y1 + 8}, "N", AB_MUTED);
  abLine(layer, {area.x1 + 15, area.y1 + 25}, {area.x1 + 15, area.y1 + 42}, AB_MUTED, 1);
  labels.add({area.x1 + 8, area.y1 + 6, area.x1 + 24, area.y1 + 43});
  if (brief.windTrue >= 0) {
    float rad = brief.windTrue * 0.01745329252f;
    float e = sinf(rad), n = -cosf(rad);
    int x = area.x2 - 30, y = area.y1 + 30;
    lv_point_t tip = {x - (int)lroundf(12 * e), y - (int)lroundf(12 * n)};
    lv_point_t from = {x + (int)lroundf(12 * e), y + (int)lroundf(12 * n)};
    abLine(layer, from, tip, COL_VALUE, 2);
    abLine(layer, tip, {tip.x + (int)lroundf(7 * e + 4 * n),
                        tip.y + (int)lroundf(7 * n - 4 * e)}, COL_VALUE, 2);
    abLine(layer, tip, {tip.x + (int)lroundf(7 * e - 4 * n),
                        tip.y + (int)lroundf(7 * n + 4 * e)}, COL_VALUE, 2);
    abDrawText(layer, {x - 18, y + 16}, "WIND", COL_VALUE);
    labels.add({x - 21, y - 13, area.x2, y + 32});
  }
  if (!brief.layout) return;
  int minE = 32767, minN = 32767, maxE = -32767, maxN = -32767;
  for (int i = 0; i < brief.layout->count; ++i) {
    const auto &r = AIRPORT_RUNWAYS[brief.layout->first + i];
    if (!r.located) continue;
    minE = LV_MIN(minE, LV_MIN(r.lowE, r.highE)); maxE = LV_MAX(maxE, LV_MAX(r.lowE, r.highE));
    minN = LV_MIN(minN, LV_MIN(r.lowN, r.highN)); maxN = LV_MAX(maxN, LV_MAX(r.lowN, r.highN));
  }
  float scale = fminf((area.x2 - area.x1 - 112) / (float)LV_MAX(1, maxE - minE),
                     (area.y2 - area.y1 - 46) / (float)LV_MAX(1, maxN - minN));
  int e = (maxE + minE) / 2, n = (maxN + minN) / 2;
  for (int i = 0; i < brief.layout->count; ++i) {
    const auto &r = AIRPORT_RUNWAYS[brief.layout->first + i];
    if (!r.located) continue;
    lv_point_t a = {cx + (int)lroundf((r.lowE - e) * scale), cy - (int)lroundf((r.lowN - n) * scale)};
    lv_point_t b = {cx + (int)lroundf((r.highE - e) * scale), cy - (int)lroundf((r.highN - n) * scale)};
    abLine(layer, a, b, AB_GOLD, 7);
    abLine(layer, a, b, lv_color_hex(0x172123), 3);
    bool vertical = abs(a.y - b.y) > abs(a.x - b.x);
    bool left = a.x + b.x < 2 * cx;
    abRunwayLabel(layer, area, labels, a, vertical ? left : a.x < b.x, r.low);
    abRunwayLabel(layer, area, labels, b, vertical ? left : b.x < a.x, r.high);
  }
}

static lv_obj_t *abLabel(lv_obj_t *parent, lv_color_t color) {
  lv_obj_t *label = lv_label_create(parent);
  lv_obj_set_width(label, lv_pct(100));
  lv_obj_set_style_text_color(label, color, 0);
  lv_obj_set_style_text_line_space(label, 3, 0);
  lv_label_set_text(label, "");
  return label;
}

static lv_obj_t *abCreate(AirportBrief &brief, lv_obj_t *panel, int w) {
  lv_obj_t *body = lv_obj_create(panel);
  lv_obj_remove_style_all(body);
  lv_obj_set_size(body, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(body, 7, 0);
  lv_obj_set_style_pad_bottom(body, 16, 0);
  lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);
  brief.title = abLabel(body, COL_VALUE);
  brief.codes = abLabel(body, COL_TEXT);
  brief.assignment = abLabel(body, AB_GOLD);
  lv_obj_add_flag(brief.assignment, LV_OBJ_FLAG_HIDDEN);
  brief.name = abLabel(body, AB_MUTED);
  brief.chart = lv_obj_create(body);
  lv_obj_remove_style_all(brief.chart);
  lv_obj_set_size(brief.chart, lv_pct(100), w >= 360 ? 143 : 110);
  lv_obj_set_style_bg_color(brief.chart, lv_color_hex(0x0C2024), 0);
  lv_obj_set_style_bg_opa(brief.chart, LV_OPA_COVER, 0);
  lv_obj_clear_flag(brief.chart, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(brief.chart, abDraw, LV_EVENT_DRAW_MAIN, &brief);
  brief.source = abLabel(body, AB_MUTED);
  brief.legend = abLabel(body, COL_VALUE);
  brief.components = abLabel(body, AB_GOLD);
  brief.metarTitle = abLabel(body, COL_VALUE);
  brief.summary = abLabel(body, COL_TEXT);
  brief.raw = abLabel(body, AB_MUTED);
  return body;
}

// METAR directions and catalog headings are true. Positive crosswind comes from the right.
static void abComponent(char *out, size_t size, int heading10, int windTrue, int knots) {
  if (heading10 < 0 || windTrue < 0) { snprintf(out, size, "--"); return; }
  float delta = (windTrue - heading10 / 10.0f) * 0.01745329252f;
  float along = knots * cosf(delta);
  float cross = knots * sinf(delta);
  if (g_settings.metricWind)
    snprintf(out, size, "%c%.1f X%.1f%s", along < -0.097f ? 'T' : 'H', fabsf(along) * 1852.0f / 3600,
             fabsf(cross) * 1852.0f / 3600, cross > 0.097f ? "R" : cross < -0.097f ? "L" : "");
  else snprintf(out, size, "%c%d X%d%s", along < -0.5f ? 'T' : 'H', (int)lroundf(fabsf(along)), (int)lroundf(fabsf(cross)),
                cross >= 0.5f ? "R" : cross <= -0.5f ? "L" : "");
}

static bool abFresh(const Metar *obs, uint32_t utcNow) {
  return obs && obs->utc && utcNow && obs->utc <= (uint64_t)utcNow + 300 &&
         (uint64_t)obs->utc + 5400 >= utcNow;
}

static const char *abReportStatus(const char *icao, bool loading) {
  return icao ? loading ? uiLang("FETCHING", "获取中") : uiLang("NO REPORT", "暂无报文")
              : uiLang("NO ICAO STATION", "未设 ICAO 观测站");
}

static void abUpdate(AirportBrief &brief, const char *code, const char *icao, const char *name,
                     bool destination, const Metar *obs, uint32_t utcNow, bool loading) {
  const auto *layout = airportLayoutFind(icao ? icao : code);
  if (!obs || !obs->utc || !icao || strcmp(obs->icao, icao) != 0) obs = nullptr;
  bool fresh = abFresh(obs, utcNow);
  int wind = -1;
  if (obs && fresh && obs->windKt == 0) wind = 0;
  else if (obs && fresh && obs->windKt > 0 && strspn(obs->windDir, "0123456789") == 3 &&
           strlen(obs->windDir) == 3) {
    int dir = atoi(obs->windDir);
    if (dir > 0 && dir <= 360) wind = dir;
  }
  int arrow = obs && obs->windKt > 0 ? wind : -1;
  if (layout != brief.layout || arrow != brief.windTrue) {
    brief.layout = layout;
    brief.windTrue = arrow;
    lv_obj_invalidate(brief.chart);
  }
  uiCopy(brief.title, destination ? uiLang("DESTINATION RUNWAYS", "目的地跑道")
                               : uiLang("AIRPORT BRIEF", "机场实况"));
  char buf[160];
  if (layout && layout->iata[0]) code = layout->iata;
  if (code && code[0] && icao && strcmp(code, icao) != 0)
    snprintf(buf, sizeof(buf), "%s  /  %s", code, icao);
  else snprintf(buf, sizeof(buf), "%s", icao ? icao : code && code[0] ? code : "---");
  uiCopy(brief.codes, buf, fontL());
  if (destination) {
    uiLocal(brief.assignment, "ASSIGNED RUNWAY  /  UNKNOWN", "指定跑道未知");
    lv_obj_clear_flag(brief.assignment, LV_OBJ_FLAG_HIDDEN);
  }
  if (layout && layout->elevationFt != INT16_MIN)
    snprintf(buf, sizeof(buf), "%s\n%s %.0f %s MSL", layout->name,
             uiLang("ELEV", "标高"), uiAltitudeValue(layout->elevationFt), uiAltitudeUnit());
  else snprintf(buf, sizeof(buf), "%s", layout ? layout->name : name && name[0] ? name :
                destination ? uiLang("Destination airport", "目的地机场") :
                code ? "" : uiLang("Choose an airport in Settings.", "请在设置中选择机场。"));
  uiCopy(brief.name, buf);
  int located = 0;
  bool compact = lv_display_get_horizontal_resolution(lv_display_get_default()) < 360;
  char rows[800] = {};
  size_t used = 0;
  for (int i = 0; layout && i < layout->count; ++i) {
    const auto &r = AIRPORT_RUNWAYS[layout->first + i];
    located += r.located;
    char dimensions[24] = "--", low[24], high[24], lowHeading[10] = "--", highHeading[10] = "--";
    if (r.lengthM && r.widthM) snprintf(dimensions, sizeof(dimensions), "%u x %u m", r.lengthM, r.widthM);
    else if (r.lengthM) snprintf(dimensions, sizeof(dimensions), "%u m", r.lengthM);
    if (r.lowTrue10 >= 0) snprintf(lowHeading, sizeof(lowHeading), "%03dT", (r.lowTrue10 + 5) / 10);
    if (r.highTrue10 >= 0) snprintf(highHeading, sizeof(highHeading), "%03dT", (r.highTrue10 + 5) / 10);
    abComponent(low, sizeof(low), r.lowTrue10, wind, obs ? obs->windKt : 0);
    abComponent(high, sizeof(high), r.highTrue10, wind, obs ? obs->windKt : 0);
    int n = snprintf(rows + used, sizeof(rows) - used, "%s%s / %s    %s\n%s %s  %s%s%s %s  %s",
                     used ? "\n\n" : "", r.low, r.high, dimensions,
                     r.low, lowHeading, low, compact ? "\n" : "    |    ", r.high, highHeading, high);
    if (n < 0 || (size_t)n >= sizeof(rows) - used) break;
    used += n;
  }
  if (located) lv_obj_clear_flag(brief.chart, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(brief.chart, LV_OBJ_FLAG_HIDDEN);
  if (located && located == layout->count)
    uiLocal(brief.source, "NORTH UP  /  OurAirports", "真北朝上  /  OurAirports");
  else if (located)
    uiLocal(brief.source, "PARTIAL LAYOUT  /  OurAirports", "部分跑道有坐标  /  OurAirports");
  else uiLocal(brief.source, "LAYOUT UNAVAILABLE  /  OurAirports", "暂无跑道布局  /  OurAirports");
  uiCopy(brief.legend, wind >= 0 && used ?
         uiLang("METAR MEAN WIND  /  H head | T tail | X cross (kt)", "METAR 平均风  /  H 顶风 | T 顺风 | X 侧风 (kt)") :
         uiLang("RUNWAYS  /  WIND COMPONENTS UNAVAILABLE", "跑道资料  /  暂无风分量"));
  if (wind >= 0 && used && g_settings.metricWind)
    uiCopy(brief.legend, "METAR / H head | T tail | X cross (m/s)");
  uiCopy(brief.components, used ? rows : uiLang("No runway records", "暂无跑道记录"));
  uiLocal(brief.metarTitle, "METAR  /  SURFACE OBSERVATION", "METAR  /  地面实况");
  if (obs) {
    char windText[24] = "--", gust[16] = "--", ceiling[16] = "--";
    if (obs->windKt >= 0) snprintf(windText, sizeof(windText), "%s / %.1f %s",
                                  obs->windDir[0] ? obs->windDir : "--", uiWindValue(obs->windKt * 1852.0f / 3600), uiWindUnit());
    if (obs->gustKt >= 0) snprintf(gust, sizeof(gust), "%.1f %s", uiWindValue(obs->gustKt * 1852.0f / 3600), uiWindUnit());
    if (obs->ceilingFt >= 0) snprintf(ceiling, sizeof(ceiling), "%.0f %s AGL", uiAltitudeValue(obs->ceilingFt), uiAltitudeUnit());
    snprintf(buf, sizeof(buf), uiLang("%s  %02u:%02u UTC%s\nWind %s   Gust %s\nVisibility %s\nCeiling %s",
                    "%s  %02u:%02u UTC%s\n风 %s   阵风 %s\n能见度 %s\n云底高 %s"),
             obs->icao, (unsigned)(obs->utc / 3600 % 24), (unsigned)(obs->utc / 60 % 60),
             utcNow && !fresh ? uiLang(" / OLD", " / 已过时") : "", windText, gust,
             obs->visibility[0] ? obs->visibility : "--", ceiling);
    uiCopy(brief.summary, buf);
  } else uiCopy(brief.summary, abReportStatus(icao, loading));
  uiCopy(brief.raw, obs ? obs->raw : "");
  if (obs) lv_obj_clear_flag(brief.raw, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(brief.raw, LV_OBJ_FLAG_HIDDEN);
}

#endif

#ifndef RADAR01_PAGE_DETAIL_H
#define RADAR01_PAGE_DETAIL_H

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "lvgl.h"
#include "language.h"
#include "ui/ui.h"
#include "ui/style.h"

#define DT_BG     COL_BG
#define DT_GRID   lv_color_hex(0x2A5364)
#define DT_DIM    lv_color_hex(0x142B3B)
#define DT_MUTED  COL_MUTED
#define DT_FLOWN  lv_color_hex(0x49E58B)
#define DT_PRED   lv_color_hex(0x70D6EA)
#define DT_PLANE  lv_color_hex(0xC8FFDC)
#define DT_SITE   lv_color_hex(0xF5C478)

static constexpr float DT_RAD = 0.0174532925f;
static constexpr float DT_CONE_SPREAD = 12 * DT_RAD;

struct DetailTrack {
  lv_point_t history[TRK_POINTS];
  lv_point_t aircraft, forecast, left, right, own;
  int count, course;
  float rangeKm;
  bool hasTarget, hasForecast, hasOwn, recent;
};

static DetailTrack dt_track;
static lv_obj_t *dt_screen, *dt_scroll, *dt_overview, *dt_plot, *dt_back, *dt_more;
static lv_obj_t *dt_title, *dt_dist, *dt_alt, *dt_speed, *dt_course, *dt_status;
static lv_obj_t *dt_distTitle;
static lv_obj_t *dt_flown, *dt_pred, *dt_scale, *dt_station, *dt_own, *dt_header;
static lv_obj_t *dt_ringLabels[4];
static int dt_radius, dt_plotW, dt_plotH;

static bool detailSamePoint(lv_point_t a, lv_point_t b) {
  return a.x == b.x && a.y == b.y;
}

static void detailText(lv_obj_t *label, const char *text) {
  if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

static lv_obj_t *detailLabel(lv_obj_t *parent, const char *text, const lv_font_t *font,
                             lv_color_t color, lv_align_t align, int x, int y) {
  lv_obj_t *label = lv_label_create(parent);
  lv_label_set_text(label, text);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, color, 0);
  lv_obj_align(label, align, x, y);
  return label;
}

static void detailRule(int x, int y, int w) {
  lv_obj_t *rule = lv_obj_create(dt_overview);
  lv_obj_remove_style_all(rule);
  lv_obj_set_pos(rule, x, y);
  lv_obj_set_size(rule, w, 1);
  lv_obj_set_style_bg_color(rule, DT_GRID, 0);
  lv_obj_set_style_bg_opa(rule, LV_OPA_COVER, 0);
  lv_obj_clear_flag(rule, LV_OBJ_FLAG_SCROLLABLE);
}

static void detailLine(lv_layer_t *layer, lv_point_t a, lv_point_t b,
                       lv_color_t color, int width, lv_opa_t opa = LV_OPA_COVER) {
  if (detailSamePoint(a, b)) return;
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.p1 = {a.x, a.y};
  line.p2 = {b.x, b.y};
  line.color = color;
  line.width = width;
  line.opa = opa;
  line.round_start = line.round_end = width > 1;
  lv_draw_line(layer, &line);
}

static void detailTriangle(lv_layer_t *layer, lv_point_t a, lv_point_t b, lv_point_t c,
                           lv_color_t color, lv_opa_t opa) {
  lv_draw_triangle_dsc_t triangle;
  lv_draw_triangle_dsc_init(&triangle);
  triangle.p[0] = {a.x, a.y};
  triangle.p[1] = {b.x, b.y};
  triangle.p[2] = {c.x, c.y};
  triangle.bg_color = color;
  triangle.bg_opa = opa;
  lv_draw_triangle(layer, &triangle);
}

static void detailDraw(lv_event_t *e) {
  lv_area_t area;
  lv_obj_get_coords(dt_plot, &area);
  lv_layer_t *layer = lv_event_get_layer(e);
  lv_point_t center = {area.x1 + dt_plotW / 2, area.y1 + dt_plotH / 2};

  /* North-up grid: four equal ranges and twelve bearing spokes. */
  for (int i = 0; i < 6; i++) {
    float a = i * 30 * DT_RAD;
    int dx = lroundf(dt_radius * sinf(a));
    int dy = lroundf(dt_radius * cosf(a));
    detailLine(layer, {center.x - dx, center.y - dy}, {center.x + dx, center.y + dy},
               DT_DIM, 1);
  }

  lv_draw_arc_dsc_t ring;
  lv_draw_arc_dsc_init(&ring);
  ring.center = center;
  ring.end_angle = 360;
  ring.width = 1;
  for (int i = 1; i <= 4; i++) {
    ring.radius = dt_radius * i / 4;
    ring.color = DT_GRID;
    ring.width = i == 4 ? 2 : 1;
    lv_draw_arc(layer, &ring);
    int x = center.x + ring.radius;
    detailLine(layer, {x, center.y - 3}, {x, center.y + 3}, DT_MUTED, 1);
  }
  for (int i = 0; i < 36; ++i) {
    float a = i * 10 * DT_RAD;
    int inner = dt_radius - (i % 3 == 0 ? 6 : 3);
    detailLine(layer, {center.x + (int)lroundf(inner * sinf(a)), center.y - (int)lroundf(inner * cosf(a))},
               {center.x + (int)lroundf(dt_radius * sinf(a)), center.y - (int)lroundf(dt_radius * cosf(a))},
               i % 9 == 0 ? DT_PRED : DT_GRID, 1);
  }

  ring.radius = 7;
  ring.color = DT_SITE;
  lv_draw_arc(layer, &ring);
  detailLine(layer, {center.x - 3, center.y}, {center.x + 3, center.y}, DT_SITE, 1);
  detailLine(layer, {center.x, center.y - 3}, {center.x, center.y + 3}, DT_SITE, 1);

  const DetailTrack &t = dt_track;
  if (t.hasOwn) {
    lv_point_t p = {center.x + t.own.x, center.y + t.own.y};
    ring.center = p;
    ring.radius = 6;
    ring.color = COL_VALUE;
    lv_draw_arc(layer, &ring);
    detailLine(layer, {p.x - 2, p.y}, {p.x + 2, p.y}, COL_VALUE, 1);
  }
  if (!t.hasTarget) return;

  auto at = [&](lv_point_t p) -> lv_point_t { return {center.x + p.x, center.y + p.y}; };
  lv_point_t plane = at(t.aircraft);
  for (int i = 1; i < 8; i += 2) {
    lv_point_t a = {center.x + t.aircraft.x * i / 8, center.y + t.aircraft.y * i / 8};
    lv_point_t b = {center.x + t.aircraft.x * (i + 1) / 8,
                    center.y + t.aircraft.y * (i + 1) / 8};
    detailLine(layer, a, b, DT_SITE, 1, LV_OPA_80);
  }
  if (t.hasForecast) {
    lv_point_t left = at(t.left), right = at(t.right);
    detailTriangle(layer, plane, left, right, DT_PRED, LV_OPA_10);
    detailLine(layer, plane, left, DT_PRED, 1, LV_OPA_40);
    detailLine(layer, plane, right, DT_PRED, 1, LV_OPA_40);
    detailLine(layer, left, right, DT_PRED, 1, LV_OPA_30);

    /* Explicit dashes also render on diagonal courses in LVGL's software renderer. */
    int dx = t.forecast.x - t.aircraft.x;
    int dy = t.forecast.y - t.aircraft.y;
    for (int i = 1; i < 16; i += 2) {
      lv_point_t a = {plane.x + dx * i / 16, plane.y + dy * i / 16};
      lv_point_t b = {plane.x + dx * (i + 1) / 16, plane.y + dy * (i + 1) / 16};
      detailLine(layer, a, b, DT_PRED, 1, LV_OPA_90);
    }
  }

  for (int i = 0; i < t.count; i++) {
    lv_point_t next = i + 1 < t.count ? at(t.history[i + 1]) : plane;
    int recency = (i + 1) * 100 / t.count;
    detailLine(layer, at(t.history[i]), next, t.recent ? lv_color_hex(0x839DB8) : DT_FLOWN,
               2 + recency * (dt_radius >= 110 ? 3 : 2) / 100,
               (lv_opa_t)(45 + recency * 2));
  }

  if (t.recent || t.course < 0) {
    ring.center = plane;
    ring.radius = t.recent ? 7 : 4;
    ring.width = t.recent ? 2 : 4;
    ring.color = t.recent ? lv_color_hex(0xAFC5DB) : DT_PLANE;
    lv_draw_arc(layer, &ring);
    return;
  }

  float a = t.course * DT_RAD;
  float fx = sinf(a), fy = -cosf(a);
  int size = dt_radius >= 110 ? 12 : 8;
  auto marker = [&](int forward, int side) -> lv_point_t {
    return {plane.x + (int)lroundf(fx * forward - fy * side),
            plane.y + (int)lroundf(fy * forward + fx * side)};
  };
  lv_point_t nose = marker(size, 0);
  lv_point_t notch = marker(-size / 3, 0);
  detailTriangle(layer, nose, marker(-size * 2 / 3, -size * 2 / 3), notch, DT_PLANE, LV_OPA_COVER);
  detailTriangle(layer, nose, notch, marker(-size * 2 / 3, size * 2 / 3), DT_PLANE, LV_OPA_COVER);
}

#include "detail_info.h"

static void detailScroll(int direction) {
  int h = lv_display_get_vertical_resolution(lv_display_get_default());
  lv_obj_scroll_by_bounded(dt_scroll, 0, -direction * (h * 3 / 4), LV_ANIM_ON);
}

void detailCreate(lv_obj_t *parent) {
  dt_screen = lv_obj_create(parent);
  lv_obj_remove_style_all(dt_screen);
  lv_obj_set_size(dt_screen, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(dt_screen, DT_BG, 0);
  lv_obj_set_style_bg_opa(dt_screen, LV_OPA_COVER, 0);
  lv_obj_clear_flag(dt_screen, LV_OBJ_FLAG_SCROLLABLE);

  lv_display_t *display = lv_display_get_default();
  int w = lv_display_get_horizontal_resolution(display);
  int h = lv_display_get_vertical_resolution(display);
  int s = w < h ? w : h;
  bool compact = s < 360;
  int pad = s / 20;
  int edge = uiCornerInset(pad);
  int header = compact ? 55 : 80;
  int footer = h - (compact ? 68 : 76);
  int viewportH = h - 25;
  dt_scroll = lv_obj_create(dt_screen);
  lv_obj_remove_style_all(dt_scroll);
  lv_obj_set_size(dt_scroll, w, viewportH);
  lv_obj_set_scroll_dir(dt_scroll, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(dt_scroll, LV_SCROLLBAR_MODE_ACTIVE);
  lv_obj_set_style_bg_color(dt_scroll, DT_MUTED, LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(dt_scroll, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(dt_scroll, 3, LV_PART_SCROLLBAR);
  lv_obj_clear_flag(dt_scroll, LV_OBJ_FLAG_SCROLL_CHAIN);

  dt_overview = lv_obj_create(dt_scroll);
  lv_obj_remove_style_all(dt_overview);
  lv_obj_set_size(dt_overview, w, viewportH);
  lv_obj_clear_flag(dt_overview, LV_OBJ_FLAG_SCROLLABLE);

  dt_header = detailLabel(dt_overview, compact ? "TRACK" : "FLIGHT TRACK",
              fontS(), DT_FLOWN, LV_ALIGN_TOP_LEFT, edge, pad / 2);
  dt_distTitle = detailLabel(dt_overview, "GROUND RANGE", fontS(), DT_SITE, LV_ALIGN_TOP_RIGHT, -edge, pad / 2);
  dt_title = detailLabel(dt_overview, "", compact ? fontM() : fontXL(),
                         COL_TEXT, LV_ALIGN_TOP_LEFT, pad, pad / 2 + 16);
  dt_dist = detailLabel(dt_overview, "", fontM(), DT_SITE, LV_ALIGN_TOP_RIGHT, -pad, pad / 2 + 18);
  detailRule(pad, header, w - 2 * pad);

  int plotTop = header + 8;
  dt_plotW = w - 2 * pad;
  dt_plotH = footer - plotTop - 8;
  int plotSide = dt_plotW < dt_plotH ? dt_plotW : dt_plotH;
  dt_radius = plotSide / 2 - 20;
  dt_plot = lv_obj_create(dt_overview);
  lv_obj_remove_style_all(dt_plot);
  lv_obj_set_pos(dt_plot, pad, plotTop);
  lv_obj_set_size(dt_plot, dt_plotW, dt_plotH);
  lv_obj_clear_flag(dt_plot, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(dt_plot, detailDraw, LV_EVENT_DRAW_MAIN, nullptr);

  dt_flown = detailLabel(dt_plot, "", fontS(), DT_FLOWN, LV_ALIGN_TOP_LEFT, 0, 0);
  dt_pred = detailLabel(dt_plot, "", fontS(), DT_PRED, LV_ALIGN_TOP_RIGHT, 0, 0);
  dt_scale = detailLabel(dt_plot, "", fontS(), DT_MUTED, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
  dt_station = detailLabel(dt_plot, "", fontS(), DT_SITE, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  dt_own = detailLabel(dt_plot, "", fontS(), COL_VALUE, LV_ALIGN_LEFT_MID, 0, 12);
  int bearing = dt_radius + 11;
  detailLabel(dt_plot, "N", fontS(), DT_MUTED, LV_ALIGN_CENTER, 0, -bearing);
  detailLabel(dt_plot, "E", fontS(), DT_MUTED, LV_ALIGN_CENTER, bearing, 0);
  detailLabel(dt_plot, "S", fontS(), DT_MUTED, LV_ALIGN_CENTER, 0, bearing);
  detailLabel(dt_plot, "W", fontS(), DT_MUTED, LV_ALIGN_CENTER, -bearing, 0);
  if (!compact) {
    for (int i = 0; i < 4; ++i)
      dt_ringLabels[i] = detailLabel(dt_plot, "", fontS(), DT_MUTED, LV_ALIGN_CENTER,
                                    dt_radius * (i + 1) / 4, 14);
  }

  detailRule(pad, footer, w - 2 * pad);
  if (!compact) {
    int gap = 6, cellW = (w - 2 * pad - 2 * gap) / 3;
    for (int i = 0; i < 3; ++i) {
      lv_obj_t *cell = lv_obj_create(dt_overview);
      lv_obj_remove_style_all(cell);
      lv_obj_set_pos(cell, pad + i * (cellW + gap), footer + 3);
      lv_obj_set_size(cell, cellW, 46);
      lv_obj_set_style_bg_color(cell, COL_PANEL, 0);
      lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, 0);
      lv_obj_set_style_radius(cell, 6, 0);
      lv_obj_set_style_border_color(cell, DT_GRID, 0);
      lv_obj_set_style_border_width(cell, 1, 0);
      lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
      lv_obj_clear_flag(cell, LV_OBJ_FLAG_CLICKABLE);
    }
  }
  detailLabel(dt_overview, compact ? "ALT" : "BARO ALT", fontS(), DT_MUTED,
              LV_ALIGN_TOP_LEFT, pad, footer + 6);
  detailLabel(dt_overview, compact ? "GS" : "GROUND SPD", fontS(), DT_MUTED,
              LV_ALIGN_TOP_MID, 0, footer + 6);
  detailLabel(dt_overview, compact ? "TRK T" : "TRK TRUE", fontS(), DT_MUTED, LV_ALIGN_TOP_RIGHT, -pad - 4, footer + 6);
  const lv_font_t *valueFont = compact ? fontS() : fontM();
  dt_alt = detailLabel(dt_overview, "", valueFont, COL_TEXT, LV_ALIGN_TOP_LEFT, pad + (compact ? 0 : 6), footer + 22);
  dt_speed = detailLabel(dt_overview, "", valueFont, COL_TEXT, LV_ALIGN_TOP_MID, 0, footer + 22);
  dt_course = detailLabel(dt_overview, "", valueFont, COL_TEXT, LV_ALIGN_TOP_RIGHT, -pad - (compact ? 0 : 6), footer + 22);
  dt_status = detailLabel(dt_screen, "", fontS(), DT_MUTED, LV_ALIGN_BOTTOM_RIGHT, -edge, -5);
  dt_more = detailLabel(dt_screen, LV_SYMBOL_DOWN "  MORE", fontS(), DT_FLOWN,
                        LV_ALIGN_BOTTOM_MID, 0, -5);
  lv_obj_add_flag(dt_more, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(dt_more, 5);
  lv_obj_add_event_cb(dt_more, [](lv_event_t *) {
    if (lv_obj_get_scroll_y(dt_scroll) > 80) lv_obj_scroll_to_y(dt_scroll, 0, LV_ANIM_ON);
    else detailScroll(1);
  }, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_event_cb(dt_scroll, [](lv_event_t *) {
    uiCopy(dt_more, lv_obj_get_scroll_y(dt_scroll) > 80 ? uiLang(LV_SYMBOL_UP "  TOP", LV_SYMBOL_UP "  顶部")
                                                        : uiLang(LV_SYMBOL_DOWN "  MORE", LV_SYMBOL_DOWN "  详情"));
  }, LV_EVENT_SCROLL, nullptr);
  detailInfoCreate(w, viewportH, pad);

  dt_back = lv_obj_create(dt_screen);
  lv_obj_remove_style_all(dt_back);
  lv_obj_set_size(dt_back, 76, 24);
  lv_obj_set_style_radius(dt_back, 4, 0);
  lv_obj_set_style_bg_color(dt_back, DT_BG, 0);
  lv_obj_set_style_bg_opa(dt_back, LV_OPA_COVER, 0);
  lv_obj_clear_flag(dt_back, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(dt_back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(dt_back, LV_ALIGN_BOTTOM_LEFT, edge - 8, -1);
  lv_obj_set_ext_click_area(dt_back, 5);
  detailLabel(dt_back, LV_SYMBOL_LEFT "  BACK", fontS(), DT_MUTED, LV_ALIGN_CENTER, 0, 0);
  uiPressFeedback(dt_back);
}

static DetailTrack detailProject(const UiModel &m) {
  DetailTrack t = {};
  t.recent = m.recentMode;
  t.course = -1;
  t.rangeKm = 4;
  if (!m.focus) return t;
  const Blip &b = *m.focus;
  t.hasTarget = true;
  t.count = m.hist && m.histCount > 0 ? m.histCount : 0;
  if (t.count > TRK_POINTS) t.count = TRK_POINTS;
  if (b.heading >= 0 && b.heading <= 360) t.course = b.heading % 360;
  t.hasForecast = detailCanProject(m);

  /* Keep the entire measured track and 5-minute projection in view at one scale. */
  struct Offset { float x, y; };
  Offset offsets[TRK_POINTS + 3] = {};
  int n = t.count;
  for (int i = 0; i < n; i++) {
    float east, north;
    geoOffsetKm(m.hist[i].lat, m.hist[i].lon, b.lat, b.lon, &east, &north);
    offsets[i] = {east, -north};
  }

  float course = t.course * DT_RAD;
  float distance = b.gsKt * (1.852f / 12.0f);
  if (t.hasForecast) {
    offsets[n++] = {distance * sinf(course), -distance * cosf(course)};
    float edge = distance / cosf(DT_CONE_SPREAD);
    offsets[n++] = {edge * sinf(course - DT_CONE_SPREAD), -edge * cosf(course - DT_CONE_SPREAD)};
    offsets[n++] = {edge * sinf(course + DT_CONE_SPREAD), -edge * cosf(course + DT_CONE_SPREAD)};
  }

  float east, north;
  geoOffsetKm(b.lat, b.lon, m.stationLat, m.stationLon, &east, &north);
  Offset center = {-east, north}; /* station relative to the aircraft */
  float reach = hypotf(center.x, center.y);
  for (int i = 0; i < n; i++) {
    reach = fmaxf(reach, hypotf(offsets[i].x - center.x, offsets[i].y - center.y));
  }
  float step = fmaxf(1.0f, kmToNm(reach) * 1.12f / 4);
  int ringNm = step <= 2 ? (int)ceilf(step) : step <= 5 ? 5 : 5 * (int)ceilf(step / 5);
  t.rangeKm = nmToKm(4 * ringNm);
  float scale = (float)dt_radius / t.rangeKm;

  auto pixel = [&](Offset p) -> lv_point_t {
    return {(int)lroundf((p.x - center.x) * scale), (int)lroundf((p.y - center.y) * scale)};
  };
  t.aircraft = pixel({0, 0});
  if (m.stationCode && m.own.known) {
    float ownEast, ownNorth;
    geoOffsetKm(m.own.lat, m.own.lon, m.stationLat, m.stationLon, &ownEast, &ownNorth);
    t.own = {(int)lroundf(ownEast * scale), (int)lroundf(-ownNorth * scale)};
    t.hasOwn = hypotf(ownEast, ownNorth) <= t.rangeKm;
  }
  for (int i = 0; i < t.count; i++) t.history[i] = pixel(offsets[i]);
  while (t.count > 0 && detailSamePoint(t.history[t.count - 1], t.aircraft)) t.count--;
  if (t.hasForecast) {
    t.forecast = pixel(offsets[n - 3]);
    t.left = pixel(offsets[n - 2]);
    t.right = pixel(offsets[n - 1]);
  }
  return t;
}

void detailUpdate(const UiModel &m) {
  DetailTrack next = detailProject(m);
  // Compare the projected values so a clock tick alone does not redraw the scope.
  if (next.count != dt_track.count || next.course != dt_track.course ||
      next.rangeKm != dt_track.rangeKm || next.hasTarget != dt_track.hasTarget ||
      next.hasForecast != dt_track.hasForecast || next.hasOwn != dt_track.hasOwn ||
      next.recent != dt_track.recent || !detailSamePoint(next.own, dt_track.own) ||
      memcmp(next.history, dt_track.history, next.count * sizeof(lv_point_t)) != 0 ||
      !detailSamePoint(next.aircraft, dt_track.aircraft) ||
      !detailSamePoint(next.forecast, dt_track.forecast) ||
      !detailSamePoint(next.left, dt_track.left) ||
      !detailSamePoint(next.right, dt_track.right)) {
    dt_track = next;
    lv_obj_invalidate(dt_plot);
  }

  bool compact = dt_plotW < 330;
  uiCopy(dt_header, m.recentMode ? uiLang(compact ? "LAST SEEN" : "LAST SEEN TRACK", "历史航迹")
                               : uiLang(compact ? "TRACK" : "FLIGHT TRACK", "飞行航迹"));
  uiLocal(lv_obj_get_child(dt_back, 0), LV_SYMBOL_LEFT "  BACK", LV_SYMBOL_LEFT "  返回");
  uiCopy(dt_more, lv_obj_get_scroll_y(dt_scroll) > 80 ? uiLang(LV_SYMBOL_UP "  TOP", LV_SYMBOL_UP "  顶部")
                                                      : uiLang(LV_SYMBOL_DOWN "  MORE", LV_SYMBOL_DOWN "  详情"));
  uiCopy(dt_status, m.recentMode ? uiLang("RECORDED", "历史记录") : m.live ? uiLang("LIVE", "实时") : m.source == FlightSource::Demo ? uiLang("DEMO", "演示")
                            : m.source == FlightSource::None ? uiLang("CACHE", "缓存") : uiLang("STALE", "数据陈旧"));
  char site[18];
  snprintf(site, sizeof(site), "+ %s", m.stationCode ? m.stationCode : m.own.known ? "YOU" : "CENTER");
  detailText(dt_station, site);
  char rangeTitle[20];
  snprintf(rangeTitle, sizeof(rangeTitle), "TO %s", m.stationCode ? m.stationCode
           : m.own.known ? (m.own.viaIp ? "~YOU" : "YOU") : "CENTER");
  detailText(dt_distTitle, rangeTitle);
  detailText(dt_own, m.stationCode && m.own.known ? next.hasOwn ? (m.own.viaIp ? "~YOU" : "YOU")
                                                               : "YOU OFF MAP" : "");
  if (next.hasOwn)
    lv_obj_align(dt_own, LV_ALIGN_CENTER, LV_CLAMP(-dt_plotW / 2 + 36,
                 next.own.x + (next.own.x <= next.aircraft.x ? -25 : 25),
                 dt_plotW / 2 - 36), LV_CLAMP(-dt_plotH / 2 + 24, next.own.y + 18, dt_plotH / 2 - 22));
  else lv_obj_align(dt_own, LV_ALIGN_LEFT_MID, 0, 12);
  uiCopy(dt_flown, next.count ? m.recentMode ? uiLang("RECORDED", "已记录") : uiLang("FLOWN", "已飞航迹") : uiLang("NO HISTORY", "暂无历史"));
  char seen[26] = {};
  if (m.recent) {
    uint32_t utc = m.recent->fix.seenUtc;
    if (utc) snprintf(seen, sizeof(seen), "SEEN %02u:%02uZ", (unsigned)((utc / 3600) % 24),
                      (unsigned)((utc / 60) % 60));
    else snprintf(seen, sizeof(seen), "SEEN %um AGO",
                  (unsigned)((m.frameMs - m.recent->fix.seenMs) / 60000));
  }
  uiCopy(dt_pred, m.recentMode ? seen : next.hasForecast ? uiLang("EST. +5 MIN", "预测 +5 min") : uiLang("NO EST.", "暂无预测"));

  const Blip *b = m.focus;
  detailInfoUpdate(m, next.rangeKm / 4);
  detailText(dt_title, b ? (b->label && b->label[0] ? b->label : "UNKNOWN") : "NO TARGET");
  if (!b) {
    detailText(dt_scale, "");
    for (auto *label : dt_ringLabels) if (label) detailText(label, "");
    detailText(dt_dist, "--");
    detailText(dt_alt, "--");
    detailText(dt_speed, "--");
    detailText(dt_course, "--");
    return;
  }

  char buf[24];
  char interval[16];
  uiRange(interval, sizeof(interval), next.rangeKm / 4);
  snprintf(buf, sizeof(buf), "%s / ring", interval);
  detailText(dt_scale, buf);
  for (int i = 0; i < 4 && dt_ringLabels[i]; ++i) {
    float value = uiDistanceValue(next.rangeKm) * (i + 1) / 4;
    snprintf(buf, sizeof(buf), fabsf(value - roundf(value)) < .01f ? "%.0f" : "%.1f", value);
    if (g_settings.metricDistance && i % 2 == 0) buf[0] = 0; // leave room for converted decimal labels
    detailText(dt_ringLabels[i], buf);
  }
  snprintf(buf, sizeof(buf), "%.1f %s", uiDistanceValue(b->distKm), uiDistanceUnit());
  detailText(dt_dist, buf);
  snprintf(buf, sizeof(buf), "%.0f %s", uiAltitudeValue(b->altFt), uiAltitudeUnit());
  detailText(dt_alt, b->telemetry && !b->telemetry->hasBaroAlt
                     ? (b->telemetry->onGround ? "GND" : "--") : buf);
  snprintf(buf, sizeof(buf), "%.0f %s", uiSpeedValue(b->gsKt), uiSpeedUnit());
  detailText(dt_speed, b->telemetry && !b->telemetry->hasGroundSpeed ? "--" : buf);
  snprintf(buf, sizeof(buf), "%03d\xC2\xB0T", next.course);
  detailText(dt_course, next.course >= 0 ? buf : "--");
}

#endif /* RADAR01_PAGE_DETAIL_H */

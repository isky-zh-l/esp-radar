#ifndef RADAR01_PAGE_RADAR_H
#define RADAR01_PAGE_RADAR_H
/* ============================================================
   page_radar.h —— 雷达页（LVGL）
   ------------------------------------------------------------
   抗锯齿圆环、旋转扫描扇、分层配色、选中四角框。
   ============================================================ */

#include <stdio.h>
#include <math.h>
#include "lvgl.h"
#include "language.h"
#include "ui/ui.h"
#include "ui/style.h"

#define RING_N 5
#define SWEEP_BANDS 6
static const lv_color_t RD_BEZEL = lv_color_hex(0x55AFB4);
static const lv_color_t RD_RING = lv_color_hex(0x2B5965);
static const lv_color_t RD_GRID = lv_color_hex(0x183747);
static const lv_color_t RD_INK = lv_color_hex(0x94B9B8);
static const lv_color_t RD_MINT = lv_color_hex(0x5EF2B4);
static const lv_color_t RD_FACE = lv_color_hex(0x06121D);

static lv_obj_t *rd_screen, *rd_scope;
static lv_obj_t *rd_blip[MAX_BLIPS], *rd_sel, *rd_tag[3];
static lv_obj_t *rd_title, *rd_city, *rd_clock, *rd_count, *rd_range, *rd_feed, *rd_ringLabel[RING_N];
static lv_obj_t *rd_wifi[3];
static lv_obj_t *rd_site, *rd_you, *rd_alert, *rd_empty, *rd_sitePin, *rd_youPin;
static int rd_cx, rd_cy, rd_r, rd_q;
static bool rd_compact;
static lv_point_t rd_sweep[SWEEP_BANDS + 1];
static lv_point_t rd_tick[72], rd_tickInner[72];
static int rd_courses[MAX_BLIPS];
static uint32_t rd_phase, rd_phaseTick;

static lv_obj_t *rdPanel(lv_obj_t *parent, int w, int h, lv_color_t fill) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, fill, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, 9, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

static lv_obj_t *rdLabel(lv_obj_t *parent, const char *text, lv_color_t color, const lv_font_t *font) {
  lv_obj_t *o = lv_label_create(parent);
  lv_obj_set_style_text_font(o, font, 0);
  lv_obj_set_style_text_color(o, color, 0);
  lv_label_set_text(o, text);
  return o;
}

static void rdLine(lv_layer_t *layer, lv_point_t a, lv_point_t b, lv_color_t color, int width) {
  const auto &clip = layer->_clip_area;
  if (LV_MIN(a.x, b.x) - width > clip.x2 || LV_MAX(a.x, b.x) + width < clip.x1 ||
      LV_MIN(a.y, b.y) - width > clip.y2 || LV_MAX(a.y, b.y) + width < clip.y1) return;
  lv_draw_line_dsc_t line;
  lv_draw_line_dsc_init(&line);
  line.p1 = {(lv_value_precise_t)a.x, (lv_value_precise_t)a.y};
  line.p2 = {(lv_value_precise_t)b.x, (lv_value_precise_t)b.y};
  line.color = color;
  line.width = width;
  lv_draw_line(layer, &line);
}

static void rdSetColor(lv_obj_t *obj, lv_color_t color) {
  if (!lv_color_eq(lv_obj_get_style_bg_color(obj, 0), color))
    lv_obj_set_style_bg_color(obj, color, 0);
}

static lv_point_t rdPolar(float angle, int radius) {
  return {(int)lroundf(cosf(angle) * radius), (int)lroundf(sinf(angle) * radius)};
}

static lv_area_t rdSweepArea(const lv_area_t &scope) {
  int x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (const auto &p : rd_sweep) {
    x1 = LV_MIN(x1, p.x); x2 = LV_MAX(x2, p.x);
    y1 = LV_MIN(y1, p.y); y2 = LV_MAX(y2, p.y);
  }
  int x = scope.x1 + rd_r, y = scope.y1 + rd_r;
  return {x + x1 - 3, y + y1 - 3, x + x2 + 3, y + y2 + 3};
}

static void rdDrawScope(lv_event_t *event) {
  lv_layer_t *layer = lv_event_get_layer(event);
  lv_area_t area;
  lv_obj_get_coords(rd_scope, &area);
  lv_point_t center = {area.x1 + rd_r, area.y1 + rd_r};
  for (int i = 0; i < 72; ++i) {
    lv_point_t end = {center.x + rd_tick[i].x, center.y + rd_tick[i].y};
    lv_point_t inner = {center.x + rd_tickInner[i].x, center.y + rd_tickInner[i].y};
    if (i % 6 == 0)
      rdLine(layer, {center.x, center.y}, inner, RD_GRID, 1);
    rdLine(layer, inner, end, i % 6 == 0 ? RD_BEZEL : RD_RING, i % 18 == 0 ? 3 : 1);
  }
  lv_draw_triangle_dsc_t triangle;
  lv_draw_triangle_dsc_init(&triangle);
  triangle.bg_color = RD_MINT;
  triangle.p[0] = {(lv_value_precise_t)center.x, (lv_value_precise_t)center.y};
  for (int i = 0; i < SWEEP_BANDS; ++i) {
    triangle.bg_opa = 35 - 5 * i;
    triangle.p[1] = {(lv_value_precise_t)(center.x + rd_sweep[i].x),
                     (lv_value_precise_t)(center.y + rd_sweep[i].y)};
    triangle.p[2] = {(lv_value_precise_t)(center.x + rd_sweep[i + 1].x),
                     (lv_value_precise_t)(center.y + rd_sweep[i + 1].y)};
    lv_draw_triangle(layer, &triangle);
  }
  rdLine(layer, center, {center.x + rd_sweep[0].x, center.y + rd_sweep[0].y}, RD_MINT, 2);
}

static void rdAnimateScope(lv_timer_t *) {
  if (lv_obj_has_flag(rd_screen, LV_OBJ_FLAG_HIDDEN)) return;
  lv_area_t scope;
  lv_obj_get_coords(rd_scope, &scope);
  lv_area_t old = rdSweepArea(scope);
  float a = ((rd_phase + lv_tick_get() - rd_phaseTick) % 6500) * (6.2831853f / 6500.0f);
  for (int i = 0; i <= SWEEP_BANDS; ++i)
    rd_sweep[i] = rdPolar(a - i * (0.42f / SWEEP_BANDS), rd_r - 3);
  lv_area_t next = rdSweepArea(scope);
  lv_obj_invalidate_area(rd_scope, &old);
  lv_obj_invalidate_area(rd_scope, &next);
}

static void rdDrawTarget(lv_event_t *event) {
  int index = (int)(intptr_t)lv_event_get_user_data(event);
  lv_obj_t *target = (lv_obj_t *)lv_event_get_target(event);
  lv_area_t box;
  lv_obj_get_coords(target, &box);
  lv_point_t center = {(box.x1 + box.x2) / 2, (box.y1 + box.y2) / 2};
  lv_layer_t *layer = lv_event_get_layer(event);
  lv_color_t color = lv_obj_get_style_bg_color(target, 0);
  if (rd_courses[index] < 0) {
    rdLine(layer, {center.x - 3, center.y}, {center.x + 3, center.y}, color, 3);
    return;
  }
  float angle = rd_courses[index] * 0.0174532925f;
  float fx = sinf(angle), fy = -cosf(angle);
  auto point = [&](int forward, int side) -> lv_point_precise_t {
    return {(lv_value_precise_t)(center.x + lroundf(fx * forward - fy * side)),
            (lv_value_precise_t)(center.y + lroundf(fy * forward + fx * side))};
  };
  lv_draw_triangle_dsc_t triangle;
  lv_draw_triangle_dsc_init(&triangle);
  triangle.bg_color = color;
  triangle.p[0] = point(rd_q / 2, 0);
  triangle.p[1] = point(-rd_q / 2, -rd_q / 2);
  triangle.p[2] = point(-rd_q / 5, 0);
  lv_draw_triangle(layer, &triangle);
  triangle.p[1] = point(-rd_q / 5, 0);
  triangle.p[2] = point(-rd_q / 2, rd_q / 2);
  lv_draw_triangle(layer, &triangle);
}

static void rdDrawSelection(lv_event_t *event) {
  lv_area_t a;
  lv_obj_get_coords(rd_sel, &a);
  lv_layer_t *layer = lv_event_get_layer(event);
  int arm = rd_compact ? 6 : 9;
  for (int i = 0; i < 4; ++i) {
    int x = i & 1 ? a.x2 : a.x1, y = i & 2 ? a.y2 : a.y1;
    rdLine(layer, {x, y}, {x + (i & 1 ? -arm : arm), y}, COL_AMBER, 2);
    rdLine(layer, {x, y}, {x, y + (i & 2 ? -arm : arm)}, COL_AMBER, 2);
  }
}

void radarCreate(lv_obj_t *parent) {
  rd_screen = lv_obj_create(parent);
  lv_obj_set_size(rd_screen, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(rd_screen, COL_BG, 0);
  lv_obj_set_style_bg_opa(rd_screen, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(rd_screen, 0, 0);
  lv_obj_set_style_pad_all(rd_screen, 0, 0);
  lv_obj_clear_flag(rd_screen, LV_OBJ_FLAG_SCROLLABLE);

  int w = lv_display_get_horizontal_resolution(lv_display_get_default());
  int h = lv_display_get_vertical_resolution(lv_display_get_default());
  rd_compact = w < 360;
  rd_cx = w / 2;
  rd_cy = h / 2;
  rd_r = scopeRadiusPx(w, h);
  rd_q = rd_compact ? 10 : 14;

  // Five calibrated range rings and a bright instrument bezel.
  for (int i = RING_N; i >= 1; --i) {
    int r = rd_r * i / RING_N;
    lv_obj_t *ring = rdPanel(rd_screen, 2 * r + 1, 2 * r + 1, RD_FACE);
    lv_obj_set_pos(ring, rd_cx - r, rd_cy - r);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(ring, i == RING_N ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(ring, i == RING_N ? RD_BEZEL : RD_RING, 0);
    lv_obj_set_style_border_width(ring, i == RING_N ? (rd_compact ? 3 : 4) : 2, 0);
  }
  rd_scope = rdPanel(rd_screen, 2 * rd_r + 1, 2 * rd_r + 1, RD_FACE);
  lv_obj_set_pos(rd_scope, rd_cx - rd_r, rd_cy - rd_r);
  lv_obj_set_style_bg_opa(rd_scope, LV_OPA_TRANSP, 0);
  for (int i = 0; i < 72; ++i) {
    float angle = i * 0.0872664626f;
    rd_tick[i] = rdPolar(angle, rd_r - 3);
    rd_tickInner[i] = rdPolar(angle, rd_r - (i % 6 == 0 ? 13 : 8));
  }
  lv_obj_add_event_cb(rd_scope, rdDrawScope, LV_EVENT_DRAW_MAIN, nullptr);

  const char *compass[] = {"N", "E", "S", "W"};
  for (int i = 0; i < 4; ++i) {
    lv_obj_t *label = rdLabel(rd_screen, compass[i], i == 0 ? RD_MINT : RD_INK, fontS());
    lv_point_t p = rdPolar(i * 1.570796327f - 1.570796327f, rd_r + (rd_compact ? -12 : 12));
    if (i == 2 && !rd_compact) p.y -= 5;
    if (i % 2) p.x = (i == 1 ? 1 : -1) * (rd_r - 21);
    lv_obj_align(label, LV_ALIGN_CENTER, p.x, p.y);
  }
  for (auto &label : rd_ringLabel) {
    label = rdLabel(rd_screen, "", RD_INK, fontS());
    lv_obj_set_style_bg_color(label, RD_FACE, 0);
    lv_obj_set_style_bg_opa(label, LV_OPA_90, 0);
    lv_obj_set_style_pad_hor(label, 3, 0);
  }

  /* ADS-B targets */
  for (int i = 0; i < MAX_BLIPS; i++) {
    rd_blip[i] = rdPanel(rd_screen, rd_q, rd_q, COL_LABEL);
    lv_obj_set_style_bg_opa(rd_blip[i], LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(rd_blip[i], rdDrawTarget, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)i);
    lv_obj_add_flag(rd_blip[i], LV_OBJ_FLAG_HIDDEN);

  }
  for (auto &label : rd_tag) {
    label = rdLabel(rd_screen, "", COL_TEXT, fontS());
    lv_obj_set_style_bg_color(label, lv_color_hex(0x10272A), 0);
    lv_obj_set_style_bg_opa(label, LV_OPA_90, 0);
    lv_obj_set_style_radius(label, 4, 0);
    lv_obj_set_style_pad_hor(label, 4, 0);
    lv_obj_set_style_pad_ver(label, 2, 0);
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
  }

  /* 选中框 */
  rd_sel = lv_obj_create(rd_screen);
  lv_obj_set_size(rd_sel, rd_q * 3, rd_q * 3);
  lv_obj_set_style_bg_opa(rd_sel, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_color(rd_sel, COL_AMBER, 0);
  lv_obj_set_style_border_width(rd_sel, 0, 0);
  lv_obj_add_event_cb(rd_sel, rdDrawSelection, LV_EVENT_DRAW_MAIN, nullptr);
  lv_obj_set_style_radius(rd_sel, 4, 0);
  lv_obj_add_flag(rd_sel, LV_OBJ_FLAG_HIDDEN);

  const int hudW = w - (rd_compact ? 24 : 72);
  lv_obj_t *header = rdPanel(rd_screen, hudW, 42, COL_PANEL);
  lv_obj_set_style_border_width(header, 1, 0);
  lv_obj_set_style_border_color(header, COL_GRID, 0);
  lv_obj_align(header, LV_ALIGN_TOP_MID, 0, rd_compact ? 14 : 11);
  rd_title = rdLabel(header, "RADAR", COL_TEXT, fontM());
  lv_obj_align(rd_title, LV_ALIGN_TOP_LEFT, 11, 3);
  rd_city = rdLabel(header, "", RD_INK, fontS());
  lv_obj_set_width(rd_city, hudW / 2 - (rd_compact ? 25 : 15));
  lv_label_set_long_mode(rd_city, LV_LABEL_LONG_DOT);
  lv_obj_align(rd_city, LV_ALIGN_BOTTOM_LEFT, 12, -2);
  rd_clock = rdLabel(header, "", RD_MINT, fontM());
  lv_obj_align(rd_clock, LV_ALIGN_RIGHT_MID, -33, 0);
  for (int i = 0; i < 3; ++i) {
    rd_wifi[i] = rdPanel(header, 3, 5 + 4 * i, RD_MINT);
    lv_obj_set_style_radius(rd_wifi[i], 1, 0);
    lv_obj_align(rd_wifi[i], LV_ALIGN_BOTTOM_RIGHT, -11 - (2 - i) * 5, -13);
    lv_obj_add_flag(rd_wifi[i], LV_OBJ_FLAG_HIDDEN);
  }

  lv_obj_t *footer = rdPanel(rd_screen, hudW, 39, COL_PANEL);
  lv_obj_set_style_border_width(footer, 1, 0);
  lv_obj_set_style_border_color(footer, COL_GRID, 0);
  lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, rd_compact ? -12 : -10);
  rd_count = rdLabel(footer, "", RD_MINT, fontS());
  lv_obj_align(rd_count, LV_ALIGN_TOP_LEFT, 10, 3);
  rd_feed = rdLabel(footer, "", RD_INK, fontS());
  lv_obj_align(rd_feed, LV_ALIGN_BOTTOM_LEFT, 10, -3);
  rd_range = rdLabel(footer, "", COL_TEXT, fontM());
  lv_obj_align(rd_range, LV_ALIGN_RIGHT_MID, -10, 0);
  auto marker = [&](lv_color_t color) {
    lv_obj_t *label = lv_label_create(rd_screen);
    lv_obj_set_style_text_color(label, color, 0);
    lv_obj_set_style_text_font(label, fontS(), 0);
    lv_obj_set_style_bg_color(label, COL_BG, 0);
    lv_obj_set_style_bg_opa(label, LV_OPA_80, 0);
    lv_obj_set_style_pad_all(label, 3, 0);
    return label;
  };
  rd_site = marker(COL_AMBER);
  rd_you = marker(COL_VALUE);
  rd_sitePin = marker(COL_AMBER);
  rd_youPin = marker(COL_VALUE);
  lv_label_set_text(rd_sitePin, "+");
  lv_label_set_text(rd_youPin, LV_SYMBOL_GPS);
  rd_alert = marker(COL_AMBER);
  lv_obj_align(rd_alert, LV_ALIGN_CENTER, 0, rd_r - 44);
  rd_empty = marker(COL_MUTED);
  lv_obj_align(rd_empty, LV_ALIGN_CENTER, 0, -38);
  lv_timer_create(rdAnimateScope, 40, nullptr);
}

void radarUpdate(const UiModel &m) {
  char buf[64];

  uiLocal(rd_title, "RADAR", "雷达", fontM());
  uiCopy(rd_city, m.city ? m.city : "?");
  if (m.utcNow) {
    snprintf(buf, sizeof(buf), "%02u:%02uZ", (unsigned)(m.utcNow / 3600 % 24),
             (unsigned)(m.utcNow / 60 % 60));
    uiCopy(rd_clock, buf, fontM());
  } else uiCopy(rd_clock, m.clock ? m.clock : "", fontM());
  for (int i = 0; i < 3; ++i) {
    if (i < m.wifiBars) lv_obj_clear_flag(rd_wifi[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(rd_wifi[i], LV_OBJ_FLAG_HIDDEN);
  }
  const Scene &s = *m.scene;
  const char *state = m.live ? uiLang("LIVE", "实时") : m.source == FlightSource::Demo ? uiLang("DEMO", "演示")
                    : m.source != FlightSource::None ? uiLang("STALE", "数据陈旧")
                    : s.count ? uiLang("CACHE", "缓存") : uiLang("NO DATA", "暂无数据");
  snprintf(buf, sizeof(buf), "%s / %d AC", state, s.orderCount);
  uiCopy(rd_count, buf);
  uiCopy(rd_empty, m.live ? uiLang("NO TARGETS IN RANGE", "范围内暂无航班") : m.source == FlightSource::None
                    ? uiLang("WAITING FOR ADS-B", "等待 ADS-B 数据") : uiLang("FEED STALE", "数据陈旧"));
  if (s.count || m.source == FlightSource::Demo) lv_obj_add_flag(rd_empty, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(rd_empty, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_text_color(rd_count, m.live || m.source == FlightSource::Demo ? RD_MINT : COL_AMBER, 0);
  uiRange(buf, sizeof(buf), s.rangeKm);
  uiCopy(rd_range, buf, fontM());
  const char *feed = m.source == FlightSource::AdsbLol ? "ADSB.LOL" :
                     m.source == FlightSource::AdsbFi ? "ADSB.FI" :
                     m.source == FlightSource::Demo ? "SAMPLE" : "ADS-B";
  if (!m.utcNow && m.wifiBars && m.source != FlightSource::Demo)
    snprintf(buf, sizeof(buf), "%s", uiLang("SYNC CLOCK", "校时中"));
  else if (m.snapshotAge >= 0 && m.snapshotAge < 3600)
    snprintf(buf, sizeof(buf), "%s / %.0fs", feed, m.snapshotAge);
  else snprintf(buf, sizeof(buf), "%s", feed);
  uiCopy(rd_feed, buf);
  for (int i = 0; i < RING_N; ++i) {
    snprintf(buf, sizeof(buf), "%.1f", uiDistanceValue(s.rangeKm) * (i + 1) / RING_N);
    uiCopy(rd_ringLabel[i], buf);
    lv_point_t p = rdPolar(-0.71f, rd_r * (i + 1) / RING_N);
    lv_obj_align(rd_ringLabel[i], LV_ALIGN_CENTER, p.x, p.y);
  }

  // Decorative sweep has its own timer; network/model updates don't limit its motion.
  rd_phase = m.frameMs;
  rd_phaseTick = lv_tick_get();
  rdAnimateScope(nullptr);

  /* ADS-B targets */
  int n = s.count;
  if (n > MAX_BLIPS) n = MAX_BLIPS;

  for (int i = 0; i < MAX_BLIPS; i++) {
    if (i >= n) {
      lv_obj_add_flag(rd_blip[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    const Blip &b = s.blips[i];
    int course = b.heading >= 0 && b.heading <= 360 ? b.heading % 360 : -1;
    if (rd_courses[i] != course) { rd_courses[i] = course; lv_obj_invalidate(rd_blip[i]); }
    lv_obj_clear_flag(rd_blip[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(rd_blip[i], b.x - rd_q / 2, b.y - rd_q / 2);
    rdSetColor(rd_blip[i], &b == m.approach.flight ? COL_AMBER :
               (m.live || m.source == FlightSource::Demo ? altColor(b.altFt) : COL_MUTED));
  }

  // Give the selected target first choice of label position, then the nearest targets.
  const Blip *tagged[3] = {};
  int tags = 0;
  if (m.focus) tagged[tags++] = m.focus;
  for (int i = 0; i < s.orderCount && tags < 3; ++i) {
    const Blip *b = &s.blips[s.order[i]];
    if (b != m.focus) tagged[tags++] = b;
  }
  lv_area_t occupied[3];
  int occupiedCount = 0;
  for (int k = 0; k < 3; k++) {
    if (k >= tags) { lv_obj_add_flag(rd_tag[k], LV_OBJ_FLAG_HIDDEN); continue; }
    const Blip &b = *tagged[k];
    lv_obj_clear_flag(rd_tag[k], LV_OBJ_FLAG_HIDDEN);
    uiCopy(rd_tag[k], b.label ? b.label : "?");
    lv_obj_update_layout(rd_tag[k]);

    /* 贴边的目标：右侧放不下就翻到左侧，纵向夹在屏内（240×320 下原来会被裁掉） */
    int x = b.x + rd_q + 4;
    int tw = lv_obj_get_width(rd_tag[k]), th = lv_obj_get_height(rd_tag[k]);
    int sw = lv_obj_get_width(rd_screen), sh = lv_obj_get_height(rd_screen);
    if (x + tw > sw - 4) x = b.x - rd_q - 4 - tw;
    if (x < 4) x = 4;
    const int offsets[] = {0, -th - 3, th + 3};
    bool placed = false;
    for (int offset : offsets) {
      int y = LV_CLAMP(55, b.y - th / 2 + offset, sh - 57 - th);
      lv_area_t box = {x, y, x + tw + 2, y + th + 2};
      bool collision = false;
      for (int j = 0; j < occupiedCount; ++j) {
        const auto &o = occupied[j];
        if (box.x1 <= o.x2 && box.x2 >= o.x1 && box.y1 <= o.y2 && box.y2 >= o.y1)
          collision = true;
      }
      if (collision) continue;
      occupied[occupiedCount++] = box;
      lv_obj_set_pos(rd_tag[k], x, y);
      placed = true;
      break;
    }
    if (!placed) lv_obj_add_flag(rd_tag[k], LV_OBJ_FLAG_HIDDEN);
  }

  /* 选中框 */
  if (m.focus) {
    lv_obj_clear_flag(rd_sel, LV_OBJ_FLAG_HIDDEN);
    int d = rd_q * 3;
    lv_obj_set_pos(rd_sel, m.focus->x - d / 2, m.focus->y - d / 2);
  } else {
    lv_obj_add_flag(rd_sel, LV_OBJ_FLAG_HIDDEN);
  }
  snprintf(buf, sizeof(buf), "%s", m.stationCode ? m.stationCode : m.own.known ?
           (m.own.viaIp ? "~YOU" : "YOU") : "CENTER");
  lv_color_t siteColor = m.stationCode || !m.own.known ? COL_AMBER : COL_VALUE;
  lv_obj_set_style_text_color(rd_site, siteColor, 0);
  lv_obj_set_style_text_color(rd_sitePin, siteColor, 0);
  uiCopy(rd_site, buf);
  lv_obj_update_layout(rd_sitePin);
  lv_obj_set_pos(rd_sitePin, s.cx - lv_obj_get_width(rd_sitePin) / 2,
                 s.cy - lv_obj_get_height(rd_sitePin) / 2);
  lv_obj_set_pos(rd_site, s.cx + 9, s.cy + 8);
  if (m.own.known && m.stationCode) {
    float east, north;
    geoOffsetKm(m.own.lat, m.own.lon, m.stationLat, m.stationLon, &east, &north);
    float distance = hypotf(east, north);
    bool off = distance > s.rangeKm;
    float px = off ? (s.radiusPx - 15) / distance : s.radiusPx / s.rangeKm;
    int x = s.cx + (int)lroundf(east * px), y = s.cy - (int)lroundf(north * px);
    uiCopy(rd_you, off ? "YOU OFF" : m.own.viaIp ? "~YOU" : "YOU");
    bool nearCenter = abs(x - s.cx) < 13 && abs(y - s.cy) < 13;
    if (nearCenter) lv_obj_add_flag(rd_youPin, LV_OBJ_FLAG_HIDDEN);
    else {
      lv_obj_clear_flag(rd_youPin, LV_OBJ_FLAG_HIDDEN);
      lv_obj_update_layout(rd_youPin);
      lv_obj_set_pos(rd_youPin, x - lv_obj_get_width(rd_youPin) / 2,
                     y - lv_obj_get_height(rd_youPin) / 2);
    }
    lv_obj_update_layout(rd_you);
    x = LV_CLAMP(4, x + 9,
                 lv_obj_get_width(rd_screen) - lv_obj_get_width(rd_you) - 4);
    lv_obj_set_pos(rd_you, x, LV_CLAMP(28, y - 21, lv_obj_get_height(rd_screen) - 46));
    lv_obj_clear_flag(rd_you, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(rd_you, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(rd_youPin, LV_OBJ_FLAG_HIDDEN);
  }
  if (m.approach.flight) {
    const Approach &a = m.approach;
    const char *side = fabsf(a.north) >= fabsf(a.east) ? (a.north >= 0 ? "N" : "S")
                                                       : (a.east >= 0 ? "E" : "W");
    snprintf(buf, sizeof(buf), "%s%s  ~%dmin / %.1f %s %s",
             lv_obj_get_width(rd_screen) >= 360 ? "APPROACH  " : "",
             a.flight->label ? a.flight->label : "AC",
             (int)ceilf(a.seconds / 60), uiDistanceValue(a.distance), uiDistanceUnit(), side);
    uiCopy(rd_alert, buf);
    lv_obj_clear_flag(rd_alert, LV_OBJ_FLAG_HIDDEN);
  } else lv_obj_add_flag(rd_alert, LV_OBJ_FLAG_HIDDEN);
}

#endif /* RADAR01_PAGE_RADAR_H */

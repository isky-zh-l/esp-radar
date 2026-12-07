#ifndef RADAR01_PAGE_LIST_H
#define RADAR01_PAGE_LIST_H
/* ============================================================
   page_list.h —— 列表页（LVGL）
   ============================================================ */

#include <stdio.h>
#include <math.h>
#include "lvgl.h"
#include "language.h"
#include "ui/ui.h"
#include "ui/style.h"

#define LIST_MAX 8

static lv_obj_t *ls_screen;
static lv_obj_t *ls_row[LIST_MAX];
static lv_obj_t *ls_cs[LIST_MAX];
static lv_obj_t *ls_sub[LIST_MAX];
static lv_obj_t *ls_dist[LIST_MAX];
static lv_obj_t *ls_num[LIST_MAX];
static lv_obj_t *ls_head, *ls_count, *ls_hint, *ls_recent, *ls_empty, *ls_status, *ls_title;

static int ls_rowH, ls_top, ls_rows;
static int ls_first;
static int ls_subY;                      /* 副行（高度/地速）相对行顶的偏移 */
static const lv_font_t *ls_csFont;       /* 呼号字号：480 用 L，小屏降到 M */

void listCreate(lv_obj_t *parent) {
  ls_screen = lv_obj_create(parent);
  lv_obj_set_size(ls_screen, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(ls_screen, COL_BG, 0);
  lv_obj_set_style_bg_opa(ls_screen, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(ls_screen, 0, 0);
  lv_obj_set_style_pad_all(ls_screen, 0, 0);
  lv_obj_clear_flag(ls_screen, LV_OBJ_FLAG_SCROLLABLE);

  int w = lv_display_get_horizontal_resolution(lv_display_get_default());
  int h = lv_display_get_vertical_resolution(lv_display_get_default());
  int edge = uiCornerInset(16);

  /* 行高不能硬按 h/8 切：240×320 上 40 px 装不下 28 px 呼号 + 14 px 副行，
     会把两行糊在一起。这里按字体实际行高定尺寸，放不下就把呼号降一档。 */
  int lineS = lv_font_get_line_height(fontS());
  ls_csFont = fontL();
  int lineCS = lv_font_get_line_height(ls_csFont);
  if (h / 8 < lineCS + lineS + 4) {
    ls_csFont = fontM();
    lineCS = lv_font_get_line_height(ls_csFont);
  }
  ls_rowH = h / 8;
  if (w >= 360) ls_rowH = 56;
  if (ls_rowH < lineCS + lineS + 2) ls_rowH = lineCS + lineS + 2;
  ls_subY = lineCS - 4;

  ls_top  = w >= 360 ? 78 : h / 9;
  ls_rows = (h - ls_top - h / 8) / ls_rowH;
  if (ls_rows > LIST_MAX) ls_rows = LIST_MAX;
  if (ls_rows < 1) ls_rows = 1;

  ls_head = lv_label_create(ls_screen);
  lv_label_set_text(ls_head, "NEAREST");
  lv_obj_set_style_text_font(ls_head, fontS(), 0);
  lv_obj_set_style_text_color(ls_head, COL_LABEL, 0);
  lv_obj_set_pos(ls_head, edge, w >= 360 ? 38 : 12);
  if (w >= 360) {
    lv_obj_t *title = lv_label_create(ls_screen);
    ls_title = title;
    lv_label_set_text(title, "AIR TRAFFIC");
    lv_obj_set_style_text_font(title, fontL(), 0);
    lv_obj_set_style_text_color(title, COL_TEXT, 0);
    lv_obj_set_pos(title, edge, 7);
  }

  ls_count = lv_label_create(ls_screen);
  lv_obj_set_style_text_font(ls_count, fontS(), 0);
  lv_obj_set_style_text_color(ls_count, COL_MUTED, 0);
  lv_obj_align(ls_count, LV_ALIGN_TOP_RIGHT, -edge, 12);
  ls_status = lv_label_create(ls_screen);
  lv_obj_set_style_text_font(ls_status, fontS(), 0);
  lv_obj_set_style_text_color(ls_status, COL_MUTED, 0);
  lv_obj_align(ls_status, LV_ALIGN_TOP_RIGHT, -edge, w >= 360 ? 38 : 29);

  for (int i = 0; i < LIST_MAX; i++) {
    ls_row[i] = lv_obj_create(ls_screen);
    lv_obj_set_size(ls_row[i], w - 24, ls_rowH - 6);
    lv_obj_set_pos(ls_row[i], 12, ls_top + i * ls_rowH);
    lv_obj_set_style_radius(ls_row[i], 8, 0);
    lv_obj_set_style_bg_opa(ls_row[i], LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(ls_row[i], 0, 0);
    lv_obj_set_style_pad_all(ls_row[i], 0, 0);
    lv_obj_clear_flag(ls_row[i], LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ls_row[i], LV_OBJ_FLAG_HIDDEN);
    uiPressFeedback(ls_row[i]);

    ls_num[i] = lv_label_create(ls_row[i]);
    lv_obj_set_style_text_font(ls_num[i], fontS(), 0);
    lv_obj_set_pos(ls_num[i], 10, 6);

    ls_cs[i] = lv_label_create(ls_row[i]);
    lv_obj_set_style_text_font(ls_cs[i], ls_csFont, 0);
    lv_obj_set_pos(ls_cs[i], 34, 0);

    ls_sub[i] = lv_label_create(ls_row[i]);
    lv_obj_set_style_text_font(ls_sub[i], fontS(), 0);
    lv_obj_set_pos(ls_sub[i], 34, ls_subY);

    ls_dist[i] = lv_label_create(ls_row[i]);
    lv_obj_set_style_text_font(ls_dist[i], w >= 360 ? fontM() : fontS(), 0);
    lv_obj_align(ls_dist[i], LV_ALIGN_RIGHT_MID, -10, w >= 360 ? 6 : -5);
  }

  ls_hint = lv_label_create(ls_screen);
  lv_label_set_text(ls_hint, "SWIPE / TAP");
  lv_obj_set_style_text_font(ls_hint, fontS(), 0);
  lv_obj_set_style_text_color(ls_hint, COL_MUTED, 0);
  lv_obj_align(ls_hint, LV_ALIGN_BOTTOM_LEFT, edge, -10);
  ls_recent = lv_label_create(ls_screen);
  lv_obj_set_style_text_color(ls_recent, COL_VALUE, 0);
  lv_obj_align(ls_recent, LV_ALIGN_BOTTOM_RIGHT, -edge, -10);
  lv_obj_add_flag(ls_recent, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(ls_recent, 8);
  ls_empty = lv_label_create(ls_screen);
  lv_obj_set_style_text_color(ls_empty, COL_MUTED, 0);
  lv_obj_center(ls_empty);
}

void listUpdate(const UiModel &m) {
  char buf[48];
  const Scene &s = *m.scene;
  int n = s.orderCount;
  if (ls_title) uiLocal(ls_title, "AIR TRAFFIC", "空中交通", fontL());
  uiCopy(ls_head, m.recentMode ? uiLang("RECENTLY SEEN", "最近飞过") : uiLang("NEAREST", "附近航班"));
  uiCopy(ls_recent, m.recentMode ? uiLang(LV_SYMBOL_LEFT "  LIVE", LV_SYMBOL_LEFT "  实时") : uiLang("RECENT  " LV_SYMBOL_RIGHT, "最近飞过  " LV_SYMBOL_RIGHT));
  uiCopy(ls_empty, m.recentMode ? uiLang("NO RECENT TRACKS", "暂无历史航迹") : m.live ? uiLang("NO TARGETS IN RANGE", "范围内暂无航班")
                          : m.source == FlightSource::None && !s.count ? uiLang("NO DATA YET", "等待数据")
                          : uiLang("NO CURRENT TARGETS", "暂无航班"));
  if (n) lv_obj_add_flag(ls_empty, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(ls_empty, LV_OBJ_FLAG_HIDDEN);

  snprintf(buf, sizeof(buf), "%d AC", n);
  lv_label_set_text(ls_count, buf);
  if (lv_obj_get_width(ls_screen) < 360) {
    snprintf(buf, sizeof(buf), "%d / %s", n, uiDistanceUnit());
    lv_label_set_text(ls_count, buf);
    lv_obj_add_flag(ls_status, LV_OBJ_FLAG_HIDDEN);
  }
  snprintf(buf, sizeof(buf), "%s / %s", m.recentMode ? "RECORDED" : m.live ? "LIVE" :
           m.source == FlightSource::Demo ? "DEMO" : "STALE", m.recentMode ? "UTC" : uiDistanceUnit());
  uiCopy(ls_status, buf);
  lv_obj_set_style_text_color(ls_status, m.live ? COL_LABEL : COL_MUTED, 0);

  int rows = ls_rows;
  int top = 0;
  if (m.sel >= rows) top = m.sel - rows + 1;
  ls_first = top;

  for (int i = 0; i < LIST_MAX; i++) {
    int idx = top + i;
    if (i >= rows || idx >= n) {
      lv_obj_add_flag(ls_row[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_clear_flag(ls_row[i], LV_OBJ_FLAG_HIDDEN);

    const Blip &b = s.blips[s.order[idx]];
    bool sel = (idx == m.sel);

    /* 选中：极淡底色 + 左侧标记条，文字提亮（不整条荧光填充，省电也不刺眼） */
    lv_obj_set_style_bg_color(ls_row[i], sel ? lv_color_hex(0x153045) : COL_PANEL, 0);
    lv_obj_set_style_bg_opa(ls_row[i], LV_OPA_COVER, 0);
    lv_obj_set_style_outline_width(ls_row[i], 0, 0);

    lv_obj_set_style_border_side(ls_row[i], LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_width(ls_row[i], sel ? 4 : 0, 0);
    lv_obj_set_style_border_color(ls_row[i], COL_AMBER, 0);

    lv_color_t cMain = m.recentMode ? lv_color_hex(0xA5B9CF) : COL_TEXT;
    lv_color_t cSub  = sel ? COL_LABEL : COL_MUTED;
    lv_color_t cDist = sel ? COL_VALUE : COL_VALUE;

    snprintf(buf, sizeof(buf), "%d", idx + 1);
    lv_label_set_text(ls_num[i], buf);
    lv_obj_set_style_text_color(ls_num[i], cSub, 0);

    lv_label_set_text(ls_cs[i], b.label ? b.label : "????");
    lv_obj_set_style_text_color(ls_cs[i], cMain, 0);

    char alt[16], speed[12];
    if (b.telemetry && !b.telemetry->hasBaroAlt)
      snprintf(alt, sizeof(alt), "%s", b.telemetry->onGround ? "GND" : "--");
    else snprintf(alt, sizeof(alt), "%.0f %s", uiAltitudeValue(b.altFt), uiAltitudeUnit());
    if (b.telemetry && !b.telemetry->hasGroundSpeed) snprintf(speed, sizeof(speed), "--");
    else snprintf(speed, sizeof(speed), "%.0f %s", uiSpeedValue(b.gsKt), uiSpeedUnit());
    snprintf(buf, sizeof(buf), "%s  %s", alt, speed);
    const RecentFlight *r = m.recentRows ? m.recentRows[s.order[idx]] : nullptr;
    if (r) {
      uint32_t utc = r->fix.seenUtc;
      if (utc) snprintf(buf, sizeof(buf), "%02u:%02uZ / %s",
                        (unsigned)((utc / 3600) % 24), (unsigned)(utc / 60 % 60), alt);
      else snprintf(buf, sizeof(buf), "%um AGO  /  %s",
                    (unsigned)((m.frameMs - r->fix.seenMs) / 60000), alt);
    }
    lv_label_set_text(ls_sub[i], buf);
    lv_obj_set_style_text_color(ls_sub[i], cSub, 0);

    if (r) snprintf(buf, sizeof(buf), lv_obj_get_width(ls_screen) < 360 ? "%.1f %s" : "MIN %.1f %s",
                    uiDistanceValue(r->fix.nearest), uiDistanceUnit());
    else snprintf(buf, sizeof(buf), "%.1f %s", uiDistanceValue(b.distKm), uiDistanceUnit());
    lv_label_set_text(ls_dist[i], buf);
    lv_obj_set_style_text_color(ls_dist[i], cDist, 0);
  }
}

#endif /* RADAR01_PAGE_LIST_H */

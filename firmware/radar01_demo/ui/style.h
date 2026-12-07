#ifndef RADAR01_UI_STYLE_H
#define RADAR01_UI_STYLE_H
/* ============================================================
   style.h —— 三个页面共用的配色与尺寸
   ------------------------------------------------------------
   颜色全部按"分层"给：背景/网格一层、数据一层、强调一层，
   不再是单色点阵那种一绿到底。
   ============================================================ */

#include "lvgl.h"
#include "../aviation_units.h"
#include "units.h"

/* 背景层 */
#define COL_BG        lv_color_hex(0x02060D)
#define COL_PANEL     lv_color_hex(0x0B1725)
#define COL_GRID      lv_color_hex(0x254554)
#define COL_GRID_DIM  lv_color_hex(0x112A38)

/* 数据层 */
#define COL_TEXT      lv_color_hex(0xE8F4FF)
#define COL_LABEL     lv_color_hex(0x57E7B2)
#define COL_VALUE     lv_color_hex(0x69DFFF)
#define COL_MUTED     lv_color_hex(0x7A9BAE)

/* 强调层 */
#define COL_AMBER     lv_color_hex(0xFFB000)
#define COL_ALERT     lv_color_hex(0xFF4D4D)

/* State changes redraw just the control; no blurred full-screen layers. */
static inline void uiPressFeedback(lv_obj_t *obj) {
  static const lv_style_prop_t props[] = {LV_STYLE_BG_COLOR, LV_STYLE_OUTLINE_OPA, LV_STYLE_PROP_INV};
  static lv_style_transition_dsc_t transition;
  static bool ready;
  if (!ready) {
    lv_style_transition_dsc_init(&transition, props, lv_anim_path_ease_out, 110, 0, nullptr);
    ready = true;
  }
  lv_obj_set_style_transition(obj, &transition, 0);
  lv_obj_set_style_bg_color(obj, lv_color_hex(0x1B3B50), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_style_outline_color(obj, COL_VALUE, LV_STATE_PRESSED);
  lv_obj_set_style_outline_width(obj, 1, LV_STATE_PRESSED);
  lv_obj_set_style_outline_opa(obj, LV_OPA_60, LV_STATE_PRESSED);
}

/* 字体档位（按屏宽分档） */
static inline const lv_font_t *fontXL() { return &lv_font_montserrat_36; }
static inline const lv_font_t *fontL()  { return &lv_font_montserrat_28; }
static inline const lv_font_t *fontM()  { return &lv_font_montserrat_20; }
static inline const lv_font_t *fontS()  { return &lv_font_montserrat_14; }

static inline int uiCornerInset(int compactInset) {
  return lv_display_get_horizontal_resolution(lv_display_get_default()) >= 360 ? 42 : compactInset;
}

/* 高空冷、低空暖：按高度给轨迹上色 */
static inline lv_color_t altColor(int altFt) {
  if (altFt >= 30000) return lv_color_hex(0x38BDF8);   /* 高：冷蓝 */
  if (altFt >= 18000) return lv_color_hex(0x22D3A6);   /* 中：青绿 */
  if (altFt >= 8000)  return lv_color_hex(0xA3E635);   /* 低：黄绿 */
  return lv_color_hex(0xF59E0B);                        /* 更低：暖橙 */
}

#endif /* RADAR01_UI_STYLE_H */

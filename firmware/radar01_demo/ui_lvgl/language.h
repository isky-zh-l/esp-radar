#ifndef RADAR01_LANGUAGE_H
#define RADAR01_LANGUAGE_H

#include "../settings.h"
#include "../ui/style.h"
#include <string.h>

LV_FONT_DECLARE(radar_zh_16);
LV_FONT_DECLARE(radar_zh_24);

static inline const char *uiLang(const char *english, const char *chinese) {
  return g_settings.chinese ? chinese : english;
}

static inline void uiCopy(lv_obj_t *label, const char *text, const lv_font_t *latin = fontS()) {
  bool chinese = false;
  for (const unsigned char *c = (const unsigned char *)text; *c; ++c) {
    if (*c >= 0xE4 && *c <= 0xE9) { chinese = true; break; }
  }
  const lv_font_t *font = chinese ? (latin->line_height >= fontM()->line_height ? &radar_zh_24 : &radar_zh_16) : latin;
  if (lv_obj_get_style_text_font(label, 0) != font) lv_obj_set_style_text_font(label, font, 0);
  if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

static inline void uiLocal(lv_obj_t *label, const char *english, const char *chinese,
                           const lv_font_t *latin = fontS()) {
  uiCopy(label, uiLang(english, chinese), latin);
}

#endif

#ifndef RADAR01_LCD_H
#define RADAR01_LCD_H
/* ============================================================
   lcd.h —— 驱动层入口（只负责把像素送上屏）
   ------------------------------------------------------------
   两种面板二选一，由 config.h 的 LCD_PANEL_CO5300 决定：
     0 = ILI9341（SPI，240×320，Wokwi 仿真用）
     1 = CO5300 （QSPI，480×480，真机 AMOLED）
   上层（lv_port / 四个页面）只认这三个函数：
     lcdInit() / lcdSetWindow() / lcdPushPixels()
   ============================================================ */

#include <Arduino.h>

#ifndef LCD_PANEL_CO5300
#define LCD_PANEL_CO5300 0
#endif

#if LCD_PANEL_CO5300
#include "lcd_co5300.h"
#else
#include "lcd_ili9341.h"
#endif

#endif /* RADAR01_LCD_H */

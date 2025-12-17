
#include <stdio.h>
#include "sl_sleeptimer.h"
#include "sl_board_control.h"
#include "em_assert.h"
#include "glib.h"
#include "dmd.h"
#include "app_lcd.h"
#include "kunt.h"
#ifndef LCD_MAX_LINES
#define LCD_MAX_LINES 11
#endif

/*******************************************************************************
 ***************************  LOCAL VARIABLES   ********************************
 ******************************************************************************/

//  DISPLAY_MAIN = 0, // giao diện tổng quan cảm biến
//  DISPLAY_MPU6050,  // màn hình cảm biến MPU6050
//  DISPLAY_AHT20,    // màn hình cảm biến AHT20
//  DISPLAY_MAX30102, // màn hình cảm biến MAX30102

static GLIB_Context_t glibContext;
static int currentLine = 0;
static sl_sleeptimer_timer_handle_t lcd_timer;
static volatile bool update_display = false;
volatile DisplayMode_t display_mode = DISPLAY_MAIN;

/*******************************************************************************
 ***************************  LOCAL FUNCTIONS   ********************************
 ******************************************************************************/

static void lcd_tick_cb(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void)handle;
  (void)data;

  update_display = true;
}

static void display_screen(void)
{
  GLIB_clear(&glibContext);
  currentLine = 1;

  GLIB_drawStringOnLine(&glibContext, "PROJECT FINAL", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  currentLine++;

//  GLIB_drawStringOnLine(&glibContext, "SENSOR MPU6050", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  GLIB_drawStringOnLine(&glibContext, "SENSOR AHT20", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
//  GLIB_drawStringOnLine(&glibContext, "SENSOR MAX30102", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);

  currentLine += 1;
  GLIB_drawStringOnLine(&glibContext, "GROUP: 1", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  GLIB_drawStringOnLine(&glibContext, "MSSV : 22200173", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  GLIB_drawStringOnLine(&glibContext, "MSSV : 22200111", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  GLIB_drawStringOnLine(&glibContext, "MSSV : 22200101", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  GLIB_drawStringOnLine(&glibContext, "MSSV : 22200164", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);

  DMD_updateDisplay();
}

static void display_MPU6050(void)
{
  char line[32];
  GLIB_clear(&glibContext);
  currentLine = 2;

  GLIB_drawStringOnLine(&glibContext, "SENSOR MPU6050", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  currentLine++;

  /*  fix cung de test */
  float accX = 0.12f, accY = -0.03f, accZ = 1.00f; // gia toc (g)
  float gyroX = 0.5f, gyroY = -0.2f, gyroZ = 0.0f; // van toc goc (deg/s)

  snprintf(line, sizeof(line), "Acceleration X: %.2f g", accX);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  snprintf(line, sizeof(line), "Acceleration Y: %.2f g", accY);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  snprintf(line, sizeof(line), "Acceleration Z: %.2f g", accZ);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  currentLine++;

  snprintf(line, sizeof(line), "Gyroscope X: %.1f d/s", gyroX);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  snprintf(line, sizeof(line), "Gyroscope Y: %.1f d/s", gyroY);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  snprintf(line, sizeof(line), "Gyroscope Z: %.1f d/s", gyroZ);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  currentLine += 2;

  DMD_updateDisplay();
}

static void display_AHT20(void)
{
  char line[32];
  GLIB_clear(&glibContext);
  currentLine = 2;

  GLIB_drawStringOnLine(&glibContext, "SENSOR AHT20", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  currentLine++;

  // Get data from kunt module
  AHT20_Data_t data = kunt_get_aht20_data();

  snprintf(line, sizeof(line), "Temperature: %.1f C", data.temperature);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  snprintf(line, sizeof(line), "Humidity: %.1f %%", data.humidity);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  snprintf(line, sizeof(line), "Period: %lu ms", (unsigned long)app_get_sensor_period());
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  currentLine += 2;
  if (data.is_valid) {
    GLIB_drawStringOnLine(&glibContext, "Status: OK", currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);
  } else {
    GLIB_drawStringOnLine(&glibContext, "Status: NO DATA", currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);
  }

  DMD_updateDisplay();
}
static void display_MAX30102(void)
{
  char line[32];
  GLIB_clear(&glibContext);
  currentLine = 2;

  GLIB_drawStringOnLine(&glibContext, "SENSOR MAX30102", currentLine++, GLIB_ALIGN_CENTER, 0, 0, true);
  currentLine++;

  uint8_t heart_rate = 74;
  float spo2 = 98.2f;

  snprintf(line, sizeof(line), "Heart rate: %d bpm", heart_rate);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  snprintf(line, sizeof(line), "SpO2: %.1f %%", spo2);
  GLIB_drawStringOnLine(&glibContext, line, currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  currentLine += 2;
  GLIB_drawStringOnLine(&glibContext, "Status: OK", currentLine++, GLIB_ALIGN_LEFT, 5, 0, true);

  DMD_updateDisplay();
}

static void display_update(void)
{
  switch (display_mode)
  {
  case DISPLAY_MAIN:
    display_screen();
    break;

  case DISPLAY_MPU6050:
    display_MPU6050();
    break;

  case DISPLAY_AHT20:
    display_AHT20();
    break;

  case DISPLAY_MAX30102:
    display_MAX30102();
    break;

  default:
    display_screen();
    break;
  }
}

void memlcd_app_init(void)
{
  uint32_t status;

  /* Enable the memory lcd */
  status = sl_board_enable_display();
  EFM_ASSERT(status == SL_STATUS_OK);

  /* Initialize the DMD support for memory lcd display */
  status = DMD_init(0);
  EFM_ASSERT(status == DMD_OK);

  /* Initialize the glib context */
  status = GLIB_contextInit(&glibContext);
  EFM_ASSERT(status == GLIB_OK);

  glibContext.backgroundColor = White;
  glibContext.foregroundColor = Black;

  /* Clear LCD */
  GLIB_clear(&glibContext);
  GLIB_setFont(&glibContext, (GLIB_Font_t *)&GLIB_FontNarrow6x8);

  display_screen();

  status = sl_sleeptimer_start_periodic_timer_ms(&lcd_timer, 1000, lcd_tick_cb, NULL, 0, 0);
  EFM_ASSERT(status == SL_STATUS_OK);
}

void memlcd_app_process_action(void)
{
  if (update_display)
  {
    update_display = false;
    display_update();
  }
}

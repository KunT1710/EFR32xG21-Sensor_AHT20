/*
 * lcd_app.h
 *
 *  Created on: Nov 4, 2024
 *      Author: Phat_Dang
 */

#ifndef APP_LCD_H_
#define APP_LCD_H_
typedef enum
{
  DISPLAY_MAIN = 0, // giao diện tổng quan cảm biến
  DISPLAY_MPU6050,  // màn hình cảm biến MPU6050
  DISPLAY_AHT20,    // màn hình cảm biến AHT20
  DISPLAY_MAX30102, // màn hình cảm biến MAX30102
} DisplayMode_t;

extern volatile DisplayMode_t display_mode;

void memlcd_app_init(void);

void display(int);

void memlcd_app_process_action(void);


#endif /* APP_LCD_H_ */

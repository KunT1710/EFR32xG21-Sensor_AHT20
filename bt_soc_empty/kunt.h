/*
 * kunt.h
 *
 *  Created on: Nov 25, 2025
 *      Author: KunT
 */

#ifndef KUNT_H_
#define KUNT_H_

#include <stdint.h>
#include <stdbool.h>
#include "app_lcd.h" 

typedef struct {
  float temperature;
  float humidity;
  bool is_valid;
} AHT20_Data_t;

#define BSP_GPIO_LEDS 
#define BSP_GPIO_LED0_PORT        gpioPortD 
#define BSP_GPIO_LED0_PIN         2 
#define BSP_GPIO_LED1_PORT        gpioPortD 
#define BSP_GPIO_LED1_PIN         3 
#define BSP_GPIO_PB0_PORT         gpioPortB 
#define BSP_GPIO_PB0_PIN          0 
#define BSP_GPIO_PB1_PORT         gpioPortB 
#define BSP_GPIO_PB1_PIN          1 

void initLED_BUTTON();
void kunt_init(void);
void kunt_process_action(void);
void kunt_switch_to_screen(DisplayMode_t mode);
AHT20_Data_t kunt_get_aht20_data(void);

#endif /* KUNT_H_ */

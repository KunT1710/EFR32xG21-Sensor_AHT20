/*
 * kunt.c
 *
 *  Created on: Nov 25, 2025
 *      Author: KunT
 */

#include <driver_aht20.h>
#include "kunt.h"
#include "app_lcd.h"
#include "sl_sleeptimer.h"
#include "sl_i2cspm_instances.h"
#include <stdio.h>
#include "em_gpio.h"
#include "em_chip.h"
#include "em_cmu.h"
#include "em_usart.h"
#include "sl_power_manager.h"

static AHT20_Data_t current_aht20_data = {0};
static sl_sleeptimer_timer_handle_t sensor_timer;
static volatile bool read_sensor_flag = false;
//static DisplayMode_t display_mode = DISPLAY_MAIN;

static aht20_handle_t aht20_handle;

/*
 * 2 func help get back drive aht20 is I2C inited success.
 * because: I2C pre-initialized when chip EFR32xG21 power up, before func main(..) run.
 *
 * */
static uint8_t aht20_glue_iic_init(void)
{
  return 0;
}

static uint8_t aht20_glue_iic_deinit(void)
{
  return 0;
}

static uint8_t aht20_glue_iic_read(uint8_t addr, uint8_t *buf, uint16_t len)
{
  I2C_TransferSeq_TypeDef seq;
  seq.addr = addr;
  seq.flags = I2C_FLAG_READ;
  seq.buf[0].data = buf;
  seq.buf[0].len = len;
  seq.buf[1].data = NULL;
  seq.buf[1].len = 0;

  I2C_TransferReturn_TypeDef ret = I2CSPM_Transfer(sl_i2cspm_sensor, &seq);

  if (ret != i2cTransferDone) {
    return 1; // Error
  }
  return 0; // Success
}

static uint8_t aht20_glue_iic_write(uint8_t addr, uint8_t *buf, uint16_t len)
{
  I2C_TransferSeq_TypeDef seq;
  seq.addr = addr;
  seq.flags = I2C_FLAG_WRITE;
  seq.buf[0].data = buf;
  seq.buf[0].len = len;
  seq.buf[1].data = NULL;
  seq.buf[1].len = 0;

  I2C_TransferReturn_TypeDef ret = I2CSPM_Transfer(sl_i2cspm_sensor, &seq);

  if (ret != i2cTransferDone) {
    return 1; // Error
  }
  return 0; // Success
}

static void aht20_glue_delay_ms(uint32_t ms)
{
  sl_sleeptimer_delay_millisecond(ms);
}

static void aht20_glue_debug_print(const char *const fmt, ...)
{
  (void)fmt;
}
static void sensor_timer_cb(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void)handle;
  (void)data;
  read_sensor_flag = true;
}

void initLED_BUTTON()
{
  // Enable GPIO clock 
CMU_ClockEnable(cmuClock_GPIO, true); 
// Configure PB0 and PB1 as input with glitch filter enabled 
GPIO_PinModeSet(BSP_GPIO_PB0_PORT, BSP_GPIO_PB0_PIN, gpioModeInputPullFilter, 1); 
GPIO_PinModeSet(BSP_GPIO_PB1_PORT, BSP_GPIO_PB1_PIN, gpioModeInputPullFilter, 1); 
// Configure LED0 and LED1 as output
// GPIO_PinModeSet(BSP_GPIO_LED0_PORT, BSP_GPIO_LED0_PIN, gpioModePushPull, 0);
// GPIO_PinModeSet(BSP_GPIO_LED1_PORT, BSP_GPIO_LED1_PIN, gpioModePushPull, 0);
    // Enable IRQ for even numbered GPIO pins 
    NVIC_EnableIRQ(GPIO_EVEN_IRQn); 
    // Enable IRQ for odd numbered GPIO pins 
    NVIC_EnableIRQ(GPIO_ODD_IRQn); 
    // Enable falling-edge interrupts for PB pins 
    GPIO_ExtIntConfig(BSP_GPIO_PB0_PORT, BSP_GPIO_PB0_PIN,BSP_GPIO_PB0_PIN, 0, 1, true); 
    GPIO_ExtIntConfig(BSP_GPIO_PB1_PORT, BSP_GPIO_PB1_PIN, BSP_GPIO_PB1_PIN, 0, 1, true); 
}
void kunt_init(void)
{
  // Initialize LCD module
  memlcd_app_init();
  initLED_BUTTON();
  // Set default screen to MAIN
  kunt_switch_to_screen(DISPLAY_MAIN);

  // Initialize sensor data
  current_aht20_data.temperature = 0.0f;
  current_aht20_data.humidity = 0.0f;
  current_aht20_data.is_valid = false;

  // Initialize AHT20 Driver
  // Link the AHT20 handle structure to the driver
  DRIVER_AHT20_LINK_INIT(&aht20_handle, aht20_handle_t);
  // Link the I2C initialization function to the driver
  DRIVER_AHT20_LINK_IIC_INIT(&aht20_handle, aht20_glue_iic_init);
  // Link the I2C deinitialization function to the driver
  DRIVER_AHT20_LINK_IIC_DEINIT(&aht20_handle, aht20_glue_iic_deinit);
  // Link the I2C read command function to the driver
  DRIVER_AHT20_LINK_IIC_READ_CMD(&aht20_handle, aht20_glue_iic_read);
  // Link the I2C write command function to the driver
  DRIVER_AHT20_LINK_IIC_WRITE_CMD(&aht20_handle, aht20_glue_iic_write);
  // Link the millisecond delay function to the driver
  DRIVER_AHT20_LINK_DELAY_MS(&aht20_handle, aht20_glue_delay_ms);
  // Link the debug print function to the driver
  DRIVER_AHT20_LINK_DEBUG_PRINT(&aht20_handle, aht20_glue_debug_print);

  // Init AHT20 hardware
  if (aht20_init(&aht20_handle) != 0) {
    // Initialization failed
    current_aht20_data.is_valid = false;
  }

  // Start a periodic timer to read sensor every 1 second
  sl_sleeptimer_start_periodic_timer_ms(&sensor_timer, 1000, sensor_timer_cb, NULL, 0, 0);

  sl_power_manager_add_em_requirement(SL_POWER_MANAGER_EM1);
}
void GPIO_EVEN_IRQHandler(void) 
{ 
  uint32_t flags = GPIO_IntGet();
  GPIO_IntClear(flags);

  if (flags & (1 << BSP_GPIO_PB0_PIN)) {
    GPIO_PinOutSet(BSP_GPIO_LED0_PORT, BSP_GPIO_LED0_PIN);
    GPIO_PinOutClear(BSP_GPIO_LED1_PORT, BSP_GPIO_LED1_PIN);
    kunt_switch_to_screen(DISPLAY_MAIN);
  }
}

void GPIO_ODD_IRQHandler(void)
{ 
  uint32_t flags = GPIO_IntGet();
  GPIO_IntClear(flags);

  if (flags & (1 << BSP_GPIO_PB1_PIN)) {
    GPIO_PinOutSet(BSP_GPIO_LED1_PORT, BSP_GPIO_LED1_PIN);
    GPIO_PinOutClear(BSP_GPIO_LED0_PORT, BSP_GPIO_LED0_PIN);
    kunt_switch_to_screen(DISPLAY_AHT20);
  }
}

void kunt_process_action(void)
{
  // Handle LCD updates
  memlcd_app_process_action();

  // Handle Sensor updates
  if (read_sensor_flag) {
    read_sensor_flag = false;
    
    uint32_t temp_raw, hum_raw;
    float temp_s;
    uint8_t hum_s;

    if (aht20_read_temperature_humidity(&aht20_handle, &temp_raw, &temp_s, &hum_raw, &hum_s) == 0) {
      current_aht20_data.temperature = temp_s;
      current_aht20_data.humidity = (float)hum_s;
      current_aht20_data.is_valid = true;
    } else {
      // current_aht20_data.is_valid = false; 
    }
  }
}

void kunt_switch_to_screen(DisplayMode_t mode)
{
  display_mode = mode;
}

AHT20_Data_t kunt_get_aht20_data(void)
{
  return current_aht20_data;
}

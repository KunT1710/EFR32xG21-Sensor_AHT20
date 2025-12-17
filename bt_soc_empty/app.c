/***************************************************************************//**
 * @file
 * @brief Core application logic.
 *******************************************************************************
 * # License
 * <b>Copyright 2020 Silicon Laboratories Inc. www.silabs.com</b>
 *******************************************************************************
 *
 * SPDX-License-Identifier: Zlib
 *
 * The licensor of this software is Silicon Laboratories Inc.
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 *
 ******************************************************************************/
#include "em_common.h"
#include "app_assert.h"
#include "sl_bluetooth.h"
#include "app.h"
#include "kunt.h"
#include "sl_sleeptimer.h"
#include "uart_comm.h"
#include <stdio.h>
#include <string.h>

#define DEVICE_ID "GROUP_1"

// The advertising set handle allocated from Bluetooth stack.
static uint8_t advertising_set_handle = 0xff;
static sl_sleeptimer_timer_handle_t ble_update_timer;
static volatile bool need_ble_update = false;

// Configuration status variables
static uint32_t current_sensor_period_ms = 1000;
static uint32_t current_ble_interval_ms = 1000;

// Forward declarations
static bool handle_set_period(uint32_t period_ms);
static bool handle_set_ble(uint32_t interval_ms);
static void handle_get_status(void);
static void handle_reset(void);

/**
 * @brief Periodic timer callback function for BLE and UART updates
 */
static void ble_timer_callback(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void)handle;
  (void)data;
  need_ble_update = true;
}

/**
 * @brief Update periodic timer with new period
 */
static void update_periodic_timer(uint32_t period_ms)
{
  sl_sleeptimer_stop_timer(&ble_update_timer);
  sl_sleeptimer_start_periodic_timer_ms(&ble_update_timer,
                                        period_ms,
                                        ble_timer_callback,
                                        NULL,
                                        0,
                                        0);
  current_sensor_period_ms = period_ms;
}

/**
 * @brief Convert decimal value to BCD (Binary Coded Decimal)
 * Example: 25 -> 0x25
 */
static uint8_t decimal_to_bcd(uint8_t val)
{
  return ((val / 10) << 4) | (val % 10);
}

/**
 * @brief Convert sensor data to custom format
 *
 * Format: AA AA [T_int] [T_dec] BB BB [H_int] [H_dec]
 * Example: 25.50 C, 60.00 % -> AA AA 25 50 BB BB 60 00
 * (Values encoded as BCD so Hex viewer shows decimal numbers)
 *
 * @param[in] temp Temperature
 * @param[in] humi Humidity
 * @param[out] buf Output buffer (must be at least 8 bytes)
 */
static void convert_sensor_data_to_custom_payload(float temp, float humi, uint8_t *buf)
{
  // 1. Temperature Header
  buf[0] = 0xAA;
  buf[1] = 0xAA;

  // 2. Temperature Value (BCD)
  uint8_t t_int = (uint8_t)temp;
  uint8_t t_frac = (uint8_t)((temp - (float)t_int) * 100.0f);

  // Cap at 99 to fit in BCD (2 digits)
  if (t_int > 99) t_int = 99;
  if (t_frac > 99) t_frac = 99;

  buf[2] = decimal_to_bcd(t_int);
  buf[3] = decimal_to_bcd(t_frac);

  // 3. Humidity Header
  buf[4] = 0xBB;
  buf[5] = 0xBB;

  // 4. Humidity Value (BCD)
  uint8_t h_int = (uint8_t)humi;
  uint8_t h_frac = (uint8_t)((humi - (float)h_int) * 100.0f);

  // Cap at 99
  if (h_int > 99) h_int = 99;
  if (h_frac > 99) h_frac = 99;

  buf[6] = decimal_to_bcd(h_int);
  buf[7] = decimal_to_bcd(h_frac);
}

/**
 * @brief Update BLE advertisement packet with sensor data
 * Adapted from dooann project logic.
 */
static void perform_measurement_and_broadcast(void)
{
  sl_status_t sc;

  // Get latest sensor data from kunt module
  AHT20_Data_t sensor_data = kunt_get_aht20_data();

  // 1. Update BLE Advertisement
  uint8_t device_id_len = strlen(DEVICE_ID);

  // Advertisement packet: [Len][Type][Value...]
  uint8_t adv_data[31]; // BLE advertisement max 31 bytes
  uint8_t idx = 0;

  // Flags
  adv_data[idx++] = 0x02;  // Length
  adv_data[idx++] = 0x01;  // Type: Flags
  adv_data[idx++] = 0x06;  // Value: General Discoverable + BR/EDR not supported

  // Manufacturer Data (Type 0xFF)
  // Format: CoID (2) + Custom Data (8) = 10 bytes
  // Total Length = 1 (Type) + 10 = 11
  adv_data[idx++] = 0x0B;  // Length
  adv_data[idx++] = 0xFF;  // Type: Manufacturer Data
  adv_data[idx++] = 0xFF;  // Company ID low byte
  adv_data[idx++] = 0x02;  // Company ID high byte

  // Custom Data Payload
  uint8_t custom_payload[8];
  convert_sensor_data_to_custom_payload(sensor_data.temperature, sensor_data.humidity, custom_payload);

  memcpy(&adv_data[idx], custom_payload, 8);
  idx += 8;

  // Local Name (Type 0x09) - DEVICE_ID
  if (idx + device_id_len + 2 <= 31) {
      adv_data[idx++] = device_id_len + 1;  // Length (data + type)
      adv_data[idx++] = 0x09;                // Type: Complete Local Name
      memcpy(&adv_data[idx], DEVICE_ID, device_id_len);
      idx += device_id_len;
  }

  // Update advertisement data
  sc = sl_bt_legacy_advertiser_set_data(advertising_set_handle,
                                        sl_bt_advertiser_advertising_data_packet,
                                        idx,
                                        adv_data);
  (void)sc;

  // 2. Send Data via UART
  uart_comm_send_sensor_data(sensor_data.temperature, sensor_data.humidity, DEVICE_ID);
}

// -----------------------------------------------------------------------------
// UART Command Callbacks
// -----------------------------------------------------------------------------

static bool handle_set_period(uint32_t period_ms)
{
  if (period_ms < 500 || period_ms > 10000) {
    return false;
  }
  update_periodic_timer(period_ms);
  return true;
}

static bool handle_set_ble(uint32_t interval_ms)
{
  if (interval_ms < 20 || interval_ms > 10240) {
    return false;
  }

  uint16_t ble_units = (uint16_t)((interval_ms * 8) / 5); // ms * 1.6

  if (ble_units < 20) ble_units = 20;

  sl_status_t sc = sl_bt_advertiser_set_timing(advertising_set_handle,
                                                ble_units,
                                                ble_units,
                                                0, 0);

  if (sc == SL_STATUS_OK) {
    current_ble_interval_ms = interval_ms;
    return true;
  }
  return false;
}

static void handle_get_status(void)
{
  AHT20_Data_t data = kunt_get_aht20_data();
  char response[128];
  snprintf(response, sizeof(response),
           "STATUS:DeviceID=%s,Period=%lu,BLE=%lu,Temp=%.2f,Humi=%.2f",
           DEVICE_ID,
           (unsigned long)current_sensor_period_ms,
           (unsigned long)current_ble_interval_ms,
           data.temperature,
           data.humidity);
  uart_comm_send_response(response);
}

static void handle_reset(void)
{
  handle_set_period(1000); // Default 1s
  handle_set_ble(1000);    // Default 1s
  uart_comm_send_response("RESET:OK");
}

uint32_t app_get_sensor_period(void)
{
  return current_sensor_period_ms;
}


/**************************************************************************//**
 * Application Init.
 *****************************************************************************/
SL_WEAK void app_init(void)
{
  /////////////////////////////////////////////////////////////////////////////
  // Put your additional application init code here!                         //
  // This is called once during start-up.                                    //
  /////////////////////////////////////////////////////////////////////////////
   kunt_init();

   // Initialize UART
   uart_comm_init();

   // Register UART callbacks
   uart_comm_register_set_period_callback(handle_set_period);
   uart_comm_register_set_ble_callback(handle_set_ble);
   uart_comm_register_get_status_callback(handle_get_status);
   uart_comm_register_reset_callback(handle_reset);

   // Start periodic timer for BLE + UART updates (every 1 second default)
   sl_sleeptimer_start_periodic_timer_ms(&ble_update_timer,
                                         current_sensor_period_ms,
                                         ble_timer_callback,
                                         NULL,
                                         0,
                                         0);
}

/**************************************************************************//**
 * Application Process Action.
 *****************************************************************************/
SL_WEAK void app_process_action(void)
{
  /////////////////////////////////////////////////////////////////////////////
  // Put your additional application code here!                              //
  // This is called infinitely.                                              //
  // Do not call blocking functions from here!                               //
  /////////////////////////////////////////////////////////////////////////////
   kunt_process_action();

   // Check UART for incoming commands
   uart_comm_process_received_data();

   // Handle Periodic Updates
   if (need_ble_update) {
       need_ble_update = false;
       perform_measurement_and_broadcast();
   }
}

/**************************************************************************//**
 * Bluetooth stack event handler.
 * This overrides the dummy weak implementation.
 *
 * @param[in] evt Event coming from the Bluetooth stack.
 *****************************************************************************/
void sl_bt_on_event(sl_bt_msg_t *evt)
{
  sl_status_t sc;

  switch (SL_BT_MSG_ID(evt->header)) {
    // -------------------------------
    // This event indicates the device has started and the radio is ready.
    // Do not call any stack command before receiving this boot event!
    case sl_bt_evt_system_boot_id:
      // Create an advertising set.
      sc = sl_bt_advertiser_create_set(&advertising_set_handle);
      app_assert_status(sc);

      // Configure advertising timing (1s interval: 1600 * 0.625ms = 1000ms)
      sc = sl_bt_advertiser_set_timing(
        advertising_set_handle,
        1600, // min. adv. interval
        1600, // max. adv. interval
        0,   // adv. duration
        0);  // max. num. adv. events
      app_assert_status(sc);

      // Start advertising
      sc = sl_bt_legacy_advertiser_start(advertising_set_handle,
                                         sl_bt_advertiser_connectable_scannable);
      app_assert_status(sc);
      break;

    // -------------------------------
    // This event indicates that a new connection was opened.
    case sl_bt_evt_connection_opened_id:
      break;

    // -------------------------------
    // This event indicates that a connection was closed.
    case sl_bt_evt_connection_closed_id:
      // Restart advertising after client has disconnected.
      sc = sl_bt_legacy_advertiser_start(advertising_set_handle,
                                         sl_bt_advertiser_connectable_scannable);
      app_assert_status(sc);
      break;

    ///////////////////////////////////////////////////////////////////////////
    // Add additional event handlers here as your application requires!      //
    ///////////////////////////////////////////////////////////////////////////

    // -------------------------------
    // Default event handler.
    default:
      break;
  }
}

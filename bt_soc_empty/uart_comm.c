/***************************************************************************//**
 * @file uart_comm.c
 * @brief UART Communication Module - Implementation
 * 
 * Implementation of UART communication functions.
 ******************************************************************************/

#include "uart_comm.h"
#include "app.h"               // BSP pins, UART_BAUDRATE, DEVICE_ID
#include "sensor_protocol.h"   // SensorPacket, calculate_checksum

#include "sl_iostream.h"
#include "sl_iostream_init_usart_instances.h" // For sl_iostream_vcom_handle
#include "string.h"            // memset, strncpy, strcmp, strchr, strlen
#include "stdio.h"             // snprintf
#include <stdbool.h>
#include <stdlib.h>            // strtol

// UART command buffer size
#define UART_CMD_BUFFER_SIZE 128

// Command reception buffer
static char uart_cmd_buffer[UART_CMD_BUFFER_SIZE];
static volatile uint32_t uart_cmd_index = 0;
static volatile bool uart_cmd_ready = false;

// Command callbacks
typedef bool (*uart_comm_callback_t)(uint32_t value);
static uart_comm_callback_t set_period_callback = NULL;
static uart_comm_callback_t set_ble_callback = NULL;
static void (*get_status_callback)(void) = NULL;
static void (*reset_callback)(void) = NULL;

// UART command buffer size





/**************************************************************************//**
 * @brief Send string response via UART
 *****************************************************************************/
static void send_response(const char *response)
{
  if (sl_iostream_vcom_handle == NULL) return;
  
  sl_iostream_write(sl_iostream_vcom_handle, response, strlen(response));
  sl_iostream_write(sl_iostream_vcom_handle, "\n", 1);
}

/**************************************************************************//**
 * @brief Parse and execute command
 *****************************************************************************/
static void parse_command(const char *cmd)
{
  // Remove trailing newline/carriage return
  char cmd_copy[UART_CMD_BUFFER_SIZE];
  strncpy(cmd_copy, cmd, sizeof(cmd_copy) - 1);
  cmd_copy[sizeof(cmd_copy) - 1] = '\0';
  
  // Remove trailing whitespace
  size_t len = strlen(cmd_copy);
  while (len > 0 && (cmd_copy[len-1] == '\n' || cmd_copy[len-1] == '\r' || cmd_copy[len-1] == ' ')) {
    cmd_copy[len-1] = '\0';
    len--;
  }
  
  if (len == 0) return;
  
  // Parse command: "COMMAND,VALUE" or "COMMAND"
  char *comma = strchr(cmd_copy, ',');
  
  if (comma != NULL) {
    // Command with parameter
    *comma = '\0';
    char *cmd_name = cmd_copy;
    char *value_str = comma + 1;
    uint32_t value = (uint32_t)strtol(value_str, NULL, 10);
    
    if (strcmp(cmd_name, "SET_PERIOD") == 0) {
      if (set_period_callback != NULL) {
        if (set_period_callback(value)) {
          char response[64];
          snprintf(response, sizeof(response), "OK:SET_PERIOD,%lu", (unsigned long)value);
          send_response(response);
        } else {
          send_response("ERROR:SET_PERIOD:Invalid value");
        }
      } else {
        send_response("ERROR:SET_PERIOD:Callback not registered");
      }
    }
    else if (strcmp(cmd_name, "SET_BLE") == 0) {
      if (set_ble_callback != NULL) {
        if (set_ble_callback(value)) {
          char response[64];
          snprintf(response, sizeof(response), "OK:SET_BLE,%lu", (unsigned long)value);
          send_response(response);
        } else {
          send_response("ERROR:SET_BLE:Invalid value");
        }
      } else {
        send_response("ERROR:SET_BLE:Callback not registered");
      }
    }
    else {
      char response[64];
      snprintf(response, sizeof(response), "ERROR:Unknown command:%s", cmd_name);
      send_response(response);
    }
  } else {
    // Command without parameter
    if (strcmp(cmd_copy, "GET_STATUS") == 0) {
      if (get_status_callback != NULL) {
        get_status_callback();
      } else {
        send_response("ERROR:GET_STATUS:Callback not registered");
      }
    }
    else if (strcmp(cmd_copy, "RESET") == 0) {
      if (reset_callback != NULL) {
        send_response("OK:RESET");
        reset_callback();
      } else {
        send_response("ERROR:RESET:Callback not registered");
      }
    }
    else {
      char response[64];
      snprintf(response, sizeof(response), "ERROR:Unknown command:%s", cmd_copy);
      send_response(response);
    }
  }
}

/**************************************************************************//**
 * @brief Process received byte from UART
 *****************************************************************************/
static void process_rx_byte(uint8_t byte)
{
  // Check for end of command (newline or carriage return)
  if (byte == '\r' || byte == '\n' || uart_cmd_index >= (UART_CMD_BUFFER_SIZE - 1)) {
    // Command complete
    if (uart_cmd_index > 0) {
      uart_cmd_buffer[uart_cmd_index] = '\0';
      uart_cmd_ready = true;
      uart_cmd_index = 0;
    }
  } else {
    // Add byte to buffer
    if (uart_cmd_index < (UART_CMD_BUFFER_SIZE - 1)) {
      uart_cmd_buffer[uart_cmd_index++] = (char)byte;
    }
  }
}


/**************************************************************************//**
 * @brief Initialize UART communication
 *****************************************************************************/
void uart_comm_init(void)
{
  // Initialization is handled by the system (sl_iostream_init_instances)
  // We just initialize our buffer management
  uart_cmd_index = 0;
  uart_cmd_ready = false;
}

/**************************************************************************//**
 * @brief Send sensor data packet via UART
 *****************************************************************************/
void uart_comm_send_sensor_data(float temperature, float humidity, const char *device_id)
{
  SensorPacket packet;
  
  // Initialize packet
  memset(&packet, 0, sizeof(SensorPacket));
  
  // Fill packet data
  packet.magic_start = PACKET_MAGIC_START;
  strncpy(packet.device_id, device_id, sizeof(packet.device_id) - 1);
  packet.device_id[sizeof(packet.device_id) - 1] = '\0'; // Ensure null-terminated
  packet.temperature = temperature;
  packet.humidity = humidity;
  packet.checksum = calculate_checksum(&packet);
  packet.magic_end = PACKET_MAGIC_END;
  
  // Send packet via UART using IOStream
  if (sl_iostream_vcom_handle != NULL) {
      sl_iostream_write(sl_iostream_vcom_handle, &packet, sizeof(SensorPacket));
  }
}

/**************************************************************************//**
 * @brief Check if UART data is available
 *****************************************************************************/
bool uart_comm_data_available(void)
{
  return uart_cmd_ready;
}

/**************************************************************************//**
 * @brief Process received UART data
 *****************************************************************************/
void uart_comm_process_received_data(void)
{
  // Poll RX buffer
  // Poll RX buffer from IOStream
  if (sl_iostream_vcom_handle == NULL) return;

  uint8_t byte;
  size_t bytes_read;
  // Read all available bytes
  while (sl_iostream_read(sl_iostream_vcom_handle, &byte, 1, &bytes_read) == SL_STATUS_OK && bytes_read > 0) {
      process_rx_byte(byte);
  }

  if (uart_cmd_ready) {
    uart_cmd_ready = false;
    parse_command(uart_cmd_buffer);
  }
}

/**************************************************************************//**
 * @brief Register callback for SET_PERIOD command
 *****************************************************************************/
void uart_comm_register_set_period_callback(bool (*callback)(uint32_t))
{
  set_period_callback = callback;
}

/**************************************************************************//**
 * @brief Register callback for SET_BLE command
 *****************************************************************************/
void uart_comm_register_set_ble_callback(bool (*callback)(uint32_t))
{
  set_ble_callback = callback;
}

/**************************************************************************//**
 * @brief Register callback for GET_STATUS command
 *****************************************************************************/
void uart_comm_register_get_status_callback(void (*callback)(void))
{
  get_status_callback = callback;
}

/**************************************************************************//**
 * @brief Register callback for RESET command
 *****************************************************************************/
void uart_comm_register_reset_callback(void (*callback)(void))
{
  reset_callback = callback;
}

/**************************************************************************//**
 * @brief Send status response to PC
 *****************************************************************************/
void uart_comm_send_response(const char *response)
{
  send_response(response);
}

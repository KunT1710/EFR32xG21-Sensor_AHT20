/***************************************************************************//**
 * @file uart_comm.h
 * @brief UART Communication Module
 * 
 * This module provides functions for UART communication between EFR32 and PC.
 * Handles initialization, packet transmission, and configuration.
 * 
 * @author Team 1
 * @date November 30, 2025
 * 
 * Features:
 * - UART initialization (GPIO and USART0)
 * - Sensor packet transmission
 * - Future: Command reception and configuration
 ******************************************************************************/

#ifndef UART_COMM_H
#define UART_COMM_H

#include <stdint.h>
#include <stdbool.h>

/**************************************************************************//**
 * @brief Initialize UART communication
 * 
 * Initializes GPIO pins and USART0 for UART communication with PC.
 * Configures baudrate, data bits, parity, and stop bits.
 * 
 * @note Must be called once at system startup
 * @note Configuration: 115200 baud, 8N1, no flow control
 *****************************************************************************/
void uart_comm_init(void);

/**************************************************************************//**
 * @brief Send sensor data packet via UART
 * 
 * Constructs and transmits a binary sensor packet containing:
 * - Magic start bytes (validation)
 * - Device ID
 * - Temperature (32-bit float)
 * - Humidity (32-bit float)
 * - Checksum (XOR)
 * - Magic end bytes (validation)
 * 
 * @param[in] temperature Temperature value in Celsius
 * @param[in] humidity Humidity value in percentage
 * @param[in] device_id Device identifier string
 * 
 * @note Packet format defined in sensor_protocol.h
 * @note Total packet size: 34 bytes
 *****************************************************************************/
void uart_comm_send_sensor_data(float temperature, float humidity, const char *device_id);

/**************************************************************************//**
 * @brief Check if UART data is available
 * 
 * @return true if data is available, false otherwise
 * 
 * @note Future: Used for receiving configuration commands from PC
 *****************************************************************************/
bool uart_comm_data_available(void);

/**************************************************************************//**
 * @brief Process received UART data
 * 
 * Processes incoming UART commands from PC.
 * 
 * @note Parses commands like "SET_PERIOD,2000\n"
 *****************************************************************************/
void uart_comm_process_received_data(void);

/**************************************************************************//**
 * @brief Register callback for SET_PERIOD command
 * 
 * @param[in] callback Function to call when SET_PERIOD command is received
 *                     Returns true if successful, false if invalid value
 *****************************************************************************/
void uart_comm_register_set_period_callback(bool (*callback)(uint32_t));

/**************************************************************************//**
 * @brief Register callback for SET_BLE command
 * 
 * @param[in] callback Function to call when SET_BLE command is received
 *                     Returns true if successful, false if invalid value
 *****************************************************************************/
void uart_comm_register_set_ble_callback(bool (*callback)(uint32_t));

/**************************************************************************//**
 * @brief Register callback for GET_STATUS command
 * 
 * @param[in] callback Function to call when GET_STATUS command is received
 *****************************************************************************/
void uart_comm_register_get_status_callback(void (*callback)(void));

/**************************************************************************//**
 * @brief Register callback for RESET command
 * 
 * @param[in] callback Function to call when RESET command is received
 *****************************************************************************/
void uart_comm_register_reset_callback(void (*callback)(void));

/**************************************************************************//**
 * @brief Send status response to PC
 * 
 * Sends a text response back to PC (for status/acknowledgment)
 * 
 * @param[in] response Response string to send
 *****************************************************************************/
void uart_comm_send_response(const char *response);

#endif // UART_COMM_H

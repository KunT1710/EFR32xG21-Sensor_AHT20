#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <conio.h>  // For _kbhit() and _getch()
#include <ctype.h>  // For toupper()
#include <stdlib.h> // For exit()

#define PACKET_MAGIC_START 0xAA55
#define PACKET_MAGIC_END 0x55AA

// Configuration commands
#define CMD_SET_PERIOD "SET_PERIOD"
#define CMD_SET_BLE_INTERVAL "SET_BLE"
#define CMD_GET_STATUS "GET_STATUS"
#define CMD_RESET "RESET"

#pragma pack(push, 1)
typedef struct
{
    uint16_t magic_start;
    char device_id[20];
    float temperature;
    float humidity;
    uint16_t checksum;
    uint16_t magic_end;
} SensorPacket;
#pragma pack(pop)

// Global state
static HANDLE g_uart = NULL;
static int g_packet_count = 0;
static int g_sensor_period_ms = 2000; // Default 2 seconds
static int g_ble_interval_ms = 1000;  // Default 1 second

uint16_t calculate_checksum(const SensorPacket *packet)
{
    uint16_t checksum = 0;
    const uint8_t *data = (const uint8_t *)packet;

    for (size_t i = 0; i < sizeof(SensorPacket) - 4; i++)
        checksum ^= data[i];

    return checksum;
}

int validate_packet(const SensorPacket *packet)
{
    if (packet->magic_start != PACKET_MAGIC_START)
        return 0;
    if (packet->magic_end != PACKET_MAGIC_END)
        return 0;
    if (packet->checksum != calculate_checksum(packet))
        return 0;
    return 1;
}

HANDLE uart_init(const char *com_port)
{
    HANDLE hSerial = CreateFileA(
        com_port, GENERIC_READ | GENERIC_WRITE, 0,
        NULL, OPEN_EXISTING, 0, NULL);

    if (hSerial == INVALID_HANDLE_VALUE)
    {
        printf("Cannot open COM port!\n");
        return NULL;
    }

    DCB dcb = {0};
    dcb.DCBlength = sizeof(dcb);
    GetCommState(hSerial, &dcb);
    dcb.BaudRate = CBR_115200;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    SetCommState(hSerial, &dcb);

    // Set non-blocking read timeout (50ms)
    COMMTIMEOUTS t = {50, 0, 0, 0, 0};
    SetCommTimeouts(hSerial, &t);

    return hSerial;
}

void uart_send_command(HANDLE hSerial, const char *cmd)
{
    DWORD written;
    char buffer[256];
    snprintf(buffer, sizeof(buffer), "%s\n", cmd);
    WriteFile(hSerial, buffer, strlen(buffer), &written, NULL);
    printf("[SENT] %s\n", buffer);
}

int uart_receive_packet(HANDLE hSerial, SensorPacket *pkt)
{
    DWORD read_bytes = 0;
    uint8_t buffer[sizeof(SensorPacket)];

    // Non-blocking read (returns immediately if no data)
    if (!ReadFile(hSerial, buffer, sizeof(buffer), &read_bytes, NULL))
    {
        DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING && error != ERROR_SUCCESS)
            return 0;
    }

    if (read_bytes != sizeof(SensorPacket))
        return 0;

    memcpy(pkt, buffer, sizeof(SensorPacket));

    return validate_packet(pkt);
}

void uart_receive_response(HANDLE hSerial)
{
    static char response_buffer[256] = {0};
    static size_t response_index = 0;
    DWORD read_bytes = 0;
    char byte;
    DWORD errors;
    COMSTAT status;

    // Check if data is available
    ClearCommError(hSerial, &errors, &status);
    if (status.cbInQue == 0)
    {
        // No data, but check if we have a pending response (waiting for newline)
        if (response_index > 0)
        {
            // We're in the middle of reading a response, but no more data
            // This shouldn't happen often, but reset if it does
            response_index = 0;
        }
        return;
    }

    // Check if this looks like a binary packet by checking queue size
    // Binary packets are exactly sizeof(SensorPacket) bytes
    // Text responses are usually much shorter
    // If queue has exactly packet size, it's likely a binary packet - skip
    if (status.cbInQue >= sizeof(SensorPacket))
    {
        // Likely a binary packet, don't read as text
        return;
    }

    // Read one byte to check if it's text or binary
    if (!ReadFile(hSerial, &byte, 1, &read_bytes, NULL) || read_bytes == 0)
        return;

    // Check if it's start of binary packet (magic byte 0xAA)
    if (byte == 0xAA)
    {
        // This is start of binary packet - we've consumed the first byte!
        // We can't unread it, so the packet will be corrupted
        // Better: don't call this function when expecting packets
        // For now, just return and hope the packet receiver can recover
        return;
    }

    // It's text data, add to buffer
    if (response_index < sizeof(response_buffer) - 1)
    {
        response_buffer[response_index++] = byte;
    }

    // Check for complete line
    if (byte == '\n' || byte == '\r')
    {
        if (response_index > 0)
        {
            response_buffer[response_index] = '\0';

            // Check if it's a text response
            if (strncmp(response_buffer, "OK:", 3) == 0 ||
                strncmp(response_buffer, "ERROR:", 6) == 0 ||
                strncmp(response_buffer, "STATUS:", 7) == 0 ||
                strncmp(response_buffer, "RESET:", 6) == 0)
            {
                // Remove trailing newline/carriage return
                size_t len = strlen(response_buffer);
                while (len > 0 && (response_buffer[len - 1] == '\n' ||
                                   response_buffer[len - 1] == '\r'))
                {
                    response_buffer[--len] = '\0';
                }

                printf("[DEVICE] %s\n", response_buffer);
                if (strncmp(response_buffer, "RESET:", 6) == 0)
                {
                    // Device acknowledged reset — reset local PC-side state as well
                    g_packet_count = 0;
                    g_sensor_period_ms = 2000; // match program default
                    g_ble_interval_ms = 1000;  // match program default
                    printf("[LOCAL] Reset local packet count and periods to defaults\n");
                }
            }

            response_index = 0;
        }
        return;
    }

    // Continue reading the rest of the line (if any)
    // But limit to avoid reading too much
    int max_read = 10; // Read at most 10 more bytes
    while (max_read-- > 0 && ReadFile(hSerial, &byte, 1, &read_bytes, NULL) && read_bytes > 0)
    {
        if (byte == '\n' || byte == '\r')
        {
            if (response_index > 0)
            {
                response_buffer[response_index] = '\0';
                if (strncmp(response_buffer, "OK:", 3) == 0 ||
                    strncmp(response_buffer, "ERROR:", 6) == 0 ||
                    strncmp(response_buffer, "STATUS:", 7) == 0 ||
                    strncmp(response_buffer, "RESET:", 6) == 0)
                {
                    size_t len = strlen(response_buffer);
                    while (len > 0 && (response_buffer[len - 1] == '\n' ||
                                       response_buffer[len - 1] == '\r'))
                    {
                        response_buffer[--len] = '\0';
                    }
                    printf("[DEVICE] %s\n", response_buffer);
                    if (strncmp(response_buffer, "RESET:", 6) == 0)
                    {
                        // Device acknowledged reset — reset local PC-side state as well
                        g_packet_count = 0;
                        g_sensor_period_ms = 2000; // match program default
                        g_ble_interval_ms = 1000;  // match program default
                        printf("[LOCAL] Reset local packet count and periods to defaults\n");
                    }
                }
                response_index = 0;
            }
            return;
        }

        if (response_index < sizeof(response_buffer) - 1)
        {
            response_buffer[response_index++] = byte;
        }
        else
        {
            response_index = 0;
            return;
        }
    }
}

void append_csv(SensorPacket *pkt)
{
    FILE *f = fopen("sensor_log.csv", "a");
    if (!f)
        return;

    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char time_str[26];
    strftime(time_str, 26, "%Y-%m-%d %H:%M:%S", tm_info);

    fprintf(f, "%s,%s,%.2f,%.2f\n",
            time_str, pkt->device_id, pkt->temperature, pkt->humidity);

    fclose(f);

    // Call Python script to save to MongoDB
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "python mongo_handler.py write \"%s\" %.2f %.2f",
             pkt->device_id, pkt->temperature, pkt->humidity);
    system(cmd);
}

void print_menu(void)
{
    system("cls"); // Clear screen
    printf("========================================\n");
    printf("   IoT Sensor Monitor - Configuration\n");
    printf("========================================\n");
    printf("\n");
    printf("Menu Options:\n");
    printf("  1 - Set Sensor Read Period (ms)\n");
    printf("  2 - Set BLE Advertisement Interval (ms)\n");
    printf("  3 - Get Device Status\n");
    printf("  4 - Reset Device\n");
    printf("  5 - View Current Settings\n");
    printf("  6 - Read last 5 records from DB\n");
    printf("  M - Show this menu\n");
    printf("  Q - Quit application\n");
    printf("\n");
    printf("========================================\n");
    printf("Receiving sensor data... (Press 'M' for menu, 'Q' to quit)\n");
    printf("========================================\n");
    printf("\n");
}

void print_status(void)
{
    printf("\n");
    printf("========================================\n");
    printf("Current Status:\n");
    printf("  Packets Received: %d\n", g_packet_count);
    printf("  Sensor Period: %d ms\n", g_sensor_period_ms);
    printf("  BLE Interval: %d ms\n", g_ble_interval_ms);
    printf("========================================\n");
    printf("\n");
}

void handle_menu_input(void)
{
    if (!_kbhit())
        return;

    char key = _getch();
    key = toupper(key);

    switch (key)
    {
    case '1':
    {
        printf("\nEnter sensor read period (ms, 500-10000): ");
        int period;
        if (scanf("%d", &period) == 1 && period >= 500 && period <= 10000)
        {
            g_sensor_period_ms = period;
            char cmd[64];
            snprintf(cmd, sizeof(cmd), "%s,%d", CMD_SET_PERIOD, period);
            uart_send_command(g_uart, cmd);
            printf("Sensor period set to %d ms\n", period);
        }
        else
        {
            printf("Invalid input! Period must be 500-10000 ms\n");
        }
        // Clear input buffer
        while (getchar() != '\n')
            ;
        break;
    }

    case '2':
    {
        printf("\nEnter BLE advertisement interval (ms, 20-10240): ");
        int interval;
        if (scanf("%d", &interval) == 1 && interval >= 20 && interval <= 10240)
        {
            g_ble_interval_ms = interval;
            char cmd[64];
            snprintf(cmd, sizeof(cmd), "%s,%d", CMD_SET_BLE_INTERVAL, interval);
            uart_send_command(g_uart, cmd);
            printf("BLE interval set to %d ms\n", interval);
        }
        else
        {
            printf("Invalid input! Interval must be 20-10240 ms\n");
        }
        // Clear input buffer
        while (getchar() != '\n')
            ;
        break;
    }

    case '3':
        uart_send_command(g_uart, CMD_GET_STATUS);
        printf("Status request sent to device\n");
        break;

    case '4':
        printf("\nAre you sure you want to reset? (Y/N): ");
        if (toupper(_getch()) == 'Y')
        {
            uart_send_command(g_uart, CMD_RESET);
            g_packet_count = 0;
            g_sensor_period_ms = 2000; // match program default
            g_ble_interval_ms = 1000;  // match program default
            printf("Reset command sent\n");
        }
        break;

    case '5':
        print_status();
        break;

    case '6':
        system("python mongo_handler.py read");
        printf("\n(Press 'M' to show menu again)\n");
        break;

    case 'M':
        print_menu();
        printf("(Menu refreshed - sensor data will continue below)\n\n");
        break;

    case 'Q':
        printf("\nExiting application...\n");
        exit(0);
        break;

    default:
        // Ignore other keys
        break;
    }
}

void print_sensor_data(SensorPacket *pkt)
{
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char time_str[20];
    strftime(time_str, 20, "%H:%M:%S", tm_info);

    // Print with formatting
    printf("[%s] Device: %-15s | Temp: %6.2f C | Humidity: %5.2f %% | Count: %d\n",
           time_str, pkt->device_id, pkt->temperature, pkt->humidity, ++g_packet_count);
}

int main()
{
    printf("=== IoT Sensor Monitor ===\n");
    printf("Initializing...\n");

    // Initialize UART (change COM port as needed)
    g_uart = uart_init("\\\\.\\COM7");
    if (!g_uart)
    {
        printf("Failed to open COM port! Please check:\n");
        printf("  1. COM port number (currently COM16)\n");
        printf("  2. Device is connected\n");
        printf("  3. No other application is using the port\n");
        printf("\nPress any key to exit...");
        _getch();
        return -1;
    }

    printf("COM port opened successfully!\n");

    // Create CSV file with header
    FILE *f = fopen("sensor_log.csv", "w");
    if (f)
    {
        fprintf(f, "Time,DeviceID,Temperature,Humidity\n");
        fclose(f);
        printf("CSV log file created: sensor_log.csv\n");
    }

    printf("\n");
    print_menu();

    // Main loop: handle both UART data and keyboard input
    while (1)
    {
        // Check for keyboard input (non-blocking)
        handle_menu_input();

        // Try to receive sensor packet (non-blocking)
        // Check for packets FIRST to avoid interference
        SensorPacket pkt;
        if (uart_receive_packet(g_uart, &pkt))
        {
            print_sensor_data(&pkt);
            append_csv(&pkt);
        }
        else
        {
            // Only check for text responses if no packet was received
            // This prevents interference with binary packet reception
            uart_receive_response(g_uart);
        }

        // Small delay to prevent CPU spinning
        Sleep(10);
    }

    CloseHandle(g_uart);
    return 0;
}

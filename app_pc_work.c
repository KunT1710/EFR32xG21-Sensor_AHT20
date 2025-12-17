#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#define PACKET_MAGIC_START 0xAA55
#define PACKET_MAGIC_END 0x55AA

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

    COMMTIMEOUTS t = {50, 0, 0, 0, 0};
    SetCommTimeouts(hSerial, &t);

    return hSerial;
}

void uart_send(HANDLE hSerial, const char *msg)
{
    DWORD written;
    WriteFile(hSerial, msg, strlen(msg), &written, NULL);
}

int uart_receive_packet(HANDLE hSerial, SensorPacket *pkt)
{
    DWORD read_bytes = 0;
    uint8_t buffer[sizeof(SensorPacket)];

    if (!ReadFile(hSerial, buffer, sizeof(buffer), &read_bytes, NULL))
        return 0;

    if (read_bytes != sizeof(SensorPacket))
        return 0;

    memcpy(pkt, buffer, sizeof(SensorPacket));

    return validate_packet(pkt);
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
}

int main()
{
    printf("=== PC APP START ===\n");

    // Mở COM xem EFR32 dùng COM nào
    HANDLE uart = uart_init("\\\\.\\COM16");
    if (!uart)
        return -1;

    // Tạo file CSV header nếu chưa có
    FILE *f = fopen("sensor_log.csv", "w");
    fprintf(f, "Time,DeviceID,Temperature,Humidity\n");
    fclose(f);

    while (1)
    {
        SensorPacket pkt;

        if (uart_receive_packet(uart, &pkt))
        {
            printf("RX: %s | %.2f C | %.2f %%\n",
                   pkt.device_id, pkt.temperature, pkt.humidity);

            append_csv(&pkt);
        }

        // Ví dụ gửi cấu hình cho EFR32
        // uart_send(uart, "SET_PERIOD,2000\n");
        Sleep(100);
    }

    return 0;
}

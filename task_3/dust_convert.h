/**
 * @file dust_convert.h
 * @brief Header file for Task 3 - AQI Data to Hex Packet Converter (dust_convert).
 *
 * Frame layout (16 bytes, little-endian):
 *   [0]      Start byte     : 0xAA (1 byte)
 *   [1]      Packet length  : 0x10 = 16 (1 byte)
 *   [2]      Sensor ID      : > 0 (1 byte)
 *   [3..6]   Unix timestamp : uint32_t seconds (4 bytes, little-endian)
 *   [7..10]  PM2.5 value    : IEEE 754 float (4 bytes, little-endian)
 *   [11..12] AQI            : uint16_t integer (2 bytes, little-endian)
 *   [13]     Pollution code : ASCII 'A'..'G' (1 byte)
 *   [14]     Checksum       : 8-bit two's complement of bytes [1..13] (1 byte)
 *   [15]     Stop byte      : 0xFF (1 byte)
 *
 * Course: EE3490E - Programming Techniques
 * Project: PM2.5 dust sensor simulation and data analysis
 */

#ifndef DUST_CONVERT_H
#define DUST_CONVERT_H

#include <stdint.h>
#include <time.h>

/* Maximum number of data lines processed per Section II.3 */
#define MAX_DATA_POINTS         10000

/* Packet framing constants */
#define PACKET_START_BYTE       0xAAU
#define PACKET_STOP_BYTE        0xFFU
#define PACKET_TOTAL_LENGTH     16U
#define CHECKSUM_START_INDEX    1
#define CHECKSUM_END_INDEX      13

/* Domain limits */
#define MAX_SENSOR_ID_BYTE      255
#define MIN_CONC_TABLE1         0.0
#define MAX_CONC_TABLE1         550.5
#define MIN_AQI_VALUE           0
#define MAX_AQI_VALUE           500
#define AQI_ROUNDING_TOLERANCE  1
#define NUM_AQI_LEVELS          7

/* Hash table size (power of two >= 2 * MAX_DATA_POINTS) */
#define DEDUP_HASH_CAPACITY     32768

/* Log file and buffer sizes */
#define LOG_FILENAME            "task3.log"
#define LINE_BUFFER_SIZE        1024
#define IO_BUFFER_SIZE          65536

/**
 * @brief Run-time error codes for Task 3 as specified in Section II.3.
 */
typedef enum
{
    CONV_OK = 0,
    CONV_ERR_FILE_NOT_FOUND = 1,
    CONV_ERR_INVALID_FORMAT = 2,
    CONV_ERR_INVALID_COMMAND = 3,
    CONV_ERR_DATA_MISSING = 4,
    CONV_ERR_DATA_DUPLICATED = 5,
    CONV_ERR_FILE_TOO_LARGE = 6,
    CONV_ERR_CANNOT_OVERRIDE = 7
} conv_error_t;

/**
 * @brief Validated Task 2.2 AQI row ready for binary packet encoding.
 */
typedef struct
{
    uint8_t id;
    uint32_t unix_timestamp;
    float pm25;
    uint16_t aqi;
    uint8_t pollution_code;
} aqi_packet_input_t;

/**
 * @brief Table 1 AQI breakpoint definition.
 */
typedef struct
{
    double c_low;
    double c_high;
    int aqi_low;
    int aqi_high;
    const char *pollution_level;
    char pollution_code;
} aqi_breakpoint_t;

/**
 * @brief Append a formatted error line to task3.log and standard error.
 */
void log_error (conv_error_t code, const char *fmt, ...);

/**
 * @brief Encode an aqi_packet_input_t record into a 16-byte protocol packet.
 */
void build_data_packet (const aqi_packet_input_t *input,
                        uint8_t packet[PACKET_TOTAL_LENGTH]);

/**
 * @brief Load, validate, and deduplicate up to 10,000 AQI CSV lines.
 */
conv_error_t load_aqi_csv (const char *csv_filename,
                           aqi_packet_input_t *out_items,
                           int *out_count);

/**
 * @brief Write all encoded 16-byte packets as uppercase hex lines to .dat file.
 */
conv_error_t write_hex_packets (const char *hex_filename,
                                const aqi_packet_input_t *items,
                                int count);

#endif /* DUST_CONVERT_H */

/**
 * @file dust_convert.c
 * @brief Implementation of Task 3 - AQI Data to Hex Packet Converter.
 *
 * Usage:
 *     dust_convert [data_filename.csv] [hex_filename.dat]
 *
 * Course: EE3490E - Programming Techniques
 * Project: PM2.5 dust sensor simulation and data analysis
 */

#include "dust_convert.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Table 1: Air Quality Index and Pollution Level definitions */
static const aqi_breakpoint_t AQI_TABLE[NUM_AQI_LEVELS] = {
    {   0.0,  12.0,   0,  50, "Good",                'A' },
    {  12.0,  35.5,  50, 100, "Moderate",            'B' },
    {  35.5,  55.5, 100, 150, "Slightly unhealthy",  'C' },
    {  55.5, 150.5, 150, 200, "Unhealthy",           'D' },
    { 150.5, 250.5, 200, 300, "Very unhealthy",      'E' },
    { 250.5, 350.5, 300, 400, "Hazardous",           'F' },
    { 350.5, 550.5, 400, 500, "Extremely hazardous", 'G' }
};

/**
 * @brief Hash table entry for O(1) duplicate (id, timestamp) detection.
 */
typedef struct
{
    int occupied;
    int id;
    uint32_t unix_timestamp;
} dedup_entry_t;

void
log_error (conv_error_t code, const char *fmt, ...)
{
    FILE *log_fp = NULL;
    va_list args;
    char detail[LINE_BUFFER_SIZE];

    if (code == CONV_OK || fmt == NULL)
    {
        return;
    }

    va_start (args, fmt);
    vsnprintf (detail, sizeof (detail), fmt, args);
    va_end (args);

    fprintf (stderr, "Error %02d: %s\n", (int) code, detail);

    log_fp = fopen (LOG_FILENAME, "a");
    if (log_fp != NULL)
    {
        fprintf (log_fp, "Error %02d: %s\n", (int) code, detail);
        fclose (log_fp);
    }
}

/**
 * @brief Trim leading and trailing whitespace/newline characters in-place.
 */
static char *
trim_whitespace (char *str)
{
    char *end = NULL;

    if (str == NULL)
    {
        return NULL;
    }

    while (*str == ' ' || *str == '\t' || *str == '\r' || *str == '\n')
    {
        ++str;
    }

    if (*str == '\0')
    {
        return str;
    }

    end = str + strlen (str) - 1;
    while (end > str
           && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n'))
    {
        *end = '\0';
        --end;
    }

    return str;
}

static int
is_leap_year (int year)
{
    return ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
}

static int
days_in_month (int year, int month)
{
    static const int month_days[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };

    if (month < 1 || month > 12)
    {
        return 0;
    }

    if (month == 2 && is_leap_year (year))
    {
        return 29;
    }

    return month_days[month - 1];
}

/**
 * @brief Parse "YYYY:MM:DD hh:mm:ss" strictly into a 32-bit Unix timestamp.
 */
static int
parse_unix_timestamp (const char *str, uint32_t *out_unix_ts)
{
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int i = 0;
    struct tm tm_val;
    time_t ts = 0;

    if (str == NULL || strlen (str) != 19)
    {
        return -1;
    }

    for (i = 0; i < 19; ++i)
    {
        if (i == 4 || i == 7 || i == 13 || i == 16)
        {
            if (str[i] != ':')
            {
                return -1;
            }
        }
        else if (i == 10)
        {
            if (str[i] != ' ')
            {
                return -1;
            }
        }
        else if (!isdigit ((unsigned char) str[i]))
        {
            return -1;
        }
    }

    year = (str[0] - '0') * 1000 + (str[1] - '0') * 100
           + (str[2] - '0') * 10 + (str[3] - '0');
    month = (str[5] - '0') * 10 + (str[6] - '0');
    day = (str[8] - '0') * 10 + (str[9] - '0');
    hour = (str[11] - '0') * 10 + (str[12] - '0');
    minute = (str[14] - '0') * 10 + (str[15] - '0');
    second = (str[17] - '0') * 10 + (str[18] - '0');

    if (year < 1970 || month < 1 || month > 12)
    {
        return -1;
    }
    if (day < 1 || day > days_in_month (year, month))
    {
        return -1;
    }
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59
        || second < 0 || second > 59)
    {
        return -1;
    }

    memset (&tm_val, 0, sizeof (tm_val));
    tm_val.tm_year = year - 1900;
    tm_val.tm_mon = month - 1;
    tm_val.tm_mday = day;
    tm_val.tm_hour = hour;
    tm_val.tm_min = minute;
    tm_val.tm_sec = second;
    tm_val.tm_isdst = -1;

    ts = mktime (&tm_val);
    if (ts == (time_t) -1 || ts < 0 || (uint64_t) ts > 0xFFFFFFFFULL)
    {
        return -1;
    }

    *out_unix_ts = (uint32_t) ts;
    return 0;
}

static int
parse_int_in_range (const char *str, int min_val, int max_val, int *out_val)
{
    char *end_ptr = NULL;
    long val = 0;

    if (str == NULL || str[0] == '\0')
    {
        return -1;
    }

    errno = 0;
    val = strtol (str, &end_ptr, 10);
    if (errno == ERANGE || end_ptr == str || *end_ptr != '\0')
    {
        return -1;
    }
    if (val < (long) min_val || val > (long) max_val)
    {
        return -1;
    }

    *out_val = (int) val;
    return 0;
}

static int
parse_double_strict (const char *str, double *out_val)
{
    char *end_ptr = NULL;
    double val = 0.0;

    if (str == NULL || str[0] == '\0')
    {
        return -1;
    }

    errno = 0;
    val = strtod (str, &end_ptr);
    if (errno == ERANGE || end_ptr == str || *end_ptr != '\0'
        || !isfinite (val))
    {
        return -1;
    }

    *out_val = val;
    return 0;
}

static int
split_csv_fields (char *line, char **fields, int max_fields)
{
    int count = 0;
    char *cursor = line;

    if (line == NULL || fields == NULL || max_fields <= 0)
    {
        return 0;
    }

    fields[count++] = cursor;
    while (*cursor != '\0')
    {
        if (*cursor == ',')
        {
            *cursor = '\0';
            if (count < max_fields)
            {
                fields[count] = cursor + 1;
            }
            ++count;
        }
        ++cursor;
    }

    return count;
}

/**
 * @brief Validate header line "id,time,value,aqi,pollution".
 */
static int
validate_task3_header (char *header_line)
{
    char *fields[6];
    char *clean = header_line;
    int num_fields = 0;

    if (clean == NULL)
    {
        return -1;
    }

    if ((unsigned char) clean[0] == 0xEF
        && (unsigned char) clean[1] == 0xBB
        && (unsigned char) clean[2] == 0xBF)
    {
        clean += 3;
    }

    num_fields = split_csv_fields (clean, fields, 6);
    if (num_fields != 5)
    {
        return -1;
    }

    if (strcmp (trim_whitespace (fields[0]), "id") != 0
        || strcmp (trim_whitespace (fields[1]), "time") != 0
        || strcmp (trim_whitespace (fields[2]), "value") != 0
        || strcmp (trim_whitespace (fields[3]), "aqi") != 0
        || strcmp (trim_whitespace (fields[4]), "pollution") != 0)
    {
        return -1;
    }

    return 0;
}

/**
 * @brief Verify that concentration, AQI, and pollution string match Table 1,
 *        and output the corresponding ASCII pollution code ('A'..'G').
 */
static int
validate_table1_consistency (double conc,
                             int aqi,
                             const char *pollution_str,
                             uint8_t *out_code)
{
    int idx = -1;
    int i = 0;
    double expected_raw = 0.0;
    int expected_aqi = 0;

    if (conc < MIN_CONC_TABLE1 || conc > MAX_CONC_TABLE1)
    {
        return -1;
    }
    if (aqi < MIN_AQI_VALUE || aqi > MAX_AQI_VALUE)
    {
        return -1;
    }
    if (pollution_str == NULL || pollution_str[0] == '\0')
    {
        return -1;
    }

    for (i = 0; i < NUM_AQI_LEVELS; ++i)
    {
        if (i < NUM_AQI_LEVELS - 1)
        {
            if (conc >= AQI_TABLE[i].c_low && conc < AQI_TABLE[i].c_high)
            {
                idx = i;
                break;
            }
        }
        else
        {
            if (conc >= AQI_TABLE[i].c_low && conc <= AQI_TABLE[i].c_high)
            {
                idx = i;
                break;
            }
        }
    }

    if (idx < 0)
    {
        return -1;
    }

    if (strcmp (pollution_str, AQI_TABLE[idx].pollution_level) != 0)
    {
        return -1;
    }

    expected_raw = (double) AQI_TABLE[idx].aqi_low
                   + ((double) (AQI_TABLE[idx].aqi_high - AQI_TABLE[idx].aqi_low)
                      / (AQI_TABLE[idx].c_high - AQI_TABLE[idx].c_low))
                     * (conc - AQI_TABLE[idx].c_low);
    expected_aqi = (int) floor (expected_raw + 0.5);

    if (abs (aqi - expected_aqi) > AQI_ROUNDING_TOLERANCE)
    {
        return -1;
    }

    *out_code = (uint8_t) AQI_TABLE[idx].pollution_code;
    return 0;
}

/**
 * @brief Return 1 if (id, unix_ts) was already seen, 0 if newly recorded.
 */
static int
dedup_is_duplicate (dedup_entry_t *table, int id, uint32_t unix_ts)
{
    uint64_t key = ((uint64_t) (uint32_t) id << 32) | (uint64_t) unix_ts;
    size_t idx = (size_t) ((key * 11400714819323198485ULL) >> 49)
                 & (DEDUP_HASH_CAPACITY - 1);

    while (table[idx].occupied)
    {
        if (table[idx].id == id && table[idx].unix_timestamp == unix_ts)
        {
            return 1;
        }
        idx = (idx + 1) & (DEDUP_HASH_CAPACITY - 1);
    }

    table[idx].occupied = 1;
    table[idx].id = id;
    table[idx].unix_timestamp = unix_ts;
    return 0;
}

void
build_data_packet (const aqi_packet_input_t *input,
                   uint8_t packet[PACKET_TOTAL_LENGTH])
{
    uint32_t float_bits = 0;
    uint32_t byte_sum = 0;
    int i = 0;

    /* Copy IEEE 754 single-precision float representation into uint32_t */
    memcpy (&float_bits, &input->pm25, sizeof (uint32_t));

    packet[0] = (uint8_t) PACKET_START_BYTE;
    packet[1] = (uint8_t) PACKET_TOTAL_LENGTH;
    packet[2] = input->id;

    /* Time: 4-byte unsigned Unix timestamp, little-endian */
    packet[3] = (uint8_t) (input->unix_timestamp & 0xFFU);
    packet[4] = (uint8_t) ((input->unix_timestamp >> 8) & 0xFFU);
    packet[5] = (uint8_t) ((input->unix_timestamp >> 16) & 0xFFU);
    packet[6] = (uint8_t) ((input->unix_timestamp >> 24) & 0xFFU);

    /* PM2.5: 4-byte IEEE 754 single-precision float, little-endian */
    packet[7] = (uint8_t) (float_bits & 0xFFU);
    packet[8] = (uint8_t) ((float_bits >> 8) & 0xFFU);
    packet[9] = (uint8_t) ((float_bits >> 16) & 0xFFU);
    packet[10] = (uint8_t) ((float_bits >> 24) & 0xFFU);

    /* AQI: 2-byte integer, little-endian */
    packet[11] = (uint8_t) (input->aqi & 0xFFU);
    packet[12] = (uint8_t) ((input->aqi >> 8) & 0xFFU);

    /* Pollution code: 1-byte ASCII ('A'..'G') */
    packet[13] = input->pollution_code;

    /* Checksum: 8-bit two's complement of bytes [1..13] */
    for (i = CHECKSUM_START_INDEX; i <= CHECKSUM_END_INDEX; ++i)
    {
        byte_sum += (uint32_t) packet[i];
    }
    packet[14] = (uint8_t) ((~(byte_sum & 0xFFU) + 1U) & 0xFFU);

    /* Stop byte */
    packet[15] = (uint8_t) PACKET_STOP_BYTE;
}

conv_error_t
load_aqi_csv (const char *csv_filename,
              aqi_packet_input_t *out_items,
              int *out_count)
{
    FILE *fp = NULL;
    dedup_entry_t *dedup_table = NULL;
    char line_buf[LINE_BUFFER_SIZE];
    int data_line_num = 0;
    int kept_count = 0;

    *out_count = 0;

    fp = fopen (csv_filename, "r");
    if (fp == NULL)
    {
        log_error (CONV_ERR_FILE_NOT_FOUND,
                   "input file not found or not accessible");
        return CONV_ERR_FILE_NOT_FOUND;
    }

    if (fgets (line_buf, sizeof (line_buf), fp) == NULL)
    {
        fclose (fp);
        log_error (CONV_ERR_INVALID_FORMAT, "invalid csv file format");
        return CONV_ERR_INVALID_FORMAT;
    }

    if (validate_task3_header (line_buf) != 0)
    {
        fclose (fp);
        log_error (CONV_ERR_INVALID_FORMAT, "invalid csv file format");
        return CONV_ERR_INVALID_FORMAT;
    }

    dedup_table = (dedup_entry_t *) calloc (DEDUP_HASH_CAPACITY,
                                            sizeof (dedup_entry_t));
    if (dedup_table == NULL)
    {
        fclose (fp);
        log_error (CONV_ERR_FILE_NOT_FOUND,
                   "input file not found or not accessible");
        return CONV_ERR_FILE_NOT_FOUND;
    }

    while (fgets (line_buf, sizeof (line_buf), fp) != NULL)
    {
        char *fields[6];
        char *f_id = NULL;
        char *f_time = NULL;
        char *f_val = NULL;
        char *f_aqi = NULL;
        char *f_pol = NULL;
        int num_fields = 0;
        int id = 0;
        uint32_t unix_ts = 0;
        double conc = 0.0;
        int aqi = 0;
        uint8_t pol_code = 0;

        line_buf[strcspn (line_buf, "\r\n")] = '\0';

        if (line_buf[0] == '\0' && feof (fp))
        {
            break;
        }

        ++data_line_num;

        if (data_line_num > MAX_DATA_POINTS)
        {
            log_error (CONV_ERR_FILE_TOO_LARGE, "input file is too large");
            break;
        }

        if (trim_whitespace (line_buf)[0] == '\0')
        {
            log_error (CONV_ERR_DATA_MISSING,
                       "data is missing at line %d", data_line_num);
            continue;
        }

        num_fields = split_csv_fields (line_buf, fields, 6);
        if (num_fields != 5)
        {
            free (dedup_table);
            fclose (fp);
            log_error (CONV_ERR_INVALID_FORMAT, "invalid csv file format");
            return CONV_ERR_INVALID_FORMAT;
        }

        f_id = trim_whitespace (fields[0]);
        f_time = trim_whitespace (fields[1]);
        f_val = trim_whitespace (fields[2]);
        f_aqi = trim_whitespace (fields[3]);
        f_pol = trim_whitespace (fields[4]);

        if (parse_int_in_range (f_id, 1, MAX_SENSOR_ID_BYTE, &id) != 0
            || parse_unix_timestamp (f_time, &unix_ts) != 0
            || parse_double_strict (f_val, &conc) != 0
            || parse_int_in_range (f_aqi, MIN_AQI_VALUE, MAX_AQI_VALUE, &aqi) != 0
            || validate_table1_consistency (conc, aqi, f_pol, &pol_code) != 0)
        {
            log_error (CONV_ERR_DATA_MISSING,
                       "data is missing at line %d", data_line_num);
            continue;
        }

        if (dedup_is_duplicate (dedup_table, id, unix_ts))
        {
            log_error (CONV_ERR_DATA_DUPLICATED,
                       "data is duplicated at line %d", data_line_num);
            continue;
        }

        out_items[kept_count].id = (uint8_t) id;
        out_items[kept_count].unix_timestamp = unix_ts;
        out_items[kept_count].pm25 = (float) conc;
        out_items[kept_count].aqi = (uint16_t) aqi;
        out_items[kept_count].pollution_code = pol_code;
        ++kept_count;
    }

    free (dedup_table);
    fclose (fp);

    *out_count = kept_count;
    return CONV_OK;
}

conv_error_t
write_hex_packets (const char *hex_filename,
                   const aqi_packet_input_t *items,
                   int count)
{
    static char io_buf[IO_BUFFER_SIZE];
    FILE *out_fp = NULL;
    int i = 0;

    out_fp = fopen (hex_filename, "w");
    if (out_fp == NULL)
    {
        log_error (CONV_ERR_CANNOT_OVERRIDE, "cannot override the hex file");
        return CONV_ERR_CANNOT_OVERRIDE;
    }

    setvbuf (out_fp, io_buf, _IOFBF, sizeof (io_buf));

    for (i = 0; i < count; ++i)
    {
        uint8_t pkt[PACKET_TOTAL_LENGTH];
        unsigned int b = 0;

        build_data_packet (&items[i], pkt);

        for (b = 0; b < PACKET_TOTAL_LENGTH; ++b)
        {
            if (fprintf (out_fp, (b + 1 < PACKET_TOTAL_LENGTH) ? "%02X " : "%02X\n",
                         (unsigned int) pkt[b]) < 0)
            {
                fclose (out_fp);
                log_error (CONV_ERR_CANNOT_OVERRIDE,
                           "cannot override the hex file");
                return CONV_ERR_CANNOT_OVERRIDE;
            }
        }
    }

    if (fclose (out_fp) != 0)
    {
        log_error (CONV_ERR_CANNOT_OVERRIDE, "cannot override the hex file");
        return CONV_ERR_CANNOT_OVERRIDE;
    }

    return CONV_OK;
}

int
main (int argc, char *argv[])
{
    aqi_packet_input_t *items = NULL;
    int count = 0;
    conv_error_t status = CONV_OK;

    if (argc != 3
        || argv[1][0] == '\0' || argv[2][0] == '\0'
        || argv[1][0] == '-'  || argv[2][0] == '-'
        || strcmp (argv[1], argv[2]) == 0)
    {
        log_error (CONV_ERR_INVALID_COMMAND, "invalid command");
        return (int) CONV_ERR_INVALID_COMMAND;
    }

    items = (aqi_packet_input_t *) malloc (MAX_DATA_POINTS
                                           * sizeof (aqi_packet_input_t));
    if (items == NULL)
    {
        log_error (CONV_ERR_FILE_NOT_FOUND,
                   "input file not found or not accessible");
        return (int) CONV_ERR_FILE_NOT_FOUND;
    }

    status = load_aqi_csv (argv[1], items, &count);
    if (status != CONV_OK)
    {
        free (items);
        return (int) status;
    }

    status = write_hex_packets (argv[2], items, count);
    free (items);

    return (status == CONV_OK) ? EXIT_SUCCESS : (int) status;
}

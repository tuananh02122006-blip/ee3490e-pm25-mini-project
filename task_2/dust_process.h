/**
 * @file dust_process.h
 * @brief Header file for Task 2 - PM2.5 Dust Sensor Data Processing (dust_process).
 *
 * Course: EE3490E - Programming Techniques
 * Project: PM2.5 dust sensor simulation and data analysis
 */

#ifndef DUST_PROCESS_H
#define DUST_PROCESS_H

#include <stddef.h>
#include <time.h>

/* Maximum number of data lines supported as specified in Task 2 */
#define MAX_DATA_POINTS         10000

/* Valid PM2.5 concentration range in monitored environment (ug/m^3) */
#define VALID_MIN_CONC          3.0
#define VALID_MAX_CONC          550.5

/* Number of AQI pollution categories in Table 1 */
#define NUM_AQI_LEVELS          7

/* Hash table capacity (power of two >= 2 * MAX_DATA_POINTS) */
#define DEDUP_HASH_CAPACITY     32768

/* Default input and required output CSV filenames */
#define DEFAULT_INPUT_CSV       "dust_sensor.csv"
#define OUTLIER_CSV_FILENAME    "dust_outlier.csv"
#define VALID_CSV_FILENAME      "dust_valid.csv"
#define AQI_CSV_FILENAME        "dust_aqi.csv"
#define SUMMARY_CSV_FILENAME    "dust_summary.csv"
#define STATS_CSV_FILENAME      "dust_statistics.csv"
#define LOG_FILENAME            "task2.log"

/* Buffer sizes */
#define LINE_BUFFER_SIZE        1024
#define TIMESTAMP_STR_SIZE      24
#define DURATION_STR_SIZE       32
#define IO_BUFFER_SIZE          65536

/**
 * @brief Run-time error codes for Task 2 (Section II.2 + output file error).
 */
typedef enum
{
    PROC_OK = 0,
    PROC_ERR_FILE_NOT_FOUND = 1,
    PROC_ERR_INVALID_FORMAT = 2,
    PROC_ERR_INVALID_COMMAND = 3,
    PROC_ERR_DATA_MISSING = 4,
    PROC_ERR_DATA_DUPLICATED = 5,
    PROC_ERR_FILE_TOO_LARGE = 6,
    PROC_ERR_OUTPUT_ACCESS = 7
} proc_error_t;

/**
 * @brief Single PM2.5 sensor measurement record.
 */
typedef struct
{
    int id;                             /* Positive sensor ID (> 0) */
    time_t timestamp;                   /* Local calendar time as Unix epoch */
    time_t hour_bucket;                 /* End-of-hour timestamp for Task 2.2 */
    char time_str[TIMESTAMP_STR_SIZE];  /* Canonical "YYYY:MM:DD hh:mm:ss" */
    double value;                       /* Measured PM2.5 concentration */
    int line_num;                       /* 1-based data line index in CSV */
} dust_record_t;

/**
 * @brief Hourly averaged PM2.5 and AQI record produced in Task 2.2.
 */
typedef struct
{
    int id;                             /* Sensor ID */
    time_t hour_bucket;                 /* Hourly summary timestamp */
    char time_str[TIMESTAMP_STR_SIZE];  /* Formatted hourly timestamp */
    double avg_value;                   /* Hourly average PM2.5 (1 decimal) */
    int aqi;                            /* Computed integer AQI (0..500) */
    int level_index;                    /* Index into Table 1 (0..6) */
} hourly_aqi_t;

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
 * @brief Append a formatted error line to task2.log and standard error.
 */
void log_error (proc_error_t code, const char *fmt, ...);

/**
 * @brief Load, validate, and deduplicate up to 10,000 sensor records from CSV.
 */
proc_error_t load_sensor_csv (const char *filename,
                              dust_record_t *records,
                              int *out_count,
                              time_t *out_min_ts,
                              time_t *out_max_ts);

/**
 * @brief Task 2.1: Partition records into dust_outlier.csv and dust_valid.csv.
 */
proc_error_t process_outliers_and_valid (const dust_record_t *all_records,
                                         int all_count,
                                         dust_record_t *valid_records,
                                         int *out_valid_count);

/**
 * @brief Task 2.2: Compute hourly averages, AQI, and write dust_aqi.csv.
 */
proc_error_t process_hourly_aqi (const dust_record_t *valid_records,
                                 int valid_count,
                                 hourly_aqi_t *hourly_out,
                                 int *out_hourly_count);

/**
 * @brief Task 2.3: Compute max, min, mean, median per sensor and write
 *        dust_summary.csv.
 */
proc_error_t process_summary (const dust_record_t *valid_records,
                              int valid_count,
                              time_t sim_min_ts,
                              time_t sim_max_ts);

/**
 * @brief Task 2.4: Tally hours per pollution level per sensor from Task 2.2
 *        outcomes and write dust_statistics.csv.
 */
proc_error_t process_statistics (const dust_record_t *valid_records,
                                 int valid_count,
                                 const hourly_aqi_t *hourly_records,
                                 int hourly_count);

#endif /* DUST_PROCESS_H */

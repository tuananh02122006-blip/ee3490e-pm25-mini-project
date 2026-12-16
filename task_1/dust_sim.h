/**
 * @file dust_sim.h
 * @brief Header file for Task 1 - PM2.5 Dust Sensor Simulation (dust_sim).
 *
 * Course: EE3490E - Programming Techniques
 * Project: PM2.5 dust sensor simulation and data analysis
 */

#ifndef DUST_SIM_H
#define DUST_SIM_H

#include <stdio.h>
#include <time.h>

/* Default simulation parameters */
#define DEFAULT_NUM_SENSORS     1
#define DEFAULT_SAMPLING_SEC    60
#define DEFAULT_INTERVAL_HR     24

/* Minimum allowed simulation parameters */
#define MIN_NUM_SENSORS         1
#define MIN_SAMPLING_SEC        10
#define MIN_INTERVAL_HR         1

/* Time conversion constant */
#define SECONDS_PER_HOUR        3600L

/* PM2.5 sensor specifications: range 0..800 ug/m^3, resolution 0.1 ug/m^3 */
#define MIN_PM25_TENTHS         0UL
#define MAX_PM25_TENTHS         8000UL
#define PM25_RESOLUTION_DIV     10.0

/* Command-line option flags */
#define OPT_NUM_SENSORS         "-n"
#define OPT_SAMPLING_TIME       "-st"
#define OPT_SIM_INTERVAL        "-si"

/* Output, log filenames, and formatting constants */
#define OUTPUT_CSV_FILENAME     "dust_sensor.csv"
#define LOG_FILENAME            "task1.log"
#define CSV_HEADER              "id,time,value"
#define TIMESTAMP_FORMAT        "%Y:%m:%d %H:%M:%S"
#define TIMESTAMP_BUFFER_SIZE   32
#define IO_BUFFER_SIZE          65536

/**
 * @brief Run-time error codes for Task 1 as specified in Section II.1.
 */
typedef enum
{
    SIM_OK = 0,
    SIM_ERR_INVALID_COMMAND = 1,
    SIM_ERR_INVALID_ARGUMENT = 2,
    SIM_ERR_ACCESS_DENIED = 3
} sim_error_t;

/**
 * @brief Configuration parameters for PM2.5 sensor simulation.
 */
typedef struct
{
    int num_sensors;    /* Number of simulated PM2.5 sensors (>= 1) */
    int sampling_sec;   /* Sampling period in seconds (>= 10) */
    int interval_hr;    /* Simulation measurement duration in hours (>= 1) */
} sim_config_t;

/**
 * @brief Write a formatted error entry to task1.log and standard error.
 *
 * Pre-condition:  error_code is a valid non-zero sim_error_t value;
 *                 description is a non-NULL NUL-terminated string.
 * Post-condition: Appends "Error AB: DESCRIPTION" to task1.log.
 */
void log_error (sim_error_t error_code, const char *description);

/**
 * @brief Parse and validate command-line arguments for dust_sim.
 *
 * Pre-condition:  argc >= 1, argv is a valid argument vector,
 *                 config points to an allocated sim_config_t structure.
 * Post-condition: On success, populates *config and returns SIM_OK;
 *                 on failure, logs the corresponding error and returns
 *                 the error code.
 */
sim_error_t parse_arguments (int argc, char *argv[], sim_config_t *config);

/**
 * @brief Generate a uniform random PM2.5 concentration in [0.0, 800.0]
 *        with a resolution of 0.1 ug/m^3.
 *
 * Pre-condition:  Random number generator has been seeded via srand().
 * Post-condition: Returns a double in [0.0, 800.0] with 0.1 precision.
 */
double generate_pm25_value (void);

/**
 * @brief Format a time_t timestamp into "YYYY:MM:DD hh:mm:ss" local time.
 *
 * Pre-condition:  buffer points to at least buffer_size bytes (>= 20).
 * Post-condition: Writes NUL-terminated timestamp string and returns 0
 *                 on success, or -1 if time conversion fails.
 */
int format_timestamp (time_t timestamp, char *buffer, size_t buffer_size);

/**
 * @brief Execute the PM2.5 simulation and write CSV output to dust_sensor.csv.
 *
 * Pre-condition:  config points to a validated sim_config_t structure.
 * Post-condition: Creates/overwrites dust_sensor.csv with simulated records
 *                 and returns SIM_OK, or logs Error 03 on file access failure.
 */
sim_error_t run_simulation (const sim_config_t *config);

#endif /* DUST_SIM_H */

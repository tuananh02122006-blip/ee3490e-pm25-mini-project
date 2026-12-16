/**
 * @file dust_sim.c
 * @brief Implementation of Task 1 - PM2.5 Dust Sensor Simulation (dust_sim).
 *
 * Usage:
 *     dust_sim -n [num_sensors] -st [sampling] -si [interval]
 *
 * Course: EE3490E - Programming Techniques
 * Project: PM2.5 dust sensor simulation and data analysis
 */

#include "dust_sim.h"

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Error description strings matching Section II.1 specifications */
static const char *ERR_MSG_INVALID_CMD = "invalid command";
static const char *ERR_MSG_INVALID_ARG = "invalid argument";
static const char *ERR_MSG_ACCESS_DENIED = "dust_sensor.csv access denied";

/**
 * @brief Check whether a token matches one of the supported CLI option flags.
 */
static int
is_known_option (const char *token)
{
    if (token == NULL)
    {
        return 0;
    }

    return (strcmp (token, OPT_NUM_SENSORS) == 0
            || strcmp (token, OPT_SAMPLING_TIME) == 0
            || strcmp (token, OPT_SIM_INTERVAL) == 0);
}

/**
 * @brief Strictly parse a positive integer string without leading whitespace
 *        or trailing non-digit characters.
 *
 * @return 0 on valid positive integer (> 0), -1 otherwise.
 */
static int
parse_positive_int (const char *text, int *out_value)
{
    char *end_ptr = NULL;
    long parsed = 0;

    if (text == NULL || text[0] == '\0' || out_value == NULL)
    {
        return -1;
    }

    /* Reject leading whitespace to keep CLI value parsing strict */
    if (text[0] == ' ' || text[0] == '\t' || text[0] == '\n' || text[0] == '\r')
    {
        return -1;
    }

    errno = 0;
    parsed = strtol (text, &end_ptr, 10);

    if (errno == ERANGE || end_ptr == text || *end_ptr != '\0')
    {
        return -1;
    }

    if (parsed <= 0 || parsed > INT_MAX)
    {
        return -1;
    }

    *out_value = (int) parsed;
    return 0;
}

void
log_error (sim_error_t error_code, const char *description)
{
    FILE *log_fp = NULL;

    if (error_code == SIM_OK || description == NULL)
    {
        return;
    }

    fprintf (stderr, "Error %02d: %s\n", (int) error_code, description);

    log_fp = fopen (LOG_FILENAME, "a");
    if (log_fp != NULL)
    {
        fprintf (log_fp, "Error %02d: %s\n", (int) error_code, description);
        fclose (log_fp);
    }
}

sim_error_t
parse_arguments (int argc, char *argv[], sim_config_t *config)
{
    int seen_n = 0;
    int seen_st = 0;
    int seen_si = 0;
    int i = 0;

    if (config == NULL || argv == NULL || argc < 1)
    {
        log_error (SIM_ERR_INVALID_COMMAND, ERR_MSG_INVALID_CMD);
        return SIM_ERR_INVALID_COMMAND;
    }

    /* Set default configuration values */
    config->num_sensors = DEFAULT_NUM_SENSORS;
    config->sampling_sec = DEFAULT_SAMPLING_SEC;
    config->interval_hr = DEFAULT_INTERVAL_HR;

    /*
     * Pass 1: Validate command-line syntax structure.
     * Every flag must be a recognized option, appear at most once,
     * and be followed immediately by a value token (not another option).
     */
    for (i = 1; i < argc; i += 2)
    {
        const char *flag = argv[i];

        if (!is_known_option (flag))
        {
            log_error (SIM_ERR_INVALID_COMMAND, ERR_MSG_INVALID_CMD);
            return SIM_ERR_INVALID_COMMAND;
        }

        if (i + 1 >= argc || is_known_option (argv[i + 1]))
        {
            log_error (SIM_ERR_INVALID_COMMAND, ERR_MSG_INVALID_CMD);
            return SIM_ERR_INVALID_COMMAND;
        }

        if (strcmp (flag, OPT_NUM_SENSORS) == 0)
        {
            if (seen_n)
            {
                log_error (SIM_ERR_INVALID_COMMAND, ERR_MSG_INVALID_CMD);
                return SIM_ERR_INVALID_COMMAND;
            }
            seen_n = 1;
        }
        else if (strcmp (flag, OPT_SAMPLING_TIME) == 0)
        {
            if (seen_st)
            {
                log_error (SIM_ERR_INVALID_COMMAND, ERR_MSG_INVALID_CMD);
                return SIM_ERR_INVALID_COMMAND;
            }
            seen_st = 1;
        }
        else if (strcmp (flag, OPT_SIM_INTERVAL) == 0)
        {
            if (seen_si)
            {
                log_error (SIM_ERR_INVALID_COMMAND, ERR_MSG_INVALID_CMD);
                return SIM_ERR_INVALID_COMMAND;
            }
            seen_si = 1;
        }
    }

    /*
     * Pass 2: Validate argument values and domain constraints.
     */
    for (i = 1; i < argc; i += 2)
    {
        const char *flag = argv[i];
        const char *val_str = argv[i + 1];
        int value = 0;

        if (parse_positive_int (val_str, &value) != 0)
        {
            log_error (SIM_ERR_INVALID_ARGUMENT, ERR_MSG_INVALID_ARG);
            return SIM_ERR_INVALID_ARGUMENT;
        }

        if (strcmp (flag, OPT_NUM_SENSORS) == 0)
        {
            if (value < MIN_NUM_SENSORS)
            {
                log_error (SIM_ERR_INVALID_ARGUMENT, ERR_MSG_INVALID_ARG);
                return SIM_ERR_INVALID_ARGUMENT;
            }
            config->num_sensors = value;
        }
        else if (strcmp (flag, OPT_SAMPLING_TIME) == 0)
        {
            if (value < MIN_SAMPLING_SEC)
            {
                log_error (SIM_ERR_INVALID_ARGUMENT, ERR_MSG_INVALID_ARG);
                return SIM_ERR_INVALID_ARGUMENT;
            }
            config->sampling_sec = value;
        }
        else if (strcmp (flag, OPT_SIM_INTERVAL) == 0)
        {
            if (value < MIN_INTERVAL_HR)
            {
                log_error (SIM_ERR_INVALID_ARGUMENT, ERR_MSG_INVALID_ARG);
                return SIM_ERR_INVALID_ARGUMENT;
            }
            config->interval_hr = value;
        }
    }

    return SIM_OK;
}

double
generate_pm25_value (void)
{
    const unsigned long range = (MAX_PM25_TENTHS - MIN_PM25_TENTHS) + 1UL;
    const unsigned long pool_size = (1UL << 30);
    const unsigned long limit = (pool_size / range) * range;
    unsigned long sample = 0;

    /*
     * Combine two 15-bit draws so uniform sampling works identically
     * even on platforms where RAND_MAX is only 32767 (0x7FFF).
     */
    do
    {
        unsigned long high = ((unsigned long) rand () & 0x7FFFUL) << 15;
        unsigned long low = (unsigned long) rand () & 0x7FFFUL;
        sample = high | low;
    }
    while (sample >= limit);

    return (double) (MIN_PM25_TENTHS + (sample % range)) / PM25_RESOLUTION_DIV;
}

int
format_timestamp (time_t timestamp, char *buffer, size_t buffer_size)
{
    const struct tm *local_tm = NULL;
    size_t written = 0;

    if (buffer == NULL || buffer_size == 0)
    {
        return -1;
    }

    local_tm = localtime (&timestamp);
    if (local_tm == NULL)
    {
        return -1;
    }

    written = strftime (buffer, buffer_size, TIMESTAMP_FORMAT, local_tm);
    if (written == 0)
    {
        return -1;
    }

    return 0;
}

sim_error_t
run_simulation (const sim_config_t *config)
{
    static char io_buffer[IO_BUFFER_SIZE];
    FILE *csv_fp = NULL;
    time_t end_time = 0;
    time_t start_time = 0;
    time_t current_ts = 0;
    long long duration_sec = 0;
    char time_str[TIMESTAMP_BUFFER_SIZE];

    if (config == NULL)
    {
        log_error (SIM_ERR_INVALID_ARGUMENT, ERR_MSG_INVALID_ARG);
        return SIM_ERR_INVALID_ARGUMENT;
    }

    end_time = time (NULL);
    duration_sec = (long long) config->interval_hr * (long long) SECONDS_PER_HOUR;

    /* Ensure subtracting duration does not underflow Unix epoch */
    if (end_time == (time_t) -1 || (long long) end_time < duration_sec)
    {
        log_error (SIM_ERR_INVALID_ARGUMENT, ERR_MSG_INVALID_ARG);
        return SIM_ERR_INVALID_ARGUMENT;
    }

    start_time = (time_t) ((long long) end_time - duration_sec);

    csv_fp = fopen (OUTPUT_CSV_FILENAME, "w");
    if (csv_fp == NULL)
    {
        log_error (SIM_ERR_ACCESS_DENIED, ERR_MSG_ACCESS_DENIED);
        return SIM_ERR_ACCESS_DENIED;
    }

    /* Enable full buffering to keep execution well below the 30s limit */
    setvbuf (csv_fp, io_buffer, _IOFBF, sizeof (io_buffer));

    if (fprintf (csv_fp, "%s\n", CSV_HEADER) < 0)
    {
        fclose (csv_fp);
        log_error (SIM_ERR_ACCESS_DENIED, ERR_MSG_ACCESS_DENIED);
        return SIM_ERR_ACCESS_DENIED;
    }

    /* Generate simulated records from start_time to end_time (inclusive) */
    for (current_ts = start_time;
         current_ts <= end_time;
         current_ts += (time_t) config->sampling_sec)
    {
        int sensor_id = 0;

        if (format_timestamp (current_ts, time_str, sizeof (time_str)) != 0)
        {
            fclose (csv_fp);
            log_error (SIM_ERR_INVALID_ARGUMENT, ERR_MSG_INVALID_ARG);
            return SIM_ERR_INVALID_ARGUMENT;
        }

        for (sensor_id = 1; sensor_id <= config->num_sensors; ++sensor_id)
        {
            double pm25_val = generate_pm25_value ();

            if (fprintf (csv_fp, "%d,%s,%.1f\n",
                         sensor_id, time_str, pm25_val) < 0)
            {
                fclose (csv_fp);
                log_error (SIM_ERR_ACCESS_DENIED, ERR_MSG_ACCESS_DENIED);
                return SIM_ERR_ACCESS_DENIED;
            }
        }
    }

    if (fclose (csv_fp) != 0)
    {
        log_error (SIM_ERR_ACCESS_DENIED, ERR_MSG_ACCESS_DENIED);
        return SIM_ERR_ACCESS_DENIED;
    }

    return SIM_OK;
}

int
main (int argc, char *argv[])
{
    sim_config_t config;
    sim_error_t status = SIM_OK;
    unsigned int seed = 0;

    status = parse_arguments (argc, argv, &config);
    if (status != SIM_OK)
    {
        return (int) status;
    }

    /*
     * Seed PRNG combining wall-clock time, CPU clock, C11 sub-second
     * timespec (when available), and stack address entropy so back-to-back
     * runs within the same second still produce distinct datasets.
     */
    seed = (unsigned int) time (NULL)
           ^ (unsigned int) clock ()
           ^ (unsigned int) ((uintptr_t) &config >> 4);
#if defined(TIME_UTC)
    {
        struct timespec ts;
        if (timespec_get (&ts, TIME_UTC) == TIME_UTC)
        {
            seed ^= (unsigned int) ts.tv_nsec;
        }
    }
#endif
    srand (seed);

    status = run_simulation (&config);
    if (status != SIM_OK)
    {
        return (int) status;
    }

    return EXIT_SUCCESS;
}

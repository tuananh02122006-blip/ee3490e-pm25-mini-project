/**
 * @file dust_process.c
 * @brief Implementation of Task 2 - PM2.5 Dust Sensor Data Processing.
 *
 * Usage:
 *     dust_process [data_filename.csv]
 *
 * Course: EE3490E - Programming Techniques
 * Project: PM2.5 dust sensor simulation and data analysis
 */

#include "dust_process.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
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
    time_t timestamp;
    int first_line;
} dedup_entry_t;

void
log_error (proc_error_t code, const char *fmt, ...)
{
    FILE *log_fp = NULL;
    va_list args;
    char detail[LINE_BUFFER_SIZE];

    if (code == PROC_OK || fmt == NULL)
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
 * @brief Strip trailing CR/LF characters and trim leading/trailing spaces.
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

/**
 * @brief Return 1 if year is a Gregorian leap year, 0 otherwise.
 */
static int
is_leap_year (int year)
{
    return ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
}

/**
 * @brief Return maximum valid day of month for (year, month).
 */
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
 * @brief Strictly parse "YYYY:MM:DD hh:mm:ss" into time_t and end-of-hour
 *        bucket timestamp.
 */
static int
parse_timestamp_strict (const char *str,
                        time_t *out_ts,
                        time_t *out_hour_bucket,
                        char *canonical_out,
                        size_t canonical_size)
{
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int i = 0;
    struct tm tm_val;
    struct tm tm_bucket;
    time_t ts = 0;
    time_t bucket_ts = 0;

    /* Exact length of "YYYY:MM:DD hh:mm:ss" is 19 characters */
    if (str == NULL || strlen (str) != 19)
    {
        return -1;
    }

    /* Verify exact punctuation and digit positions */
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
    if (ts == (time_t) -1)
    {
        return -1;
    }

    /*
     * Per Task 2.2: values in [HH:00:00, HH:59:59] belong to the hourly
     * average timestamped at (HH + 1):00:00.
     */
    memset (&tm_bucket, 0, sizeof (tm_bucket));
    tm_bucket.tm_year = year - 1900;
    tm_bucket.tm_mon = month - 1;
    tm_bucket.tm_mday = day;
    tm_bucket.tm_hour = hour + 1;
    tm_bucket.tm_min = 0;
    tm_bucket.tm_sec = 0;
    tm_bucket.tm_isdst = -1;

    bucket_ts = mktime (&tm_bucket);
    if (bucket_ts == (time_t) -1)
    {
        return -1;
    }

    if (canonical_out != NULL && canonical_size >= 20)
    {
        snprintf (canonical_out, canonical_size,
                  "%04d:%02d:%02d %02d:%02d:%02d",
                  year, month, day, hour, minute, second);
    }

    *out_ts = ts;
    *out_hour_bucket = bucket_ts;
    return 0;
}

/**
 * @brief Parse positive integer (> 0) from an already-trimmed field.
 */
static int
parse_positive_id (const char *str, int *out_id)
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
    if (val <= 0 || val > INT_MAX)
    {
        return -1;
    }

    *out_id = (int) val;
    return 0;
}

/**
 * @brief Parse finite floating-point number from an already-trimmed field.
 */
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

/**
 * @brief Split a CSV line by ',' into exact field pointers (in-place).
 *
 * @return Number of fields extracted.
 */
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
 * @brief Validate header line "id,time,value" (tolerant of UTF-8 BOM and spaces).
 */
static int
validate_task2_header (char *header_line)
{
    char *fields[4];
    char *clean = header_line;
    int num_fields = 0;

    if (clean == NULL)
    {
        return -1;
    }

    /* Skip optional UTF-8 BOM */
    if ((unsigned char) clean[0] == 0xEF
        && (unsigned char) clean[1] == 0xBB
        && (unsigned char) clean[2] == 0xBF)
    {
        clean += 3;
    }

    num_fields = split_csv_fields (clean, fields, 4);
    if (num_fields != 3)
    {
        return -1;
    }

    if (strcmp (trim_whitespace (fields[0]), "id") != 0
        || strcmp (trim_whitespace (fields[1]), "time") != 0
        || strcmp (trim_whitespace (fields[2]), "value") != 0)
    {
        return -1;
    }

    return 0;
}

/**
 * @brief Insert (id, timestamp) into hash table or return existing first_line.
 *
 * @return 0 if newly inserted, or >0 (first occurrence line number) if duplicate.
 */
static int
dedup_check_or_insert (dedup_entry_t *table, int id, time_t ts, int line_num)
{
    uint64_t key = ((uint64_t) (uint32_t) id << 32)
                   ^ (uint64_t) ts;
    /* Fibonacci multiplicative hash */
    size_t idx = (size_t) ((key * 11400714819323198485ULL) >> 49)
                 & (DEDUP_HASH_CAPACITY - 1);

    while (table[idx].occupied)
    {
        if (table[idx].id == id && table[idx].timestamp == ts)
        {
            return table[idx].first_line;
        }
        idx = (idx + 1) & (DEDUP_HASH_CAPACITY - 1);
    }

    table[idx].occupied = 1;
    table[idx].id = id;
    table[idx].timestamp = ts;
    table[idx].first_line = line_num;
    return 0;
}

proc_error_t
load_sensor_csv (const char *filename,
                 dust_record_t *records,
                 int *out_count,
                 time_t *out_min_ts,
                 time_t *out_max_ts)
{
    FILE *fp = NULL;
    dedup_entry_t *dedup_table = NULL;
    char line_buf[LINE_BUFFER_SIZE];
    int data_line_num = 0;
    int kept_count = 0;
    int has_any_ts = 0;
    time_t min_ts = 0;
    time_t max_ts = 0;

    if (filename == NULL || records == NULL || out_count == NULL)
    {
        return PROC_ERR_INVALID_COMMAND;
    }

    *out_count = 0;

    fp = fopen (filename, "r");
    if (fp == NULL)
    {
        log_error (PROC_ERR_FILE_NOT_FOUND,
                   "input file not found or not accessible");
        return PROC_ERR_FILE_NOT_FOUND;
    }

    /* Read and validate line 0 (CSV header) */
    if (fgets (line_buf, sizeof (line_buf), fp) == NULL)
    {
        fclose (fp);
        log_error (PROC_ERR_INVALID_FORMAT, "invalid csv file format");
        return PROC_ERR_INVALID_FORMAT;
    }

    if (validate_task2_header (line_buf) != 0)
    {
        fclose (fp);
        log_error (PROC_ERR_INVALID_FORMAT, "invalid csv file format");
        return PROC_ERR_INVALID_FORMAT;
    }

    dedup_table = (dedup_entry_t *) calloc (DEDUP_HASH_CAPACITY,
                                            sizeof (dedup_entry_t));
    if (dedup_table == NULL)
    {
        fclose (fp);
        log_error (PROC_ERR_FILE_NOT_FOUND,
                   "input file not found or not accessible");
        return PROC_ERR_FILE_NOT_FOUND;
    }

    /* Process data lines numbered from 1 */
    while (fgets (line_buf, sizeof (line_buf), fp) != NULL)
    {
        char *fields[4];
        char *f_id = NULL;
        char *f_time = NULL;
        char *f_val = NULL;
        int num_fields = 0;
        int id = 0;
        double value = 0.0;
        time_t ts = 0;
        time_t hour_bucket = 0;
        char canonical_time[TIMESTAMP_STR_SIZE];
        int first_line = 0;

        /* Strip trailing newline characters */
        line_buf[strcspn (line_buf, "\r\n")] = '\0';

        /* Skip trailing empty line right at EOF if completely empty */
        if (line_buf[0] == '\0' && feof (fp))
        {
            break;
        }

        ++data_line_num;

        if (data_line_num > MAX_DATA_POINTS)
        {
            log_error (PROC_ERR_FILE_TOO_LARGE, "input file is too large");
            break;
        }

        /* Completely blank line in middle of file -> Error 04 */
        if (trim_whitespace (line_buf)[0] == '\0')
        {
            log_error (PROC_ERR_DATA_MISSING,
                       "data is missing at line %d", data_line_num);
            continue;
        }

        num_fields = split_csv_fields (line_buf, fields, 4);
        if (num_fields != 3)
        {
            free (dedup_table);
            fclose (fp);
            log_error (PROC_ERR_INVALID_FORMAT, "invalid csv file format");
            return PROC_ERR_INVALID_FORMAT;
        }

        f_id = trim_whitespace (fields[0]);
        f_time = trim_whitespace (fields[1]);
        f_val = trim_whitespace (fields[2]);

        if (parse_positive_id (f_id, &id) != 0
            || parse_timestamp_strict (f_time, &ts, &hour_bucket,
                                       canonical_time,
                                       sizeof (canonical_time)) != 0
            || parse_double_strict (f_val, &value) != 0)
        {
            log_error (PROC_ERR_DATA_MISSING,
                       "data is missing at line %d", data_line_num);
            continue;
        }

        /* Track simulation timestamp span across all well-formed records */
        if (!has_any_ts)
        {
            min_ts = ts;
            max_ts = ts;
            has_any_ts = 1;
        }
        else
        {
            if (ts < min_ts)
            {
                min_ts = ts;
            }
            if (ts > max_ts)
            {
                max_ts = ts;
            }
        }

        first_line = dedup_check_or_insert (dedup_table, id, ts,
                                            data_line_num);
        if (first_line > 0)
        {
            log_error (PROC_ERR_DATA_DUPLICATED,
                       "data is duplicated at line %d and %d",
                       first_line, data_line_num);
            continue;
        }

        records[kept_count].id = id;
        records[kept_count].timestamp = ts;
        records[kept_count].hour_bucket = hour_bucket;
        strncpy (records[kept_count].time_str, canonical_time,
                 sizeof (records[kept_count].time_str) - 1);
        records[kept_count].time_str[sizeof (records[kept_count].time_str) - 1] = '\0';
        records[kept_count].value = value;
        records[kept_count].line_num = data_line_num;
        ++kept_count;
    }

    free (dedup_table);
    fclose (fp);

    *out_count = kept_count;
    if (out_min_ts != NULL)
    {
        *out_min_ts = min_ts;
    }
    if (out_max_ts != NULL)
    {
        *out_max_ts = max_ts;
    }

    return PROC_OK;
}

proc_error_t
process_outliers_and_valid (const dust_record_t *all_records,
                            int all_count,
                            dust_record_t *valid_records,
                            int *out_valid_count)
{
    FILE *outlier_fp = NULL;
    FILE *valid_fp = NULL;
    int outlier_count = 0;
    int valid_count = 0;
    int i = 0;

    for (i = 0; i < all_count; ++i)
    {
        double c = all_records[i].value;
        if (c < VALID_MIN_CONC || c > VALID_MAX_CONC)
        {
            ++outlier_count;
        }
    }

    outlier_fp = fopen (OUTLIER_CSV_FILENAME, "w");
    if (outlier_fp == NULL)
    {
        log_error (PROC_ERR_OUTPUT_ACCESS,
                   "cannot open %s for writing", OUTLIER_CSV_FILENAME);
        return PROC_ERR_OUTPUT_ACCESS;
    }

    valid_fp = fopen (VALID_CSV_FILENAME, "w");
    if (valid_fp == NULL)
    {
        fclose (outlier_fp);
        log_error (PROC_ERR_OUTPUT_ACCESS,
                   "cannot open %s for writing", VALID_CSV_FILENAME);
        return PROC_ERR_OUTPUT_ACCESS;
    }

    fprintf (outlier_fp, "number of outliers: %d\n", outlier_count);
    if (outlier_count > 0)
    {
        fprintf (outlier_fp, "id,time,value\n");
    }

    fprintf (valid_fp, "id,time,value\n");

    for (i = 0; i < all_count; ++i)
    {
        const dust_record_t *rec = &all_records[i];

        if (rec->value < VALID_MIN_CONC || rec->value > VALID_MAX_CONC)
        {
            fprintf (outlier_fp, "%d,%s,%.1f\n",
                     rec->id, rec->time_str, rec->value);
        }
        else
        {
            fprintf (valid_fp, "%d,%s,%.1f\n",
                     rec->id, rec->time_str, rec->value);
            valid_records[valid_count++] = *rec;
        }
    }

    fclose (outlier_fp);
    fclose (valid_fp);

    *out_valid_count = valid_count;
    return PROC_OK;
}

/**
 * @brief Convert PM2.5 concentration in [0.0, 550.5] to AQI and Table 1 index.
 */
static void
compute_aqi_from_conc (double conc, int *out_aqi, int *out_level_idx)
{
    int idx = NUM_AQI_LEVELS - 1;
    int i = 0;
    double raw_aqi = 0.0;
    int rounded_aqi = 0;

    if (conc < 0.0)
    {
        conc = 0.0;
    }
    if (conc > VALID_MAX_CONC)
    {
        conc = VALID_MAX_CONC;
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
            idx = i;
        }
    }

    raw_aqi = (double) AQI_TABLE[idx].aqi_low
              + ((double) (AQI_TABLE[idx].aqi_high - AQI_TABLE[idx].aqi_low)
                 / (AQI_TABLE[idx].c_high - AQI_TABLE[idx].c_low))
                * (conc - AQI_TABLE[idx].c_low);

    rounded_aqi = (int) floor (raw_aqi + 0.5);
    if (rounded_aqi < 0)
    {
        rounded_aqi = 0;
    }
    if (rounded_aqi > 500)
    {
        rounded_aqi = 500;
    }

    *out_aqi = rounded_aqi;
    *out_level_idx = idx;
}

/**
 * @brief Format time_t as "YYYY:MM:DD hh:mm:ss" in local time.
 */
static void
format_local_time (time_t ts, char *buf, size_t buf_size)
{
    const struct tm *lt = localtime (&ts);
    if (lt != NULL)
    {
        strftime (buf, buf_size, "%Y:%m:%d %H:%M:%S", lt);
    }
    else if (buf_size > 0)
    {
        buf[0] = '\0';
    }
}

/**
 * @brief Comparator sorting records by (hour_bucket ASC, id ASC).
 */
static int
cmp_by_hour_then_id (const void *a, const void *b)
{
    const dust_record_t *ra = (const dust_record_t *) a;
    const dust_record_t *rb = (const dust_record_t *) b;

    if (ra->hour_bucket < rb->hour_bucket)
    {
        return -1;
    }
    if (ra->hour_bucket > rb->hour_bucket)
    {
        return 1;
    }
    if (ra->id < rb->id)
    {
        return -1;
    }
    if (ra->id > rb->id)
    {
        return 1;
    }
    return 0;
}

proc_error_t
process_hourly_aqi (const dust_record_t *valid_records,
                    int valid_count,
                    hourly_aqi_t *hourly_out,
                    int *out_hourly_count)
{
    FILE *aqi_fp = NULL;
    dust_record_t *sorted = NULL;
    int hourly_count = 0;
    int i = 0;

    *out_hourly_count = 0;

    aqi_fp = fopen (AQI_CSV_FILENAME, "w");
    if (aqi_fp == NULL)
    {
        log_error (PROC_ERR_OUTPUT_ACCESS,
                   "cannot open %s for writing", AQI_CSV_FILENAME);
        return PROC_ERR_OUTPUT_ACCESS;
    }

    fprintf (aqi_fp, "id,time,value,aqi,pollution\n");

    if (valid_count <= 0)
    {
        fclose (aqi_fp);
        return PROC_OK;
    }

    sorted = (dust_record_t *) malloc ((size_t) valid_count
                                       * sizeof (dust_record_t));
    if (sorted == NULL)
    {
        fclose (aqi_fp);
        return PROC_ERR_OUTPUT_ACCESS;
    }

    memcpy (sorted, valid_records,
            (size_t) valid_count * sizeof (dust_record_t));
    qsort (sorted, (size_t) valid_count, sizeof (dust_record_t),
           cmp_by_hour_then_id);

    i = 0;
    while (i < valid_count)
    {
        int j = i;
        double sum = 0.0;
        double mean_raw = 0.0;
        double mean_1dec = 0.0;
        int count = 0;
        int aqi = 0;
        int level_idx = 0;
        hourly_aqi_t *entry = &hourly_out[hourly_count];

        while (j < valid_count
               && sorted[j].hour_bucket == sorted[i].hour_bucket
               && sorted[j].id == sorted[i].id)
        {
            sum += sorted[j].value;
            ++count;
            ++j;
        }

        mean_raw = sum / (double) count;
        mean_1dec = floor (mean_raw * 10.0 + 0.5) / 10.0;
        compute_aqi_from_conc (mean_1dec, &aqi, &level_idx);

        entry->id = sorted[i].id;
        entry->hour_bucket = sorted[i].hour_bucket;
        format_local_time (entry->hour_bucket, entry->time_str,
                           sizeof (entry->time_str));
        entry->avg_value = mean_1dec;
        entry->aqi = aqi;
        entry->level_index = level_idx;

        fprintf (aqi_fp, "%d,%s,%.1f,%d,%s\n",
                 entry->id,
                 entry->time_str,
                 entry->avg_value,
                 entry->aqi,
                 AQI_TABLE[level_idx].pollution_level);

        ++hourly_count;
        i = j;
    }

    free (sorted);
    fclose (aqi_fp);

    *out_hourly_count = hourly_count;
    return PROC_OK;
}

/**
 * @brief Comparator sorting records by (id ASC, line_num ASC).
 */
static int
cmp_by_id_then_line (const void *a, const void *b)
{
    const dust_record_t *ra = (const dust_record_t *) a;
    const dust_record_t *rb = (const dust_record_t *) b;

    if (ra->id != rb->id)
    {
        return (ra->id < rb->id) ? -1 : 1;
    }
    return (ra->line_num < rb->line_num) ? -1 : 1;
}

/**
 * @brief Comparator sorting double values ascending for median calculation.
 */
static int
cmp_double_asc (const void *a, const void *b)
{
    double da = *(const double *) a;
    double db = *(const double *) b;

    if (da < db)
    {
        return -1;
    }
    if (da > db)
    {
        return 1;
    }
    return 0;
}

proc_error_t
process_summary (const dust_record_t *valid_records,
                 int valid_count,
                 time_t sim_min_ts,
                 time_t sim_max_ts)
{
    FILE *sum_fp = NULL;
    dust_record_t *sorted = NULL;
    double *val_buf = NULL;
    char duration_str[DURATION_STR_SIZE];
    long long diff_sec = 0;
    int i = 0;

    sum_fp = fopen (SUMMARY_CSV_FILENAME, "w");
    if (sum_fp == NULL)
    {
        log_error (PROC_ERR_OUTPUT_ACCESS,
                   "cannot open %s for writing", SUMMARY_CSV_FILENAME);
        return PROC_ERR_OUTPUT_ACCESS;
    }

    fprintf (sum_fp, "id,parameter,time,value\n");

    if (valid_count <= 0)
    {
        fclose (sum_fp);
        return PROC_OK;
    }

    if (sim_max_ts >= sim_min_ts)
    {
        diff_sec = (long long) sim_max_ts - (long long) sim_min_ts;
    }
    snprintf (duration_str, sizeof (duration_str),
              "%02lld:%02lld:%02lld",
              diff_sec / 3600LL,
              (diff_sec % 3600LL) / 60LL,
              diff_sec % 60LL);

    sorted = (dust_record_t *) malloc ((size_t) valid_count
                                       * sizeof (dust_record_t));
    val_buf = (double *) malloc ((size_t) valid_count * sizeof (double));
    if (sorted == NULL || val_buf == NULL)
    {
        free (sorted);
        free (val_buf);
        fclose (sum_fp);
        return PROC_ERR_OUTPUT_ACCESS;
    }

    memcpy (sorted, valid_records,
            (size_t) valid_count * sizeof (dust_record_t));
    qsort (sorted, (size_t) valid_count, sizeof (dust_record_t),
           cmp_by_id_then_line);

    i = 0;
    while (i < valid_count)
    {
        int j = i;
        int count = 0;
        int max_idx = i;
        int min_idx = i;
        double sum = 0.0;
        double mean_val = 0.0;
        double median_val = 0.0;
        long centi_median = 0;

        while (j < valid_count && sorted[j].id == sorted[i].id)
        {
            if (sorted[j].value > sorted[max_idx].value
                || (sorted[j].value == sorted[max_idx].value
                    && sorted[j].timestamp < sorted[max_idx].timestamp))
            {
                max_idx = j;
            }

            if (sorted[j].value < sorted[min_idx].value
                || (sorted[j].value == sorted[min_idx].value
                    && sorted[j].timestamp < sorted[min_idx].timestamp))
            {
                min_idx = j;
            }

            sum += sorted[j].value;
            val_buf[count++] = sorted[j].value;
            ++j;
        }

        mean_val = sum / (double) count;

        qsort (val_buf, (size_t) count, sizeof (double), cmp_double_asc);
        if (count % 2 == 1)
        {
            median_val = val_buf[count / 2];
        }
        else
        {
            median_val = (val_buf[count / 2 - 1] + val_buf[count / 2]) / 2.0;
        }

        fprintf (sum_fp, "%d,max,%s,%.1f\n",
                 sorted[i].id, sorted[max_idx].time_str, sorted[max_idx].value);
        fprintf (sum_fp, "%d,min,%s,%.1f\n",
                 sorted[i].id, sorted[min_idx].time_str, sorted[min_idx].value);
        fprintf (sum_fp, "%d,mean,%s,%.2f\n",
                 sorted[i].id, duration_str, mean_val);

        centi_median = (long) floor (median_val * 100.0 + 0.5);
        if (centi_median % 10 != 0)
        {
            fprintf (sum_fp, "%d,median,%s,%.2f\n",
                     sorted[i].id, duration_str, median_val);
        }
        else
        {
            fprintf (sum_fp, "%d,median,%s,%.1f\n",
                     sorted[i].id, duration_str, median_val);
        }

        i = j;
    }

    free (val_buf);
    free (sorted);
    fclose (sum_fp);
    return PROC_OK;
}

proc_error_t
process_statistics (const dust_record_t *valid_records,
                    int valid_count,
                    const hourly_aqi_t *hourly_records,
                    int hourly_count)
{
    FILE *stat_fp = NULL;
    dust_record_t *sorted = NULL;
    int i = 0;

    stat_fp = fopen (STATS_CSV_FILENAME, "w");
    if (stat_fp == NULL)
    {
        log_error (PROC_ERR_OUTPUT_ACCESS,
                   "cannot open %s for writing", STATS_CSV_FILENAME);
        return PROC_ERR_OUTPUT_ACCESS;
    }

    fprintf (stat_fp, "id,pollution,duration\n");

    if (valid_count <= 0)
    {
        fclose (stat_fp);
        return PROC_OK;
    }

    sorted = (dust_record_t *) malloc ((size_t) valid_count
                                       * sizeof (dust_record_t));
    if (sorted == NULL)
    {
        fclose (stat_fp);
        return PROC_ERR_OUTPUT_ACCESS;
    }

    memcpy (sorted, valid_records,
            (size_t) valid_count * sizeof (dust_record_t));
    qsort (sorted, (size_t) valid_count, sizeof (dust_record_t),
           cmp_by_id_then_line);

    i = 0;
    while (i < valid_count)
    {
        int sensor_id = sorted[i].id;
        int durations[NUM_AQI_LEVELS] = { 0, 0, 0, 0, 0, 0, 0 };
        int h = 0;
        int lvl = 0;

        while (i < valid_count && sorted[i].id == sensor_id)
        {
            ++i;
        }

        for (h = 0; h < hourly_count; ++h)
        {
            if (hourly_records[h].id == sensor_id
                && hourly_records[h].level_index >= 0
                && hourly_records[h].level_index < NUM_AQI_LEVELS)
            {
                ++durations[hourly_records[h].level_index];
            }
        }

        for (lvl = 0; lvl < NUM_AQI_LEVELS; ++lvl)
        {
            fprintf (stat_fp, "%d,%s,%d\n",
                     sensor_id,
                     AQI_TABLE[lvl].pollution_level,
                     durations[lvl]);
        }
    }

    free (sorted);
    fclose (stat_fp);
    return PROC_OK;
}

int
main (int argc, char *argv[])
{
    const char *input_filename = DEFAULT_INPUT_CSV;
    dust_record_t *all_records = NULL;
    dust_record_t *valid_records = NULL;
    hourly_aqi_t *hourly_records = NULL;
    int all_count = 0;
    int valid_count = 0;
    int hourly_count = 0;
    time_t sim_min_ts = 0;
    time_t sim_max_ts = 0;
    proc_error_t status = PROC_OK;

    if (argc > 2 || (argc == 2 && (argv[1][0] == '\0' || argv[1][0] == '-')))
    {
        log_error (PROC_ERR_INVALID_COMMAND, "invalid command");
        return (int) PROC_ERR_INVALID_COMMAND;
    }

    if (argc == 2)
    {
        input_filename = argv[1];
    }

    all_records = (dust_record_t *) malloc (MAX_DATA_POINTS
                                            * sizeof (dust_record_t));
    valid_records = (dust_record_t *) malloc (MAX_DATA_POINTS
                                              * sizeof (dust_record_t));
    hourly_records = (hourly_aqi_t *) malloc (MAX_DATA_POINTS
                                              * sizeof (hourly_aqi_t));
    if (all_records == NULL || valid_records == NULL || hourly_records == NULL)
    {
        free (all_records);
        free (valid_records);
        free (hourly_records);
        log_error (PROC_ERR_FILE_NOT_FOUND,
                   "input file not found or not accessible");
        return (int) PROC_ERR_FILE_NOT_FOUND;
    }

    status = load_sensor_csv (input_filename, all_records, &all_count,
                              &sim_min_ts, &sim_max_ts);
    if (status != PROC_OK)
    {
        free (all_records);
        free (valid_records);
        free (hourly_records);
        return (int) status;
    }

    status = process_outliers_and_valid (all_records, all_count,
                                         valid_records, &valid_count);
    if (status == PROC_OK)
    {
        status = process_hourly_aqi (valid_records, valid_count,
                                     hourly_records, &hourly_count);
    }
    if (status == PROC_OK)
    {
        status = process_summary (valid_records, valid_count,
                                  sim_min_ts, sim_max_ts);
    }
    if (status == PROC_OK)
    {
        status = process_statistics (valid_records, valid_count,
                                     hourly_records, hourly_count);
    }

    free (all_records);
    free (valid_records);
    free (hourly_records);

    return (status == PROC_OK) ? EXIT_SUCCESS : (int) status;
}

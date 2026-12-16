# EE3490E Mini Project (2024.1) — PM2.5 Dust Sensor Simulation and Data Analysis

Implementation of the **EE3490E - Programming Techniques** mini project (Hanoi University of Science and Technology - School of Electrical and Electronic Engineering) in standard C following the GNU coding style.

## Project Structure

```text
groupID_mini_project_20241/
├── task_1/
│   ├── dust_sim.h      # Constants, error codes, data structures, and function declarations
│   └── dust_sim.c      # Task 1 implementation (PM2.5 sensor data simulator)
├── task_2/             # Task 2 (dust_process) - upcoming
└── task_3/             # Task 3 (dust_convert) - upcoming
```

## Task 1: PM2.5 Dust Sensor Simulation (`dust_sim`)

Simulates PM2.5 dust concentration measurements (`0.0` to `800.0 µg/m³`, resolution `0.1 µg/m³`) across multiple sensors and outputs `dust_sensor.csv`.

### Build

```bash
cd task_1
gcc dust_sim.c -o dust_sim
```

### Usage

```bash
./dust_sim -n [num_sensors] -st [sampling] -si [interval]
```

| Option | Description | Constraint | Default |
| :--- | :--- | :--- | :--- |
| `-n [num_sensors]` | Number of simulated sensors | Positive integer (`>= 1`) | `1` |
| `-st [sampling]` | Sampling period (seconds) | Positive integer (`>= 10`) | `60` |
| `-si [interval]` | Simulation duration (hours) | Positive integer (`>= 1`) | `24` |

### Output & Error Logging

- **CSV Output (`dust_sensor.csv`)**: Header `id,time,value` with timestamps formatted as `YYYY:MM:DD hh:mm:ss` from `(current_local_time - interval)` to `current_local_time` inclusive.
- **Error Log (`task1.log`)**:
  - `Error 01: invalid command` — malformed flags, missing flag/value pair, duplicate or unknown options.
  - `Error 02: invalid argument` — non-integer, negative/zero value, or value below minimum allowed threshold.
  - `Error 03: dust_sensor.csv access denied` — output CSV file exists as read-only or cannot be written.

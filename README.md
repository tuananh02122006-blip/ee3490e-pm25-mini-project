# EE3490E Mini Project (2024.1) — PM2.5 Dust Sensor Simulation and Data Analysis

Complete implementation of the **EE3490E - Programming Techniques** mini project (Hanoi University of Science and Technology - School of Electrical and Electronic Engineering) in standard C following the GNU coding style (4-space indentation, standard library only).

## Project Folder Structure

```text
groupID_mini_project_20241/
├── task_1/
│   ├── dust_sim.h        # Task 1 constants, types, and function prototypes
│   └── dust_sim.c        # Task 1 implementation (PM2.5 sensor simulator)
├── task_2/
│   ├── dust_process.h    # Task 2 constants, types, and function prototypes
│   └── dust_process.c    # Task 2 implementation (outlier filtering, hourly AQI, summary, statistics)
└── task_3/
    ├── dust_convert.h    # Task 3 packet framing constants, types, and prototypes
    └── dust_convert.c    # Task 3 implementation (16-byte little-endian hex packet converter)
```

---

## Task 1: PM2.5 Dust Sensor Simulation (`dust_sim`)

Simulates PM2.5 dust concentration measurements (`0.0 ÷ 800.0 µg/m³`, resolution `0.1 µg/m³`) and writes `dust_sensor.csv`.

```bash
cd task_1
gcc dust_sim.c -o dust_sim
./dust_sim -n 3 -st 60 -si 10
```

- **Defaults**: `-n 1` sensor, `-st 60` seconds (`>= 10`), `-si 24` hours (`>= 1`).
- **Logs (`task1.log`)**: `Error 01` (invalid command), `Error 02` (invalid argument), `Error 03` (`dust_sensor.csv` access denied).

---

## Task 2: Sensor Data Processing & Analysis (`dust_process`)

Processes up to `10,000` data points from a sensor CSV file (defaults to `dust_sensor.csv` when omitted).

```bash
cd task_2
gcc dust_process.c -o dust_process -lm
./dust_process dust_sensor.csv
```

- **Task 2.1**: Separates outliers outside `[3.0, 550.5] µg/m³` into `dust_outlier.csv` and valid measurements into `dust_valid.csv`.
- **Task 2.2**: Computes hourly average PM2.5 concentrations, converts to AQI and Pollution Level (Table 1), and outputs `dust_aqi.csv`.
- **Task 2.3**: Computes `max`, `min` (with earliest timestamps), `mean`, and `median` (with simulation duration `hh:mm:ss`) per sensor into `dust_summary.csv`.
- **Task 2.4**: Tallies total hours at each of the 7 pollution levels per sensor into `dust_statistics.csv`.
- **Logs (`task2.log`)**: `Error 01`..`Error 06` (file access, CSV format, CLI syntax, missing/invalid row data, duplicate `(id, time)` rows, `> 10000` data rows).

---

## Task 3: Communication Protocol Hex Packet Converter (`dust_convert`)

Encodes each hourly AQI record (`dust_aqi.csv` format) into a 16-byte little-endian frame (`0xAA` start, `0x10` length, 1B ID, 4B Unix timestamp, 4B IEEE-754 float PM2.5, 2B AQI, 1B ASCII pollution code `'A'..'G'`, 1B two's-complement checksum, `0xFF` stop) written as space-separated hex bytes per line.

```bash
cd task_3
gcc dust_convert.c -o dust_convert -lm
./dust_convert dust_aqi.csv hex_packet.dat
```

- **Logs (`task3.log`)**: `Error 01`..`Error 07` (including Table 1 concentration/AQI consistency validation and read-only output `.dat` override protection).

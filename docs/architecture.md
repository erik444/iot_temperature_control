# home-iot-yocto: performance and footprint

This document records the Phase 6 measurements of the system. Each table gives the command that made the numbers.
You can use the same commands to measure again.

Measurement date: 2026-12-13 and 2026-12-14.

## System overview

| Part | Hardware | Software |
|---|---|---|
| Sensor node 1 | ESP32-S3, 2 MB flash, CPU clock 160 MHz | C firmware on ESP-IDF v5.5 and FreeRTOS. Reads a BMP280 or BME280 sensor over I2C. Publishes with MQTT over TLS. |
| Sensor node 2 and hub | Raspberry Pi 2 (ARMv7, 4 cores, 1 GB RAM) | Yocto image (Poky, kernel 6.18). Kernel driver for a BMP280 or BME280 sensor, a publisher, the mosquitto broker, and the web dashboard (Python). |

Data flow: sensor -> MQTT (port 8883, mutual TLS) -> mosquitto on the Pi2 -> web backend -> SQLite and a WebSocket -> browser.

## Abbreviations

| Abbreviation | Meaning |
|---|---|
| RSS | Resident set size: the RAM that a process uses, including shared libraries |
| PSS | Proportional set size: RSS, with each shared page divided by the number of processes that use it |
| mTLS | Mutual TLS: the server and the client each show a certificate |
| IRAM | Instruction RAM of the ESP32 |
| DIRAM | RAM of the ESP32 that the CPU can use for data and instructions |

## 1. ESP32 sensor node

### 1.1 Flash and RAM size

Command: `idf.py size`, `idf.py size-components`, `idf.py size-files` (in `esp32-sensor-node/`).

| Item | Bytes |
|---|---|
| App binary | 961,056 |
| App partition | 1,048,576 |
| Free in the app partition | 87,520 (8%) |
| Flash code (.text) | 696,338 |
| Flash data (.rodata) | 146,016 |
| DIRAM used | 119,639 of 341,760 (35%) |
| IRAM used | 16,384 of 16,384 (100%) |

Largest parts of the binary (bytes in the ELF file):

| Component | Bytes |
|---|---|
| WiFi stack (libnet80211) | 144,336 |
| TCP/IP stack (lwIP) | 103,615 |
| libmbedcrypto | 79,781 |
| wpa_supplicant | 65,399 |
| libpp (WiFi) | 64,007 |
| libc | 60,765 |
| libphy | 35,504 |
| libmbedtls | 30,081 |
| FreeRTOS | 21,932 |
| MQTT client | 14,342 |
| **Our application code (libmain), with the certificates** | **8,467** |

Findings:
- WiFi, TCP/IP and TLS make up about 75% of the binary. Our application code is about 1%.
- About 85 KB of .rodata are constant strings, mostly log and format strings.
  `idf.py size-components` shows this block as `libesp_app_format.a`.
  The reason is in the map file: the linker merges all strings into the first `.str1.4` section, and that section belongs to `esp_app_desc.c`.

### 1.2 Timing

Code: `main/perf.c`. The code records the time with `esp_timer_get_time()` (µs) and the CPU cycles with `esp_cpu_get_cycle_count()`.
Each core has its own cycle counter. Thus the code records the core at the start and at the end.
A sample with a core change has no valid cycle value.
The firmware logs one summary (minimum, average, maximum) for each 60 samples.

Command: flash the firmware, then read the serial output for 10 minutes (10 windows of 60 samples).

| Operation | Minimum | Average | Maximum | CPU cycles (typical) |
|---|---|---|---|---|
| I2C burst read (6 bytes) | 934 µs | 936-955 µs | 1,732 µs | about 150,000 |
| MQTT publish call (QoS 0, mTLS client) | 2,737 µs | 3,160-3,255 µs | 4,185 µs | about 505,000 |

In 10 minutes: no restart, no warnings, and no core changes.
The publish time is the time of the `esp_mqtt_client_publish()` call. It is not the time until the broker receives the message.

### 1.3 Heap and stack

Code: `perf_log_system()` in `main/perf.c` logs `esp_get_free_heap_size()`, `esp_get_minimum_free_heap_size()`,
`heap_caps_get_largest_free_block()` and `uxTaskGetStackHighWaterMark()` for each task, every 30 s.

| Heap | Bytes |
|---|---|
| Free | 214,904 |
| Minimum free since boot | 207,800 |
| Largest free block | 167,936 |

| Task | Minimum free stack (bytes) |
|---|---|
| ipc0, ipc1 | 528 |
| IDLE0, IDLE1 | 688 |
| sys_evt (before the change) | 592 |
| **sys_evt (after the change)** | **1,360** |
| communication_task | 1,632 |
| sensor_task | 1,844 |
| tiT (lwIP) | 1,880 |
| output_task | 2,016 |
| mqtt_task | 2,932 |
| esp_timer | 3,024 |
| wifi | 3,440 |

Our three tasks each have 4,096 bytes of stack and use about 50% of it.

## 2. Raspberry Pi 2

### 2.1 Image size for each phase

Command: `buildhistory` in the Yocto build (`IMAGESIZE` in `image-info.txt`, package list in `installed-package-names.txt`).

| Build | Phase | Image size (KiB) | Packages |
|---|---|---|---|
| 20261016 | 2: first boot | 9,592 | 30 |
| 20261112 | 3: mosquitto, kernel module | 15,084 | 54 |
| 20261202 | 3: publisher | 23,660 | 63 |
| 20261207184448 | 4: TLS, chrony | 24,428 | 69 |
| 20261207211703 | firewall | 26,216 | 85 |
| 20261208135147 | 5: web dashboard, IPv6 | 63,428 | 143 |
| **20261214150941** | **6: final image** | **62,212** | **136** |

### 2.2 Largest packages in the final image

Command: `buildhistory/images/raspberrypi2/glibc/core-image-minimal/installed-package-sizes.txt`.

| Package | KiB |
|---|---|
| All python3-* packages | 25,101 |
| python3-core (part of the line above) | 9,832 |
| Kernel image (zImage) | 8,167 |
| libpython3.14 | 3,700 |
| libcrypto3 (OpenSSL) | 2,902 |
| libc6 | 1,779 |
| libsqlite3 | 894 |
| home-iot-web (our backend and frontend) | 263 |
| pi-sensor-publisher (our code) | 10 |
| pi-sensor kernel module (our code, xz) | 3 |

Python and its libraries use about 29 MB of the 55 MB of packages. The web dashboard (Phase 5) made the image 2.4 times larger.

### 2.3 Our own binaries

Command: `size` (GNU binutils) on the files from the rootfs archive. `/proc/modules` on the Pi2.

| File | File size | text | data | bss |
|---|---|---|---|---|
| `pi-sensor.ko` (kernel module) | 10,280 bytes (2,904 as .ko.xz) | 3,583 | 900 | 4 |
| `pi-sensor-publisher` | 9,620 bytes | 4,664 | 472 | 4 |

The loaded module uses 12,288 bytes of kernel memory (3 pages), from `/proc/modules`.

### 2.4 RAM at runtime

Command: `/proc/<pid>/smaps_rollup` (Rss, Pss) for each process, and `free`, after 10 minutes.

| Item | Value |
|---|---|
| RAM used, full system | 48,388 kB of 942,468 kB (5%) |
| Web backend (python3), PSS | 23,513 kB |
| mosquitto, PSS | 3,496 kB |
| pi-sensor-publisher, PSS | 1,310 kB |
| udevd, PSS | 921 kB |
| chronyd, PSS | 554 kB |
| avahi-daemon, PSS | 497 kB |

Backend memory over 30 minutes (final image, one sample each minute, uptime 14.6 to 44.9 minutes):

| Uptime | RSS (kB) | PSS (kB) |
|---|---|---|
| 14.6 min | 27,244 | 24,530 |
| 20.7 min | 27,436 | 24,722 |
| 44.9 min | 27,712 | 24,997 |

The RSS increased by about 470 kB, mostly in the first 10 minutes. The measurement shows no memory leak.
A 24-hour measurement is a better test for a slow leak.

### 2.5 CPU use

Command: `utime + stime` from `/proc/<pid>/stat`, two samples 315 s apart. The values are percent of one core (the Pi2 has 4 cores).

| Process | CPU (idle system) |
|---|---|
| Web backend (python3) | 2.63% |
| mosquitto | 0.21% |
| pi-sensor-publisher | 0.11% |
| avahi-daemon | 0.06% |
| Load average | 0.08 |

Command: `perf stat -p <pid> -- sleep 30` and `perf record -F 499 -g -p <pid> -- sleep 60` (temporary image with perf).

| Measurement | Result |
|---|---|
| Backend, idle, 30 s | 1.3% of one core. 0.23 instructions per cycle. 30.9% branch misses. |
| Backend, 150 dashboard requests in 60 s | about 7% of one core (2,190 samples at 499 Hz) |

CPU time of the backend under load, by library (self time):

| Library | Share |
|---|---|
| libpython (the Python interpreter) | 57.7% |
| Linux kernel | 21.0% |
| libsqlite3 | 11.1% |
| libc | 5.0% |
| ld-linux (thread-local storage lookups) | 2.5% |
| _asyncio | 1.0% |

Findings:
- The Python interpreter uses most of the CPU time. The high branch-miss rate is typical of the interpreter loop.
- In the idle state, most of the kernel time is for SD card writes (`mmc_*` functions, CRC of the ext4 journal).
- `python3 -X perf` (Python function names in perf) does not work on the Pi2.
  CPython has this feature only on x86-64 and AArch64. The Pi2 is ARMv7 (32-bit). Use cProfile for Python function names.
- libpython in the image has no debug symbols. Thus perf shows some native function names incorrectly (the nearest exported symbol).

### 2.6 Sensor read in the kernel driver

Command: ftrace `function_graph` on `pi_sensor_read` for 30 s (`/sys/kernel/tracing`, `set_graph_function`, `max_graph_depth 3`).

| Driver version | Minimum | Median | Maximum | Sleep during the conversion |
|---|---|---|---|---|
| Before: `msleep(10)` | 14.9 ms | 18.9 ms | 19.7 ms | 12.2-16.6 ms |
| **After: `usleep_range(7000, 8000)`** | **10.8 ms** | **10.9 ms** | **11.9 ms** | 8.1-8.4 ms |

One I2C transfer (`i2c_smbus_xfer`) takes 509-977 µs (median 709 µs).
The ESP32 reads the same sensor type in about 940 µs. Thus the I2C time is the same on the two boards.

### 2.7 Boot time

Command: `dmesg` time stamps, and the start time of each process (field 22 of `/proc/<pid>/stat`). Clean reboot.

| Event | Seconds after the kernel start |
|---|---|
| init starts | 3.86 |
| `/dev/pi-sensor` exists | 4.94 |
| Ethernet link up | 8.83 |
| All daemons started | 10.6-11.0 |
| Web backend "started" log line | about 16.4 |

From the `reboot` command on the Mac to the first dashboard answer: 25-26 s.
After a power cut, init starts at 4.89 s, because the kernel must recover the ext4 file system.

## 3. Latency and API times

### 3.1 End-to-end latency

Command: a Python script on the Mac. The script subscribes to MQTT on port 8883 (test-client certificate) and opens the dashboard WebSocket (`ws://10.0.0.65/ws/live`).
It pairs each WebSocket message with the MQTT message that has the same value. One clock (the Mac) measures the two times. Duration: 120 s.

| Node | Median | 95th percentile | Maximum |
|---|---|---|---|
| esp32-sensor-node | 2.9 ms | 4.3 ms | 11.2 ms |
| pi2-sensor-node | 2.1 ms | 3.2 ms | 9.3 ms |

The value is the extra time for the path broker -> backend -> WebSocket, compared with a direct MQTT subscriber.
In 3 or 4 of 120 messages, the WebSocket message arrived first.

### 3.2 API response time

Command: `curl -s -o /dev/null -w "%{time_total}"` from the Mac, 5 calls each.

| Request | Before Phase 6 | After Phase 6 |
|---|---|---|
| `/` (dashboard page) | 27 ms | 25-44 ms |
| `/api/nodes` | **390 ms** | **23-29 ms** |
| `/api/health` | 52 ms | 25 ms |
| `/api/history?hours=1` | 31 ms | not measured again |
| `/api/history?hours=168` (11.6 kB) | 47 ms | not measured again |

The `/api/nodes` change is in section 4.

## 4. Changes in Phase 6 (each with before and after numbers)

| Change | Before | After | Test |
|---|---|---|---|
| Remove xauth and 6 X11 libraries from the image (`BAD_RECOMMENDATIONS += "xauth"`). Dropbear recommends xauth for X11 forwarding. The Pi2 has no display. | 63,428 KiB, 143 packages | 62,212 KiB, 136 packages | SSH works. The manifest has no libx11. |
| Query for the latest reading of each node (`latest_per_node` in `webapp/backend/database.py`). The old `GROUP BY node` query read each row. The new query finds each node with one index search (skip scan). | 348 ms with 96,433 rows | 0.3 ms | `tests/test_database.py`: same result, empty table, query plan has no full table scan |
| Sensor driver: `usleep_range(7000, 8000)` in place of `msleep(10)`. `msleep` rounds up to the timer tick, so 10 ms became 12-17 ms. The BMP280 needs at most 6.4 ms for one temperature conversion. | median 18.9 ms | median 10.9 ms | ftrace. Values are plausible on both nodes. |
| ESP32: sys_evt task stack 2,304 -> 3,072 bytes (`CONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE`). This task runs our WiFi event handlers. | 592 bytes free | 1,360 bytes free | 10-minute run, no restart |
| ESP32: `perf.c` records CPU cycles, heap and stack, and the reset cause at boot | µs only | µs, cycles, heap, stack | Serial log |

Bug that we found and fixed during the work: `xTaskGetHandle("communication_task")` stopped the ESP32 with an assert.
FreeRTOS keeps only 15 characters of a task name. `perf.c` now cuts the name before the lookup.

## 5. Possible savings (not applied)

These changes can make the system smaller or faster. Each one changes behavior or has a risk. Thus we did not apply them.

| Idea | Expected effect | Risk or cost |
|---|---|---|
| Remove the `.py` files where a `.pyc` file exists | about 10 MB less in the image | Error messages (tracebacks) do not show the source lines |
| A smaller kernel configuration | part of the 8 MB zImage | Much test work. Features can stop. |
| Lower maximum log level on the ESP32 (`CONFIG_LOG_MAXIMUM_LEVEL`) | part of the 85 KB of strings | Less information in the serial log |
| Larger ESP32 app partition (the flash has 2 MB) | more free space for new code | New partition table. Not necessary now (8% free). |
| `/api/health` without `COUNT(*)` on all readings | constant time; now the time increases with the number of rows | The dashboard shows the exact number of rows |
| Backend in a compiled language | less CPU and RAM than Python | A full rewrite |

## 6. Regression test of the final image

Image `core-image-minimal-raspberrypi2.rootfs-20261214150941.wic`, flashed on 2026-12-14. All tests passed.

| Test | Command | Result |
|---|---|---|
| Client with a valid certificate | `mosquitto_sub -p 8883 --cafile ca.crt --cert test-client.crt --key test-client.key -t '#'` | Receives the messages of the two nodes |
| Client without a certificate | the same command without `--cert` and `--key` | Rejected |
| Certificate from a different CA | a self-signed certificate | Rejected |
| Plain MQTT from the network | `mosquitto_sub -p 1883` | No answer (the firewall drops the packets) |
| Server certificate | `openssl s_client -connect 10.0.0.65:8883 -CAfile ca.crt -verify_ip 10.0.0.65` | Return code 0 |
| ESP32 | mosquitto log | Connects as esp32-sensor-node and publishes |
| Pi2 publisher | `/var/log/messages` | Connected to the local broker |
| Port scan IPv4, ports 1-10000 | TCP connect scan (Python script) | Open: 22, 80, 8080, 8883. All other ports: no answer |
| Port scan IPv6 (link-local), ports 1-10000 | TCP connect scan, 16 connections at a time | Open: 22, 80, 8080. All other ports: no answer |
| Dashboard by name | `curl http://raspberrypi2.local/` | 0.29 s for the first request, then 0.03 s |
| Time sync | `chronyc tracking` | Synchronized, error 0.6 ms |
| Data after a reboot | `/api/health` before and after `reboot` | 5,440 rows before, 5,442 rows after. No data lost. |

Notes:
- With 256 connections at a time, the IPv6 scan gave incorrect results (open ports showed as closed). With 16 connections at a time, the result was correct.
- The system log goes to the file `/var/log/messages`. Thus `logread` has no data. Use `grep` on the file.
- After a power cut, the Pi2 can make a new SSH host key. A clean reboot keeps the key. Phase 8 (threat analysis) examines this finding.

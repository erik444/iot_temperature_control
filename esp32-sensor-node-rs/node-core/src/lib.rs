//! Sensor node logic without hardware access.
//!
//! The firmware reads and writes the hardware. This crate only converts, calculates and controls.
//! The tests run on the Mac, not on the ESP32. Run all tests from the repository root:
//!
//! ```text
//! cargo +stable test --manifest-path esp32-sensor-node-rs/node-core/Cargo.toml
//! ```
//!
//! Do not run the command in `esp32-sensor-node-rs/`. There, `.cargo/config.toml` sets the ESP32 target.

// The crate uses no part of `std`, so it also works in `no_std` firmware.
// The test harness needs `std`, so the attribute applies only outside tests.
// A crate-level attribute must be in lib.rs. The modules cannot set it.
#![cfg_attr(not(test), no_std)]

pub mod bmp280; // src/bmp280.rs: BMP280 and BME280 temperature calculation
pub mod cooling_fan; // src/cooling_fan.rs: SpeedOutput trait, CoolingFan, FanError
pub mod dial; // src/dial.rs: raw ADC to percent, average, spread, DialPosition
pub mod pwm; // src/pwm.rs: percent to duty and duty to percent
pub mod tach; // src/tach.rs: tachometer pulses to RPM

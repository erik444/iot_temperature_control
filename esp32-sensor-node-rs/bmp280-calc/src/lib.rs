//! Temperature calculation for the Bosch BMP280 and BME280 sensors.
//!
//! This crate does not access hardware. It only converts bytes and calculates.
//! The firmware reads the bytes over I2C and gives them to this crate.
//! The tests run on the Mac, not on the ESP32. Run them from the repository root:
//!
//! ```text
//! cargo +stable test --manifest-path esp32-sensor-node-rs/bmp280-calc/Cargo.toml
//! ```
//!
//! Run the command from the repository root, not from `esp32-sensor-node-rs/`.
//! In `esp32-sensor-node-rs/`, the `.cargo/config.toml` file sets the ESP32 target.

// The crate uses no part of `std`, so it also works in `no_std` firmware.
// The test harness needs `std`, so the attribute applies only outside tests.
#![cfg_attr(not(test), no_std)]

/// Factory calibration of the temperature sensor. The names are from the Bosch datasheet.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Calibration {
    pub dig_t1: u16,
    pub dig_t2: i16,
    pub dig_t3: i16,
}

impl Calibration {
    /// Make the calibration from the 6 bytes at register 0x88.
    /// The sensor stores each value little-endian: low byte first.
    pub fn from_bytes(b: &[u8; 6]) -> Self {
        Calibration {
            dig_t1: u16::from_le_bytes([b[0], b[1]]),
            dig_t2: i16::from_le_bytes([b[2], b[3]]),
            dig_t3: i16::from_le_bytes([b[4], b[5]]),
        }
    }

    /// Calculate the temperature in °C from the raw value `adc_t`.
    /// This is the double-precision formula from the Bosch datasheet (BMP280, section 8.1).
    /// It is the same formula as compensate_temperature() in the C firmware.
    pub fn compensate_temperature(&self, adc_t: i32) -> f64 {
        let adc_t = f64::from(adc_t);
        let t1 = f64::from(self.dig_t1);
        let t2 = f64::from(self.dig_t2);
        let t3 = f64::from(self.dig_t3);

        let var1 = (adc_t / 16384.0 - t1 / 1024.0) * t2;
        let d = adc_t / 131072.0 - t1 / 8192.0;
        let var2 = d * d * t3;
        (var1 + var2) / 5120.0
    }
}

/// Make the 20-bit raw temperature from the 3 bytes at 0xFA (MSB), 0xFB (LSB) and 0xFC (XLSB).
/// Only the upper 4 bits of the XLSB byte are data.
pub fn raw_temperature(b: &[u8; 3]) -> i32 {
    (i32::from(b[0]) << 12) | (i32::from(b[1]) << 4) | (i32::from(b[2]) >> 4)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The example calibration from the Bosch BMP280 datasheet.
    const DATASHEET: Calibration = Calibration {
        dig_t1: 27504,
        dig_t2: 26435,
        dig_t3: -1000,
    };

    #[test]
    fn datasheet_example_gives_25_08_degrees() {
        let t = DATASHEET.compensate_temperature(519_888);
        // Compare floating-point values with a tolerance, never with ==.
        assert!((t - 25.08).abs() < 0.01, "got {t}");
    }

    #[test]
    fn calibration_bytes_are_little_endian() {
        // The datasheet values as the sensor sends them: low byte first.
        let bytes = [0x70, 0x6B, 0x43, 0x67, 0x18, 0xFC];
        assert_eq!(Calibration::from_bytes(&bytes), DATASHEET);
    }

    #[test]
    fn raw_temperature_uses_20_bits() {
        // 519888 = 0x7EED0: MSB 0x7E, LSB 0xED, upper half of XLSB 0x0.
        assert_eq!(raw_temperature(&[0x7E, 0xED, 0x00]), 519_888);
        // The lower 4 bits of XLSB are not data.
        assert_eq!(raw_temperature(&[0x7E, 0xED, 0x0F]), 519_888);
        // The largest 20-bit value.
        assert_eq!(raw_temperature(&[0xFF, 0xFF, 0xF0]), 0xF_FFFF);
    }

    #[test]
    fn board_calibration_gives_room_temperature() {
        // Calibration of the BMP280 on this board (step 4b). 510000 is a typical raw value.
        let board = Calibration {
            dig_t1: 28529,
            dig_t2: 26267,
            dig_t3: 50,
        };
        let t = board.compensate_temperature(510_000);
        assert!((0.0..50.0).contains(&t), "got {t}");
    }
}

//! Temperature sensor: BME280 or BMP280 over I2C.
//! The module finds the sensor, reads its calibration, and measures the temperature.
//! The module `node_core::bmp280` does the calculation. This module does only the I2C transfers.

use std::fmt;
use std::thread::sleep;
use std::time::Duration;

use node_core::bmp280::{raw_temperature, Calibration};
use esp_idf_svc::hal::delay::TickType;
use esp_idf_svc::hal::gpio::{InputPin, OutputPin};
use esp_idf_svc::hal::i2c::{I2c, I2cConfig, I2cDriver};
use esp_idf_svc::hal::units::FromValueType;
use esp_idf_svc::sys::EspError;

// The sensor address depends on the SDO pin: 0x76 when SDO is low, 0x77 when SDO is high.
const ADDR_LOW: u8 = 0x76;
const ADDR_HIGH: u8 = 0x77;

// Chip IDs in register REG_CHIP_ID.
const BME280_CHIP_ID: u8 = 0x60;
const BMP280_CHIP_ID: u8 = 0x58;

// Registers. The BME280 has more registers for humidity. The BMP280 on this board does not.
const REG_CALIB_T: u8 = 0x88; // 6 bytes: dig_T1..dig_T3
const REG_CHIP_ID: u8 = 0xD0;
const REG_RESET: u8 = 0xE0;
const REG_STATUS: u8 = 0xF3;
const REG_CTRL_MEAS: u8 = 0xF4;
const REG_PRESS_MSB: u8 = 0xF7; // 6 bytes: pressure (3), then temperature (3)

// Register values.
const RESET_CMD: u8 = 0xB6;
// Temperature oversampling x1 (bits 7-5), pressure oversampling x1 (bits 4-2), forced mode (bits 1-0).
// The result is 0x25, the same value as in the C firmware.
const CTRL_MEAS_FORCED_X1: u8 = (0b001 << 5) | (0b001 << 2) | 0b01;
// Bit 3 of REG_STATUS is 1 while a measurement runs.
const STATUS_MEASURING: u8 = 0x08;

// Timing. The datasheet gives 2 ms after a reset, and at most 6.4 ms for one measurement at x1.
const RESET_DELAY_MS: u64 = 10;
const POLL_ATTEMPTS: u32 = 10;
const POLL_DELAY_MS: u64 = 10;
const I2C_TIMEOUT_MS: u64 = 1000;

/// The type of sensor on the bus. Only the BME280 measures humidity.
#[derive(Debug, Clone, Copy)]
pub enum Chip {
    Bme280,
    Bmp280,
}

/// The errors of this module.
#[derive(Debug)]
pub enum SensorError {
    /// An I2C transfer failed. The ESP-IDF error is inside.
    I2c(EspError),
    /// No BME280 or BMP280 answered at 0x76 or 0x77.
    NotFound,
    /// The measurement did not end in POLL_ATTEMPTS * POLL_DELAY_MS.
    Timeout,
}

/// The `?` operator uses this conversion: it changes an EspError into a SensorError.
impl From<EspError> for SensorError {
    fn from(e: EspError) -> Self {
        SensorError::I2c(e)
    }
}

/// Text for log messages: `{e}` uses this function.
impl fmt::Display for SensorError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            SensorError::I2c(e) => write!(f, "I2C error: {e}"),
            SensorError::NotFound => write!(f, "no BME280 or BMP280 at 0x76 or 0x77"),
            SensorError::Timeout => write!(f, "the measurement did not end in time"),
        }
    }
}

/// Marks SensorError as an error type. anyhow needs this trait.
impl std::error::Error for SensorError {}

pub struct TemperatureSensor<'d> {
    i2c: I2cDriver<'d>,
    addr: u8,
    chip: Chip,
    calibration: Calibration,
}

impl<'d> TemperatureSensor<'d> {
    /// Like temperature_sensor_init(): start the I2C bus at 100 kHz, find the sensor,
    /// reset it, and read its calibration.
    pub fn new(
        i2c: impl I2c + 'd,
        sda: impl InputPin + OutputPin + 'd,
        scl: impl InputPin + OutputPin + 'd,
    ) -> Result<Self, SensorError> {
        let config = I2cConfig::new().baudrate(100.kHz().into());
        let mut i2c = I2cDriver::new(i2c, sda, scl, &config)?;

        let mut found: Option<(u8, Chip)> = None;
        for addr in [ADDR_LOW, ADDR_HIGH] {
            if let Some(chip) = probe(&mut i2c, addr) {
                log::info!("{chip:?} found at address 0x{addr:02X}");
                found = Some((addr, chip));
                break;
            }
        }
        let (addr, chip) = found.ok_or(SensorError::NotFound)?;

        // From here on, the sensor exists. Make the struct and use its methods.
        // The calibration is a placeholder until read_calibration() replaces it.
        let mut sensor = TemperatureSensor {
            i2c,
            addr,
            chip,
            calibration: Calibration::from_bytes(&[0; 6]),
        };

        // Soft reset: the sensor starts from a known state, as in the C firmware.
        sensor.write_reg(REG_RESET, RESET_CMD)?;
        sleep(Duration::from_millis(RESET_DELAY_MS));

        sensor.calibration = sensor.read_calibration()?;
        log::info!("{:?}", sensor.calibration);

        Ok(sensor)
    }

    /// The type of sensor that `new` found.
    pub fn chip(&self) -> Chip {
        self.chip
    }

    /// The I2C address of the sensor.
    pub fn addr(&self) -> u8 {
        self.addr
    }

    /// Like temperature_sensor_handler(): start one measurement in forced mode,
    /// wait until it ends, read the raw value, and calculate the temperature in °C.
    pub fn read_temperature(&mut self) -> Result<f64, SensorError> {
        // Forced mode: the sensor makes one measurement and then goes back to sleep mode.
        self.write_reg(REG_CTRL_MEAS, CTRL_MEAS_FORCED_X1)?;
        self.wait_for_measurement()?;

        // One burst read for pressure and temperature, so both come from the same measurement.
        let mut buf = [0u8; 6];
        self.read_reg(REG_PRESS_MSB, &mut buf)?;

        // Bytes 3..6 are the temperature: 0xFA (MSB), 0xFB (LSB), 0xFC (XLSB).
        let adc_t = raw_temperature(&[buf[3], buf[4], buf[5]]);
        log::debug!("Raw temperature: {adc_t}");

        Ok(self.calibration.compensate_temperature(adc_t))
    }

    /// Read the 6 calibration bytes and convert them.
    fn read_calibration(&mut self) -> Result<Calibration, SensorError> {
        let mut buf = [0u8; 6];
        self.read_reg(REG_CALIB_T, &mut buf)?;
        Ok(Calibration::from_bytes(&buf))
    }

    /// Read the status register until the measuring bit is 0.
    fn wait_for_measurement(&mut self) -> Result<(), SensorError> {
        for _ in 0..POLL_ATTEMPTS {
            let mut status = [0u8; 1];
            self.read_reg(REG_STATUS, &mut status)?;
            if (status[0] & STATUS_MEASURING) == 0 {
                return Ok(());
            }
            sleep(Duration::from_millis(POLL_DELAY_MS));
        }
        Err(SensorError::Timeout)
    }

    /// Read `buf.len()` bytes, starting at register `reg`.
    fn read_reg(&mut self, reg: u8, buf: &mut [u8]) -> Result<(), SensorError> {
        self.i2c.write_read(self.addr, &[reg], buf, i2c_timeout())?;
        Ok(())
    }

    /// Write one byte to register `reg`.
    fn write_reg(&mut self, reg: u8, value: u8) -> Result<(), SensorError> {
        self.i2c.write(self.addr, &[reg, value], i2c_timeout())?;
        Ok(())
    }
}

/// The I2C timeout in FreeRTOS ticks.
fn i2c_timeout() -> u32 {
    TickType::new_millis(I2C_TIMEOUT_MS).into()
}

/// Read the chip ID at `addr`.
/// Returns Some(chip) for a BME280 or a BMP280.
/// Returns None if no device answers, or if the chip ID is different.
fn probe(i2c: &mut I2cDriver, addr: u8) -> Option<Chip> {
    let mut buf = [0u8; 1];

    if let Err(e) = i2c.write_read(addr, &[REG_CHIP_ID], &mut buf, i2c_timeout()) {
        log::debug!("No answer at 0x{addr:02X}: {e}");
        return None;
    }

    match buf[0] {
        BME280_CHIP_ID => Some(Chip::Bme280),
        BMP280_CHIP_ID => Some(Chip::Bmp280),
        other => {
            log::warn!(
                "Device at 0x{addr:02X} has chip ID 0x{other:02X}, \
                 expected 0x{BME280_CHIP_ID:02X} (BME280) or 0x{BMP280_CHIP_ID:02X} (BMP280)"
            );
            None
        }
    }
}

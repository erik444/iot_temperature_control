//! Temperature sensor: BME280 or BMP280 over I2C.
//! Step 4a: find the sensor and read its chip ID.

use std::fmt;

use esp_idf_svc::hal::delay::TickType;
use esp_idf_svc::hal::gpio::{InputPin, OutputPin};
use esp_idf_svc::hal::i2c::{I2c, I2cConfig, I2cDriver};
use esp_idf_svc::hal::units::FromValueType;
use esp_idf_svc::sys::EspError;

// The sensor address depends on the SDO pin: 0x76 when SDO is low, 0x77 when SDO is high.
const ADDR_LOW: u8 = 0x76;
const ADDR_HIGH: u8 = 0x77;

const REG_CHIP_ID: u8 = 0xD0;
const BME280_CHIP_ID: u8 = 0x60;
const BMP280_CHIP_ID: u8 = 0x58;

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
        }
    }
}

/// Marks SensorError as an error type. anyhow needs this trait.
impl std::error::Error for SensorError {}

pub struct TemperatureSensor<'d> {
    // Step 4b reads the calibration data with this driver. Remove the allow attribute then.
    #[allow(dead_code)]
    i2c: I2cDriver<'d>,
    addr: u8,
    chip: Chip,
}

impl<'d> TemperatureSensor<'d> {
    /// Like temperature_sensor_init(): start the I2C bus at 100 kHz and find the sensor.
    pub fn new(
        i2c: impl I2c + 'd,
        sda: impl InputPin + OutputPin + 'd,
        scl: impl InputPin + OutputPin + 'd,
    ) -> Result<Self, SensorError> {
        let config = I2cConfig::new().baudrate(100.kHz().into());
        let mut i2c = I2cDriver::new(i2c, sda, scl, &config)?;

        for addr in [ADDR_LOW, ADDR_HIGH] {
            if let Some(chip) = probe(&mut i2c, addr) {
                log::info!("{chip:?} found at address 0x{addr:02X}");
                return Ok(TemperatureSensor { i2c, addr, chip });
            }
        }
        Err(SensorError::NotFound)
    }

    /// The type of sensor that `new` found.
    pub fn chip(&self) -> Chip {
        self.chip
    }

    /// The I2C address of the sensor.
    pub fn addr(&self) -> u8 {
        self.addr
    }

    /// Step 4c and 4d: start a measurement and calculate the temperature in °C.
    #[allow(dead_code)]
    pub fn read_temperature(&mut self) -> Result<f64, SensorError> {
        todo!("step 4c")
    }
}

/// Read the chip ID at `addr`.
/// Returns Some(chip) for a BME280 or a BMP280.
/// Returns None if no device answers, or if the chip ID is different.
fn probe(i2c: &mut I2cDriver, addr: u8) -> Option<Chip> {
    let mut buf = [0u8; 1];
    let timeout = TickType::new_millis(I2C_TIMEOUT_MS).into();

    if let Err(e) = i2c.write_read(addr, &[REG_CHIP_ID], &mut buf, timeout) {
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

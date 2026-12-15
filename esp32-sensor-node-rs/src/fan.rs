//! Cooling fan: PWM output on one GPIO, driven by the LEDC peripheral.
//! The settings are the same as in the C firmware: 25 kHz, 10-bit duty.

use std::fmt;

use esp_idf_svc::hal::gpio::OutputPin;
use esp_idf_svc::hal::ledc::config::TimerConfig;
use esp_idf_svc::hal::ledc::{
    LedcChannel, LedcDriver, LedcTimer, LedcTimerDriver, LowSpeed, Resolution,
};
use esp_idf_svc::hal::units::FromValueType;
use esp_idf_svc::sys::EspError;
use pwm_calc::{duty_to_percent, percent_to_duty};

// 25 kHz is the standard PWM frequency for PC fans (Intel specification).
const PWM_FREQUENCY_HZ: u32 = 25_000;
// The resolution sets the maximum duty: 10 bit gives 1024 in esp-idf-hal.
const PWM_RESOLUTION: Resolution = Resolution::Bits10;

/// The errors of this module.
#[derive(Debug)]
pub enum FanError {
    /// The LEDC driver failed. The ESP-IDF error is inside.
    Pwm(EspError),
    /// The speed is not in 0..=100 percent. The value from the caller is inside.
    OutOfRange(f32),
}

/// The `?` operator uses this conversion: it changes an EspError into a FanError.
impl From<EspError> for FanError {
    fn from(e: EspError) -> Self {
        FanError::Pwm(e)
    }
}

/// Text for log messages: `{e}` uses this function.
impl fmt::Display for FanError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            FanError::Pwm(e) => write!(f, "PWM error: {e}"),
            FanError::OutOfRange(p) => write!(f, "fan speed {p} % is not in 0..=100"),
        }
    }
}

/// Marks FanError as an error type. anyhow needs this trait.
impl std::error::Error for FanError {}

pub struct Fan<'d> {
    // Rust drops the fields in this order: first the channel, then the timer.
    pwm: LedcDriver<'d>,
    // The timer must live as long as the channel. The driver resets the timer when it is dropped.
    _timer: LedcTimerDriver<'d, LowSpeed>,
}

impl<'d> Fan<'d> {
    /// Like pwm_output_init(): configure the timer and the channel, and connect the pin.
    pub fn new(
        timer: impl LedcTimer<SpeedMode = LowSpeed> + 'd,
        channel: impl LedcChannel<SpeedMode = LowSpeed> + 'd,
        pin: impl OutputPin + 'd,
    ) -> Result<Self, FanError> {
        let timer_config = TimerConfig {
            resolution: PWM_RESOLUTION,
            frequency: PWM_FREQUENCY_HZ.Hz(),
        };
        let timer_driver = LedcTimerDriver::new(timer, &timer_config)?;

        let channel_driver = LedcDriver::new(channel, &timer_driver, pin)?;

        log::info!(
            "Fan PWM ready: {PWM_FREQUENCY_HZ} Hz, max duty {}",
            channel_driver.get_max_duty()
        );

        Ok(Fan {
            pwm: channel_driver,
            _timer: timer_driver,
        })
    }

    /// Like pwm_output_set_percent(): set the fan speed in percent (0 to 100).
    /// Returns FanError::OutOfRange for other values, also for NaN. The duty does not change then.
    pub fn set_percent(&mut self, percent: f32) -> Result<(), FanError> {
        let max = self.pwm.get_max_duty();
        let duty = percent_to_duty(percent, max).ok_or(FanError::OutOfRange(percent))?;
        self.pwm.set_duty(duty)?;

        log::info!("Fan duty {duty}/{max} ({percent} %)");
        Ok(())
    }

    /// Like pwm_output_get_percent(): the current fan speed in percent.
    /// The driver keeps the last duty value, so this function cannot fail.
    pub fn percent(&self) -> f32 {
        duty_to_percent(self.pwm.get_duty(), self.pwm.get_max_duty())
    }
}

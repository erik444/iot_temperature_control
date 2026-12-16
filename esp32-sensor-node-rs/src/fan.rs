//! Cooling fan: PWM output on one GPIO, driven by the LEDC peripheral.
//! The settings are the same as in the C firmware: 25 kHz, 10-bit duty.

use esp_idf_svc::hal::gpio::OutputPin;
use esp_idf_svc::hal::ledc::config::TimerConfig;
use esp_idf_svc::hal::ledc::PwmError; // the error type of LedcDriver (Debug, Copy)
use esp_idf_svc::hal::ledc::{
    LedcChannel, LedcDriver, LedcTimer, LedcTimerDriver, LowSpeed, Resolution,
};
use esp_idf_svc::hal::units::FromValueType;
use esp_idf_svc::sys::EspError;
use node_core::cooling_fan::{CoolingFan, FanError, SpeedOutput};

// 25 kHz is the standard PWM frequency for PC fans (Intel specification).
const PWM_FREQUENCY_HZ: u32 = 25_000;
// The resolution sets the maximum duty: 10 bit gives 1024 in esp-idf-hal.
const PWM_RESOLUTION: Resolution = Resolution::Bits10;

pub struct Fan<'d> {
    // Rust drops the fields in this order: first the fan (with the LEDC channel inside), then the timer.
    fan: CoolingFan<LedcDriver<'d>>,
    // The timer must live as long as the channel. The driver resets the timer when it is dropped.
    _timer: LedcTimerDriver<'d, LowSpeed>,
}

impl SpeedOutput for Fan<'_> {
    type Error = FanError<PwmError>;

    fn set_percent(&mut self, percent: f32) -> Result<(), Self::Error> {
        self.fan.set_percent(percent) // forward to CoolingFan
    }

    fn percent(&self) -> f32 {
        self.fan.percent()
    }
}

impl<'d> Fan<'d> {
    /// Like pwm_output_init(): configure the timer and the channel, and connect the pin.
    pub fn new(
        timer: impl LedcTimer<SpeedMode = LowSpeed> + 'd,
        channel: impl LedcChannel<SpeedMode = LowSpeed> + 'd,
        pin: impl OutputPin + 'd,
    ) -> Result<Self, EspError> {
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
            fan: CoolingFan::new(channel_driver),
            _timer: timer_driver,
        })
    }
}

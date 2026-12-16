//! Fan tachometer: the PCNT peripheral counts the pulses of the fan tach wire on one GPIO.
//! The settings are the same as in the C firmware: falling edges, 1 µs glitch filter, internal pull-up.

use std::time::{Duration, Instant};

use esp_idf_svc::hal::gpio::{AnyInputPin, InputPin};
use esp_idf_svc::hal::pcnt::config::{
    ChannelConfig, ChannelEdgeAction, GlitchFilterConfig, UnitConfig,
};
use esp_idf_svc::hal::pcnt::PcntUnitDriver;
use esp_idf_svc::sys::{esp, gpio_pullup_en, EspError};
use node_core::tach::pulses_to_rpm;

// The counter is cleared at each reading (about each second). The fan gives at most about 52 pulses
// per second (1550 RPM), so 10000 is a large safety margin. Low limit -1: the counter only counts up.
const HIGH_LIMIT: i32 = 10_000;
const LOW_LIMIT: i32 = -1;
// The filter ignores pulses shorter than 1 µs: noise from the 25 kHz PWM line near the tach wire.
const GLITCH_FILTER: Duration = Duration::from_nanos(1000);

pub struct FanTach<'d> {
    // The unit driver keeps the channel. When the driver is dropped, it deletes the channel and the unit.
    unit: PcntUnitDriver<'d>,
    // The time of the last reading. read_rpm() uses the real interval, not an assumed 1 s.
    last_read: Instant,
}

impl<'d> FanTach<'d> {
    /// Like fan_tach_init(): configure the PCNT unit, the glitch filter, the channel and the pull-up,
    /// then start the counter.
    pub fn new(pin: impl InputPin + 'd) -> Result<Self, EspError> {
        // Keep the GPIO number. add_channel() moves the pin, so it is not available after that call.
        let gpio = pin.pin();

        let mut unit = PcntUnitDriver::new(&UnitConfig {
            low_limit: LOW_LIMIT,
            high_limit: HIGH_LIMIT,
            ..Default::default()
        })?;

        unit.set_glitch_filter(Some(&GlitchFilterConfig {
            max_glitch: GLITCH_FILTER,
            ..Default::default()
        }))?;

        // Edge pin: the tach wire. No level pin: the compiler needs a type for the None (turbofish).
        // The tach output is open drain and pulls low twice per revolution:
        // rising edge = hold, falling edge = count up, as in the C firmware.
        unit.add_channel(Some(pin), None::<AnyInputPin>, &ChannelConfig::default())?
            .set_edge_action(ChannelEdgeAction::Hold, ChannelEdgeAction::Increase)?;

        // The tach wire also has an external 10 kOhm pull-up. The internal pull-up is a second layer,
        // as in the C firmware. The hal has no safe call for it here, so call ESP-IDF directly.
        // SAFETY: gpio_pullup_en() only sets one bit in the GPIO configuration of a valid pin number.
        esp!(unsafe { gpio_pullup_en(gpio.into()) })?;

        unit.enable()?;
        unit.clear_count()?;
        unit.start()?;

        log::info!("Fan tach ready: GPIO{gpio}, PCNT, falling edges");
        Ok(FanTach {
            unit,
            last_read: Instant::now(),
        })
    }

    /// Like fan_tach_handler(): read and clear the counter, and calculate the RPM.
    /// Returns None if no time has gone since the last reading.
    pub fn read_rpm(&mut self) -> Result<Option<f32>, EspError> {
        let count = self.unit.get_count()?;
        self.unit.clear_count()?;
        let now = Instant::now();
        let elapsed = now.duration_since(self.last_read);
        self.last_read = now;

        // The low limit is -1, so the count is never negative. try_from makes this sure without `as`.
        let pulses = u32::try_from(count).unwrap_or(0);
        Ok(pulses_to_rpm(pulses, elapsed))
    }
}

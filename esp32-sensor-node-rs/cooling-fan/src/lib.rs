//! Cooling fan logic. It uses only the embedded-hal PWM trait `SetDutyCycle`,
//! so it builds and tests on the Mac without hardware. Run the tests from the repository root:
//!
//! ```text
//! cargo +stable test --manifest-path esp32-sensor-node-rs/cooling-fan/Cargo.toml
//! ```

// The crate uses no part of `std`. The test harness needs `std`, so the attribute applies only outside tests.
#![cfg_attr(not(test), no_std)]

use embedded_hal::pwm::SetDutyCycle;
use pwm_calc::{duty_to_percent, percent_to_duty};

/// The errors of the cooling fan.
/// `E` is the error type of the PWM driver: `PwmError` on the ESP32, `ErrorKind` in the tests.
#[derive(Debug)]
pub enum FanError<E> {
    /// The PWM driver failed. The driver error is inside.
    Pwm(E),
    /// The speed is not in 0..=100 percent. The value from the caller is inside.
    OutOfRange(f32),
}

/// Text for log messages: `{e}` uses this function.
/// The embedded-hal PWM errors have only `Debug`, not `Display`. So the text uses `{e:?}`.
impl<E: core::fmt::Debug> core::fmt::Display for FanError<E> {
    fn fmt(&self, f: &mut core::fmt::Formatter<'_>) -> core::fmt::Result {
        match self {
            FanError::Pwm(e) => write!(f, "PWM error: {e:?}"),
            FanError::OutOfRange(p) => write!(f, "fan speed {p} % is not in 0..=100"),
        }
    }
}

/// Marks FanError as an error type. anyhow needs this trait.
/// The crate is no_std, so the trait comes from `core`, not from `std`.
impl<E: core::fmt::Debug> core::error::Error for FanError<E> {}

// No `impl<E> From<E> for FanError<E>`: it conflicts with `impl<T> From<T> for T` in core (E0119).
// Use `.map_err(FanError::Pwm)?` to change a driver error into a FanError.

/// Something whose speed can be set in percent: a fan, a pump, a fake in the tests.
/// Control logic that uses only this trait does not know the hardware.
pub trait SpeedOutput {
    /// The error type of this output. Each implementation chooses its own type.
    /// The `Debug` bound lets generic code log the error with `{e:?}`.
    type Error: core::fmt::Debug;

    /// Set the speed in percent (0 to 100).
    fn set_percent(&mut self, percent: f32) -> Result<(), Self::Error>;

    /// The last speed that was set, in percent.
    fn percent(&self) -> f32;

    /// Stop the output. This is a default method: each implementation gets it without extra code.
    /// An implementation can replace it, for example with a faster stop command.
    fn stop(&mut self) -> Result<(), Self::Error> {
        self.set_percent(0.0)
    }
}

/// A fan on a PWM output. `P` is any PWM driver that implements the embedded-hal trait
/// `SetDutyCycle`: the LEDC driver on the ESP32, or FakePwm in the tests.
pub struct CoolingFan<P: SetDutyCycle> {
    pwm: P,
    // The last duty that the driver accepted. SetDutyCycle has no getter, so the struct keeps a copy.
    // Only set_percent() changes it, and only after set_duty_cycle() succeeds.
    applied_duty_cycle: u16,
}

impl<P: SetDutyCycle> CoolingFan<P> {
    pub fn new(pwm: P) -> Self {
        Self {
            pwm,
            applied_duty_cycle: 0,
        }
    }
}

impl<P: SetDutyCycle> SpeedOutput for CoolingFan<P> {
    type Error = FanError<P::Error>;

    fn set_percent(&mut self, percent: f32) -> Result<(), Self::Error> {
        let max = self.pwm.max_duty_cycle();
        let duty = percent_to_duty(percent, u32::from(max)).ok_or(FanError::OutOfRange(percent))?;

        let duty = u16::try_from(duty).unwrap_or(max); // shadowing: the u32 `duty` becomes a u16 `duty`

        self.pwm.set_duty_cycle(duty).map_err(FanError::Pwm)?;
        self.applied_duty_cycle = duty;
        Ok(())
    }

    fn percent(&self) -> f32 {
        duty_to_percent(
            u32::from(self.applied_duty_cycle),
            u32::from(self.pwm.max_duty_cycle()),
        )
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use embedded_hal::pwm::{ErrorKind, ErrorType};

    /// 10-bit resolution: esp-idf-hal gives 1024 as the maximum duty.
    const MAX_10_BIT: u16 = 1024;

    /// A PWM without hardware. It keeps the last duty, so a test can read what CoolingFan sent.
    /// With `fail: true`, each call to set_duty_cycle() returns an error, like a broken driver.
    struct FakePwm {
        max: u16,
        duty: u16,
        fail: bool,
    }

    impl FakePwm {
        fn new() -> Self {
            FakePwm {
                max: MAX_10_BIT,
                duty: 0,
                fail: false,
            }
        }
    }

    /// The error type of the fake. ErrorKind is a ready-made PWM error type from embedded-hal.
    impl ErrorType for FakePwm {
        type Error = ErrorKind;
    }

    impl SetDutyCycle for FakePwm {
        fn max_duty_cycle(&self) -> u16 {
            self.max
        }

        fn set_duty_cycle(&mut self, duty: u16) -> Result<(), Self::Error> {
            if self.fail {
                return Err(ErrorKind::Other);
            }
            self.duty = duty;
            Ok(())
        }
    }

    #[test]
    fn idle_speed_sends_same_duty_as_c() {
        let mut fan = CoolingFan::new(FakePwm::new());
        fan.set_percent(20.0).unwrap();
        // The tests module is a child module, so it can read the private field `pwm`.
        assert_eq!(fan.pwm.duty, 205);
    }

    #[test]
    fn invalid_speed_does_not_reach_the_driver() {
        let mut fan = CoolingFan::new(FakePwm::new());
        fan.set_percent(20.0).unwrap();

        for p in [150.0, -5.0, f32::NAN] {
            let result = fan.set_percent(p);
            // FanError has no PartialEq (an f32 inside), so `matches!` checks the variant.
            assert!(matches!(result, Err(FanError::OutOfRange(_))), "value {p}");
            assert_eq!(fan.pwm.duty, 205, "the driver got a new duty for {p}");
        }
    }

    #[test]
    fn driver_error_keeps_the_old_speed() {
        let mut fan = CoolingFan::new(FakePwm::new());
        fan.set_percent(20.0).unwrap();

        fan.pwm.fail = true;
        let result = fan.set_percent(80.0);

        assert!(matches!(result, Err(FanError::Pwm(ErrorKind::Other))));
        // The copy must agree with the hardware: still 20 %, not 80 %.
        let p = fan.percent();
        assert!((p - 20.0).abs() < 0.1, "got {p}");
    }

    #[test]
    fn percent_reads_back_the_last_speed() {
        let mut fan = CoolingFan::new(FakePwm::new());
        assert_eq!(fan.percent(), 0.0);

        fan.set_percent(20.0).unwrap();
        let p = fan.percent();
        // Compare floating-point values with a tolerance, never with ==.
        assert!((p - 20.0).abs() < 0.1, "got {p}");
    }

    #[test]
    fn stop_sets_duty_to_zero() {
        let mut fan = CoolingFan::new(FakePwm::new());
        fan.set_percent(20.0).unwrap();

        // stop() is the default method of SpeedOutput. CoolingFan does not implement it.
        fan.stop().unwrap();
        assert_eq!(fan.pwm.duty, 0);
        assert_eq!(fan.percent(), 0.0);
    }
}

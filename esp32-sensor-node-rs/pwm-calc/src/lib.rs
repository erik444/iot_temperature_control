//! PWM duty calculation in percent.
//!
//! This crate does not access hardware. It only calculates.
//! The tests run on the Mac, not on the ESP32. Run them from the repository root:
//!
//! ```text
//! cargo +stable test --manifest-path esp32-sensor-node-rs/pwm-calc/Cargo.toml
//! ```

// The crate uses no part of `std`. The test harness needs `std`, so the attribute applies only outside tests.
#![cfg_attr(not(test), no_std)]

/// Convert a percent value (0 to 100) into a duty value (0 to `max_duty`).
/// Returns None if `percent` is not in 0..=100. NaN is also not in the range.
/// The calculation rounds to the nearest duty value, as the C firmware does with + 0.5f.
pub fn percent_to_duty(percent: f32, max_duty: u32) -> Option<u32> {
    // `contains` is false for NaN. The C check `p < 0 || p > 100` lets NaN through.
    if !(0.0..=100.0).contains(&percent) {
        return None;
    }
    // No `f32::from(u32)`: an f32 cannot hold each u32 without loss. So `as` is necessary.
    // `as u32` from f32 saturates in Rust. The range check above makes the result fit.
    Some((percent / 100.0 * max_duty as f32 + 0.5) as u32)
}

/// Convert a duty value into percent. Returns 0 if `max_duty` is 0.
pub fn duty_to_percent(duty: u32, max_duty: u32) -> f32 {
    if max_duty == 0 {
        return 0.0;
    }
    duty as f32 / max_duty as f32 * 100.0
}

#[cfg(test)]
mod tests {
    use super::*;

    /// 10-bit resolution: esp-idf-hal gives 1024 as the maximum duty.
    const MAX_10_BIT: u32 = 1024;

    #[test]
    fn idle_speed_gives_same_duty_as_c() {
        // C: 0.2 * 1023 + 0.5 = 205. Rust: 0.2 * 1024 + 0.5 = 205.
        assert_eq!(percent_to_duty(20.0, MAX_10_BIT), Some(205));
    }

    #[test]
    fn range_limits_are_valid() {
        assert_eq!(percent_to_duty(0.0, MAX_10_BIT), Some(0));
        assert_eq!(percent_to_duty(50.0, MAX_10_BIT), Some(512));
        assert_eq!(percent_to_duty(100.0, MAX_10_BIT), Some(MAX_10_BIT));
    }

    #[test]
    fn values_outside_the_range_are_rejected() {
        for p in [-0.1, -5.0, 100.1, 150.0, f32::NAN, f32::INFINITY, f32::NEG_INFINITY] {
            assert_eq!(percent_to_duty(p, MAX_10_BIT), None, "value {p}");
        }
    }

    #[test]
    fn duty_converts_back_to_percent() {
        let p = duty_to_percent(205, MAX_10_BIT);
        // Compare floating-point values with a tolerance, never with ==.
        assert!((p - 20.0).abs() < 0.1, "got {p}");
        assert_eq!(duty_to_percent(0, 0), 0.0);
    }
}

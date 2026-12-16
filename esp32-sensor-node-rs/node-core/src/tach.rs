//! Fan tachometer calculation: pulses in a time interval to revolutions per minute (RPM).
//!
//! This module does not access hardware. The firmware counts the pulses with the PCNT peripheral.

use core::time::Duration;

/// A PC fan gives 2 pulses for each revolution (standard for PC fans).
pub const PULSES_PER_REVOLUTION: u32 = 2;

/// Calculate the fan speed in RPM from the pulse count and the measured time interval.
/// Returns None if the interval is zero, because no speed can be calculated.
///
/// The C firmware assumes an interval of exactly 1 s. This function uses the measured interval,
/// so the result is also correct when the loop is late.
pub fn pulses_to_rpm(pulses: u32, elapsed: Duration) -> Option<f32> {
    let seconds = elapsed.as_secs_f32();
    if seconds <= 0.0 {
        return None;
    }
    let revolutions = pulses as f32 / PULSES_PER_REVOLUTION as f32;
    Some(revolutions * 60.0 / seconds)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn one_second_gives_same_rpm_as_c() {
        // C: rpm = count / 2 * 60. 52 pulses in 1 s give 1560 RPM.
        assert_eq!(pulses_to_rpm(52, Duration::from_secs(1)), Some(1560.0));
    }

    #[test]
    fn half_interval_gives_same_rpm() {
        assert_eq!(pulses_to_rpm(26, Duration::from_millis(500)), Some(1560.0));
    }

    #[test]
    fn late_loop_does_not_give_too_high_rpm() {
        // The loop came 100 ms late: 57 pulses in 1.1 s are still about 1555 RPM, not 1710.
        let rpm = pulses_to_rpm(57, Duration::from_millis(1100)).unwrap();
        assert!((rpm - 1554.5).abs() < 1.0, "got {rpm}");
    }

    #[test]
    fn stopped_fan_gives_zero() {
        assert_eq!(pulses_to_rpm(0, Duration::from_secs(1)), Some(0.0));
    }

    #[test]
    fn zero_interval_gives_none() {
        assert_eq!(pulses_to_rpm(10, Duration::ZERO), None);
    }
}

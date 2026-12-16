//! Speed dial calculation: raw ADC values to percent, averages, and the dial position.
//!
//! This module does not access hardware. The firmware reads the ADC and gives the values to this module.

/// The largest raw value of the 12-bit ADC.
pub const RAW_MAX: u16 = 4095;

/// Below this percent value, the dial is at the "off" end.
/// A potentiometer seldom gives exactly 0, so a small band at each end is necessary.
pub const OFF_BELOW_PERCENT: f32 = 2.0;
/// Above this percent value, the dial is at the "full" end.
pub const FULL_ABOVE_PERCENT: f32 = 98.0;

/// Convert a raw ADC value (0 to 4095) into percent (0 to 100), as the C firmware does.
/// A value above RAW_MAX gives 100 %.
pub fn raw_to_percent(raw: u16) -> f32 {
    // `min` clamps the value. f32::from(u16) is lossless, so `From` exists for it.
    f32::from(raw.min(RAW_MAX)) / f32::from(RAW_MAX) * 100.0
}

/// The average of the samples, rounded to the nearest integer.
/// Returns None for an empty slice, because an average of no values does not exist.
///
/// The parameter is a slice (`&[u16]`), not a `Vec<u16>`.
/// A Vec, an array, or a part of a Vec can be the argument, without a copy.
pub fn average(samples: &[u16]) -> Option<u16> {
    if samples.is_empty() {
        return None;
    }
    // Add in u64: the sum of many u16 values does not fit in a u16.
    let sum: u64 = samples.iter().map(|&s| u64::from(s)).sum();
    let count = samples.len() as u64;
    // + count / 2 rounds to the nearest integer. The average of u16 values always fits in a u16.
    u16::try_from((sum + count / 2) / count).ok()
}

/// The difference between the largest and the smallest sample: a measure of the noise.
/// Returns None for an empty slice.
pub fn spread(samples: &[u16]) -> Option<u16> {
    // max() and min() return None for an empty iterator. `?` returns that None.
    let max = samples.iter().max()?;
    let min = samples.iter().min()?;
    Some(max - min)
}

/// The position of the dial. The firmware sets the fan speed from it.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum DialPosition {
    /// The dial is at the low end. The PWM duty is 0 %.
    /// Most PWM fans do not stop at 0 % duty: they turn at their minimum speed.
    /// Only a switch in the 12 V line of the fan can stop the fan fully.
    Off,
    /// The dial is between the ends. The value is the speed in percent.
    Manual(f32),
    /// The dial is at the high end. The fan runs at full speed.
    Full,
}

impl DialPosition {
    /// Find the dial position for a percent value (0 to 100).
    pub fn from_percent(percent: f32) -> Self {
        // Match guards (`if`) compare the value. Each arm gives one variant.
        match percent {
            p if p < OFF_BELOW_PERCENT => DialPosition::Off,
            p if p > FULL_ABOVE_PERCENT => DialPosition::Full,
            p => DialPosition::Manual(p),
        }
    }

    /// The fan speed in percent for this position.
    pub fn fan_percent(self) -> f32 {
        // `match` must cover all variants. A new variant gives a compile error here.
        match self {
            DialPosition::Off => 0.0,
            DialPosition::Manual(p) => p,
            DialPosition::Full => 100.0,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn raw_ends_give_0_and_100_percent() {
        assert_eq!(raw_to_percent(0), 0.0);
        assert_eq!(raw_to_percent(RAW_MAX), 100.0);
    }

    #[test]
    fn raw_above_max_is_clamped() {
        assert_eq!(raw_to_percent(5000), 100.0);
    }

    #[test]
    fn raw_middle_gives_about_50_percent() {
        let p = raw_to_percent(2048);
        assert!((p - 50.0).abs() < 0.1, "got {p}");
    }

    #[test]
    fn average_of_no_samples_is_none() {
        assert_eq!(average(&[]), None);
    }

    #[test]
    fn average_rounds_to_nearest() {
        assert_eq!(average(&[10, 20, 30]), Some(20));
        assert_eq!(average(&[1, 2]), Some(2)); // 1.5 rounds up
        assert_eq!(average(&[1, 1, 2]), Some(1)); // 1.33 rounds down
    }

    #[test]
    fn average_of_max_values_does_not_overflow() {
        // 16 * 4095 = 65520 is near u16::MAX. Many more samples would overflow a u16 sum.
        let samples = vec![RAW_MAX; 1000];
        assert_eq!(average(&samples), Some(RAW_MAX));
    }

    #[test]
    fn spread_is_max_minus_min() {
        assert_eq!(spread(&[100, 90, 110, 105]), Some(20));
        assert_eq!(spread(&[7]), Some(0));
        assert_eq!(spread(&[]), None);
    }

    #[test]
    fn dial_ends_give_off_and_full() {
        assert_eq!(DialPosition::from_percent(0.0), DialPosition::Off);
        assert_eq!(DialPosition::from_percent(1.9), DialPosition::Off);
        assert_eq!(DialPosition::from_percent(98.1), DialPosition::Full);
        assert_eq!(DialPosition::from_percent(100.0), DialPosition::Full);
    }

    #[test]
    fn dial_middle_is_manual() {
        assert_eq!(DialPosition::from_percent(50.0), DialPosition::Manual(50.0));
    }

    #[test]
    fn fan_percent_for_each_position() {
        assert_eq!(DialPosition::Off.fan_percent(), 0.0);
        assert_eq!(DialPosition::Manual(42.0).fan_percent(), 42.0);
        assert_eq!(DialPosition::Full.fan_percent(), 100.0);
    }
}

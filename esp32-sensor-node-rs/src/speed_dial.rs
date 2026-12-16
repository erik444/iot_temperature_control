//! Speed dial: a potentiometer on GPIO1, read by ADC1 channel 0 in oneshot mode.
//! The settings are the same as in the C firmware: 12 dB attenuation (0 to about 3.1 V), 12 bit, curve calibration.

use esp_idf_svc::hal::adc::attenuation::DB_12;
use esp_idf_svc::hal::adc::oneshot::config::{AdcChannelConfig, Calibration};
use esp_idf_svc::hal::adc::oneshot::{AdcChannelDriver, AdcDriver};
use esp_idf_svc::hal::adc::{Adc, ADCCH0, ADCU1};
use esp_idf_svc::hal::gpio::ADCPin;
use esp_idf_svc::sys::EspError;
use node_core::dial::{average, spread};

/// The number of ADC samples for one reading. The average of the samples decreases the noise.
const SAMPLE_COUNT: usize = 16;
// A compile-time check: with 0 samples, average() and spread() would return None.
const _: () = assert!(SAMPLE_COUNT > 0);

/// One averaged reading of the dial.
#[derive(Debug, Clone, Copy)]
pub struct DialReading {
    /// The average raw value, 0 to 4095.
    pub raw: u16,
    /// The calibrated voltage of the average, in millivolts.
    pub millivolts: u16,
    /// The largest sample minus the smallest sample: the noise in this reading.
    pub spread: u16,
}

pub struct SpeedDial<'d> {
    // Channel 0 of ADC unit 1. The channel owns the AdcDriver, so no second field is necessary.
    channel: AdcChannelDriver<'d, ADCCH0<ADCU1>, AdcDriver<'d, ADCU1>>,
}

impl<'d> SpeedDial<'d> {
    /// Like speed_dial_init(): ADC1 channel 0, 12 dB, 12 bit, curve calibration.
    pub fn new(
        adc: impl Adc<AdcUnit = ADCU1> + 'd,
        pin: impl ADCPin<AdcChannel = ADCCH0<ADCU1>> + 'd,
    ) -> Result<Self, EspError> {
        let adc_driver = AdcDriver::new(adc)?;
        // The default resolution is 12 bit, as in the C firmware.
        let config = AdcChannelConfig {
            attenuation: DB_12,
            calibration: Calibration::Curve,
            ..Default::default()
        };
        // The channel takes the ADC driver by value and keeps it.
        let channel = AdcChannelDriver::new(adc_driver, pin, &config)?;
        log::info!("Speed dial ready: ADC1 channel 0 (GPIO1), 12 dB, curve calibration");
        Ok(Self { channel })
    }

    /// Read `count` raw samples into a Vec.
    pub fn read_samples(&mut self, count: usize) -> Result<Vec<u16>, EspError> {
        // Each read_raw() gives a Result. `collect` into Result<Vec<_>, _> gives one Result:
        // Ok with all samples, or the first error. The reading stops at that first error.
        (0..count).map(|_| self.channel.read_raw()).collect()
    }

    /// Read SAMPLE_COUNT samples, and give their average, its voltage and their spread.
    pub fn read_average(&mut self) -> Result<DialReading, EspError> {
        let samples = self.read_samples(SAMPLE_COUNT)?;
        // The const assert above makes sure that SAMPLE_COUNT > 0. So the Vec is not empty.
        let raw = average(&samples).expect("SAMPLE_COUNT > 0");
        let spread = spread(&samples).expect("SAMPLE_COUNT > 0");
        let millivolts = self.channel.raw_to_mv(raw)?;
        Ok(DialReading {
            raw,
            millivolts,
            spread,
        })
    }
}

//! Status LED: one WS2812 on one GPIO, driven by the RMT peripheral.
use esp_idf_svc::hal::gpio::OutputPin;

use esp_idf_svc::hal::rmt::config::{TransmitConfig, TxChannelConfig};
use esp_idf_svc::hal::rmt::encoder::{BytesEncoder, BytesEncoderConfig};
use esp_idf_svc::hal::rmt::{PinState, Pulse, PulseTicks, Symbol, TxChannelDriver};
use esp_idf_svc::hal::units::FromValueType;
use esp_idf_svc::sys::EspError;

// WS2812 timing at 10 MHz RMT resolution (1 tick = 0.1 µs).
// A 0 bit is 0.3 µs high + 0.9 µs low. A 1 bit is 0.9 µs high + 0.3 µs low.
const T_SHORT: u16 = 3;
const T_LONG: u16 = 9;

pub struct StatusLed<'d> {
    channel: TxChannelDriver<'d>, // private fields, like static variables in C
    encoder: BytesEncoder,
    on: bool,
    led_colour: [u8; 3],             // GRB values for the LED colour
    off_colour: [u8; 3],             // GRB values for the LED off state
    transmit_config: TransmitConfig, // Configuration for transmitting data to the LED
}

// SAFETY: StatusLed is the only owner of the encoder pointer, and the pointer is not tied to a thread.
// toggle() needs &mut self and waits for the end of the transmission, so only one thread uses it at a time.
unsafe impl Send for StatusLed<'_> {}

impl<'d> StatusLed<'d> {
    /// Create a new StatusLed instance, initializing the RMT peripheral and setting up the LED colour.
    pub fn new(pin: impl OutputPin + 'd) -> Result<Self, EspError> {
        // WS2812 colour order is green, red, blue.
        let green = [10u8, 0, 0];
        let off = [0u8, 0, 0];

        // initialize the RMT(Remote Control Transceiver) peripheral to drive the WS2812 LED on the LED pin.
        let channel_config = TxChannelConfig {
            resolution: 10.MHz().into(),
            ..Default::default()
        };

        // Create a new TxChannelDriver instance for the LED with the specified configuration.
        let channel = TxChannelDriver::new(pin, &channel_config)?;

        // Define the pulse timings for the WS2812 protocol. A short pulse represents a '0' bit, and a long pulse represents a '1' bit.
        let short_high = Pulse::new(PinState::High, PulseTicks::new(T_SHORT)?);
        let long_high = Pulse::new(PinState::High, PulseTicks::new(T_LONG)?);
        let short_low = Pulse::new(PinState::Low, PulseTicks::new(T_SHORT)?);
        let long_low = Pulse::new(PinState::Low, PulseTicks::new(T_LONG)?);
        let encoder = BytesEncoder::with_config(&BytesEncoderConfig {
            bit0: Symbol::new(short_high, long_low),
            bit1: Symbol::new(long_high, short_low),
            msb_first: true, // WS2812 takes the most significant bit first
            ..Default::default()
        })?;
        Ok(StatusLed {
            channel,
            encoder,
            on: false,
            led_colour: green,
            off_colour: off,
            transmit_config: TransmitConfig::default(),
        })
    }

    /// Like status_led_handler(): change between on and off.
    pub fn toggle(&mut self) -> Result<(), EspError> {
        self.on = !self.on;
        let colour = if self.on {
            &self.led_colour
        } else {
            &self.off_colour
        };
        self.channel
            .send_and_wait(&mut self.encoder, colour, &self.transmit_config)?;
        log::info!("LED {}", if self.on { "on" } else { "off" });
        Ok(())
    }
}

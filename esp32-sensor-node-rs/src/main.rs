use esp_idf_svc::hal::peripherals::Peripherals;
use esp_idf_svc::sys::EspError;
use std::thread::sleep;
use std::time::Duration;

use crate::status_led::StatusLed;

mod status_led; // loads src/status_led.rs

fn main() -> Result<(), EspError> {
    // It is necessary to call this function once. Otherwise, some patches to the runtime
    // implemented by esp-idf-sys might not link properly. See https://github.com/esp-rs/esp-idf-template/issues/71
    esp_idf_svc::sys::link_patches();

    // Bind the log crate to the ESP Logging facilities
    esp_idf_svc::log::EspLogger::initialize_default();

    // Take all peripherals. take() works only once. main() gives each module only its pins.
    let peripherals = Peripherals::take()?;

    let mut led = StatusLed::new(peripherals.pins.gpio48)
        .inspect_err(|e| log::error!("Status LED init failed: {e}"))?;
    loop {
        led.toggle()?;
        sleep(Duration::from_millis(500));
    }
}

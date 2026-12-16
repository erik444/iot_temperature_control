use cooling_fan::SpeedOutput;
use esp_idf_svc::hal::peripherals::Peripherals;
use std::thread::sleep;
use std::time::Duration;

use crate::fan::Fan;
use crate::status_led::StatusLed;
use crate::temperature_sensor::TemperatureSensor;

mod fan; // loads src/fan.rs
mod status_led; // loads src/status_led.rs
mod temperature_sensor; // loads src/temperature_sensor.rs

fn main() -> anyhow::Result<()> {
    // It is necessary to call this function once. Otherwise, some patches to the runtime
    // implemented by esp-idf-sys might not link properly. See https://github.com/esp-rs/esp-idf-template/issues/71
    esp_idf_svc::sys::link_patches();

    // Bind the log crate to the ESP Logging facilities
    esp_idf_svc::log::EspLogger::initialize_default();

    // Take all peripherals. take() works only once. main() gives each module only its pins.
    let peripherals = Peripherals::take()?;

    let mut led = StatusLed::new(peripherals.pins.gpio48)
        .inspect_err(|e| log::error!("Status LED init failed: {e}"))?;

    // The sensor uses I2C0 with SDA on GPIO8 and SCL on GPIO9, as in the C firmware.
    let mut sensor = TemperatureSensor::new(
        peripherals.i2c0,
        peripherals.pins.gpio8,
        peripherals.pins.gpio9,
    )
    .inspect_err(|e| log::error!("Temperature sensor init failed: {e}"))?;
    log::info!(
        "Sensor ready: {:?} at 0x{:02X}",
        sensor.chip(),
        sensor.addr()
    );

    let mut fan = Fan::new(
        peripherals.ledc.timer0,
        peripherals.ledc.channel0,
        peripherals.pins.gpio4,
    )
    .inspect_err(|e| log::error!("Fan init failed: {e}"))?;

    // Idle speed, as in the C firmware. The pwm-calc and cooling-fan tests check the range, the rounding and the errors.
    fan.set_percent(20.0)
        .inspect_err(|e| log::error!("Fan speed not set: {e}"))?;
    log::info!("Fan ready at {:.1} %", fan.percent());

    // The loop runs each 500 ms. The LED changes each time.
    // The sensor reads each second time, so once per second, as in the C firmware.
    let mut tick: u32 = 0;
    loop {
        led.toggle()?;

        if tick % 2 == 0 {
            // A failed reading must not stop the firmware. So no `?` here: log the error and go on.
            match sensor.read_temperature() {
                Ok(t) => log::info!("Temperature: {t:.2} C"),
                Err(e) => log::warn!("Temperature reading failed: {e}"),
            }
        }

        tick = tick.wrapping_add(1);
        sleep(Duration::from_millis(500));
    }
}

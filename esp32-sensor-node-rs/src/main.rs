use esp_idf_svc::hal::peripherals::Peripherals;
use node_core::cooling_fan::SpeedOutput;

use crate::fan::Fan;
use crate::fan_tach::FanTach;
use crate::speed_dial::SpeedDial;
use crate::state::new_shared;
use crate::status_led::StatusLed;
use crate::temperature_sensor::TemperatureSensor;

mod fan; // loads src/fan.rs
mod fan_tach; // loads src/fan_tach.rs
mod output_task;
mod sensor_task;
mod speed_dial; // loads src/speed_dial.rs
mod state; // load node states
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
    let sensor = TemperatureSensor::new(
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

    // Idle speed, as in the C firmware. The node-core tests check the range, the rounding and the errors.
    fan.set_percent(20.0)
        .inspect_err(|e| log::error!("Fan speed not set: {e}"))?;
    log::info!("Fan ready at {:.1} %", fan.percent());

    // The speed dial uses ADC1 channel 0 on GPIO1, as in the C firmware.
    let dial = SpeedDial::new(peripherals.adc1, peripherals.pins.gpio1)
        .inspect_err(|e| log::error!("Speed dial init failed: {e}"))?;

    // The tachometer counts the pulses on GPIO5, as in the C firmware.
    let tach = FanTach::new(peripherals.pins.gpio5)
        .inspect_err(|e| log::error!("Fan tach init failed: {e}"))?;

    let state = new_shared();

    sensor_task::start(sensor, dial, tach, state.clone())?;
    output_task::start(led, fan, state)?;
    Ok(())
}

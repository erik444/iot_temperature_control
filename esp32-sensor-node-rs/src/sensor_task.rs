use crate::fan_tach::FanTach;
use crate::speed_dial::SpeedDial;
use crate::state::{snapshot, SharedState};
use crate::temperature_sensor::TemperatureSensor;
use node_core::dial::{raw_to_percent, DialPosition};
use std::thread::{self, JoinHandle};
use std::time::Duration;

const STACK_SIZE: usize = 8192;

pub fn start(
    mut sensor: TemperatureSensor<'static>,
    mut dial: SpeedDial<'static>,
    mut tach: FanTach<'static>,
    state: SharedState,
) -> std::io::Result<JoinHandle<()>> {
    thread::Builder::new()
        .name("sensor".into())
        .stack_size(STACK_SIZE)
        .spawn(move || loop {
            update_temperature(&mut sensor, &state);
            update_dial(&mut dial, &state);
            update_tach(&mut tach, &state);
            log::info!("State: {:?}", snapshot(&state));
            thread::sleep(Duration::from_secs(1));
        })
}

fn update_temperature(sensor: &mut TemperatureSensor, state: &SharedState) {
    match sensor.read_temperature() {
        Ok(t) => {
            log::info!("Temperature: {t:.2} C");
            state.lock().unwrap().temperature_c = Some(t as f32);
        }
        Err(e) => log::warn!("Temperature reading failed: {e}"),
    }
}

fn update_dial(dial: &mut SpeedDial, state: &SharedState) {
    match dial.read_average() {
        Ok(reading) => {
            let percent = raw_to_percent(reading.raw);
            let position = DialPosition::from_percent(percent);
            log::info!(
                "Dial: {:.2} V -> {percent:.0} % ({position:?}, spread {})",
                f32::from(reading.millivolts) / 1000.0,
                reading.spread
            );
            state.lock().unwrap().fan_request_percent = Some(position.fan_percent() as f32);
        }
        Err(e) => log::warn!("Dial reading failed: {e}"),
    }
}

fn update_tach(tach: &mut FanTach, state: &SharedState) {
    match tach.read_rpm() {
        Ok(Some(rpm)) => {
            state.lock().unwrap().fan_rpm = Some(rpm);
            log::info!("Fan RPM: {rpm:.0}");
        }
        Ok(None) => log::warn!("Fan RPM: no time interval"),
        Err(e) => log::warn!("Fan tach reading failed: {e}"),
    }
}

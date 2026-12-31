use std::thread::{self, JoinHandle};
use std::time::Duration;

use node_core::cooling_fan::SpeedOutput;

use crate::fan::Fan;
use crate::state::{snapshot, SharedState};
use crate::status_led::StatusLed;

const STACK_SIZE: usize = 8192;

pub fn start(
    mut status_led: StatusLed<'static>,
    mut fan: Fan<'static>,
    state: SharedState,
) -> std::io::Result<JoinHandle<()>> {
    thread::Builder::new()
        .name("output".into())
        .stack_size(STACK_SIZE)
        .spawn(move || loop {
            update_fan(&mut fan, &state);
            update_led(&mut status_led);
            thread::sleep(Duration::from_millis(500));
        })
}

fn update_led(led: &mut StatusLed) {
    if let Err(e) = led.toggle() {
        log::warn!("LED not changed: {e}");
    }
}
fn update_fan(fan: &mut Fan, state: &SharedState) {
    if let Some(request) = snapshot(&state).fan_request_percent {
        if let Err(e) = fan.set_percent(request) {
            log::warn!("Fan speed not set: {e}");
        }
    }
}

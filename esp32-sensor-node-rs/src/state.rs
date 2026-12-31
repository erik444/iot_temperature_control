use std::sync::{Arc, Mutex};

#[derive(Debug, Clone, Copy, Default)]
pub struct NodeState {
    pub temperature_c: Option<f32>,
    pub fan_request_percent: Option<f32>,
    pub fan_rpm: Option<f32>,
}

pub type SharedState = Arc<Mutex<NodeState>>;

pub fn new_shared() -> SharedState {
    Arc::new(Mutex::new(NodeState::default()))
}

/// Copy the state out, so the lock is held only for a moment.
pub fn snapshot(state: &SharedState) -> NodeState {
    *state.lock().unwrap()
}

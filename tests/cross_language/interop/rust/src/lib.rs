//! Narrow C ABI experiment for CHOOM AutoMix.
//! No heap allocation, I/O, locks, callbacks, or audio-thread ownership.

use core::ffi::c_int;

const ABI_VERSION: u32 = 1;

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct ChoomState {
    pub current: u32,
    pub held_from: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct ChoomStartupPlan {
    pub active_deck: i32,
    pub active_index: i32,
    pub incoming_deck: i32,
    pub incoming_index: i32,
    pub valid: u8,
    pub incoming_already_loaded: u8,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct ChoomTransitionWindow {
    pub delay_seconds: f64,
    pub available_out_seconds: f64,
    pub scheduled_out_seconds: f64,
    pub should_begin: u8,
    pub can_schedule: u8,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct ChoomHandoffPlan {
    pub outgoing_deck: i32,
    pub incoming_deck: i32,
    pub next_index: i32,
    pub valid: u8,
    pub has_next: u8,
}

fn state_apply(current: &mut u32, held_from: &mut u32, event: u32) -> bool {
    if event > 10 { return false; }
    if event == 7 {
        if *current == 0 || *current == 8 || *current == 9 { return false; }
        *current = 7; return true;
    }
    if event == 8 {
        if *current == 0 || *current == 8 { return false; }
        *current = 8; return true;
    }
    if event == 9 {
        if *current == 0 || *current == 8 || *current == 7 { return false; }
        *current = 9; return true;
    }
    if event == 10 {
        if *current != 8 && *current != 9 && *current != 7 { return false; }
        *current = 0; return true;
    }
    if event == 5 {
        if *current != 4 && *current != 3 { return false; }
        *held_from = *current; *current = 6; return true;
    }
    if event == 6 {
        if *current != 6 { return false; }
        *current = *held_from; return true;
    }
    match (*current, event) {
        (0, 0) => { *current = 1; true }
        (1, 1) => { *current = 2; true }
        (2, 2) => { *current = 3; true }
        (3, 3) => { *current = 4; true }
        (4, 4) => { *current = 5; true }
        (5, 1) => { *current = 2; true }
        _ => false,
    }
}

fn startup_plan(indices: [i32; 2], loaded: [bool; 2], playing: [bool; 2], size: i32) -> ChoomStartupPlan {
    let mut p = ChoomStartupPlan { active_deck: 0, active_index: -1, incoming_deck: 1, incoming_index: -1, valid: 0, incoming_already_loaded: 0 };
    if size < 1 { return p; }
    let mut selected = -1_i32;
    if playing[0] && loaded[0] && indices[0] >= 0 && playing[1] && loaded[1] && indices[1] >= 0 {
        selected = if indices[0] <= indices[1] { 0 } else { 1 };
    } else {
        for d in 0..2 {
            if playing[d] && loaded[d] && indices[d] >= 0 { selected = d as i32; break; }
        }
    }
    if selected < 0 {
        for d in 0..2 {
            if loaded[d] && indices[d] >= 0 && (selected < 0 || indices[d] < indices[selected as usize]) {
                selected = d as i32;
            }
        }
    }
    if selected < 0 { p.valid = 1; return p; }
    let active = selected as usize;
    let incoming = 1 - active;
    p.active_deck = selected;
    p.active_index = indices[active];
    p.incoming_deck = incoming as i32;
    p.incoming_index = p.active_index + 1;
    p.valid = (p.active_index < size) as u8;
    p.incoming_already_loaded = (p.incoming_index < size && loaded[incoming] && indices[incoming] == p.incoming_index) as u8;
    p
}

fn next_bar(beat: f64, bpm: f64, beats: i32, tolerance: f64) -> f64 {
    if !beat.is_finite() || !bpm.is_finite() || !tolerance.is_finite()
        || bpm < 20.0 || bpm > 400.0 || beats < 1 || tolerance < 0.0 { return 0.0; }
    let mut within = beat % beats as f64;
    if within < 0.0 { within += beats as f64; }
    if within * 60.0 / bpm <= tolerance { return 0.0; }
    let mut remaining = beats as f64 - within;
    if remaining >= beats as f64 - 1.0e-8 { remaining = 0.0; }
    remaining * 60.0 / bpm
}

fn transition_window(remaining: f64, beat: f64, bpm: f64, beats: i32, lead: f64, out: f64) -> ChoomTransitionWindow {
    let mut r = ChoomTransitionWindow::default();
    if !remaining.is_finite() || remaining < 0.0 || !out.is_finite() || out <= 0.0 { return r; }
    let bar_delay = next_bar(beat, bpm, beats, 0.15);
    // Match autoMixEffectiveScheduleDelay exactly: invalid inputs collapse to
    // zero delay rather than preserving a valid bar delay.
    r.delay_seconds = if !bar_delay.is_finite() || !lead.is_finite() || bar_delay < 0.0 || lead < 0.0 {
        0.0
    } else {
        bar_delay.max(lead)
    };
    r.available_out_seconds = remaining - r.delay_seconds;
    r.should_begin = (remaining <= out + r.delay_seconds + 0.15) as u8;
    r.can_schedule = (r.available_out_seconds >= 0.05 && r.available_out_seconds >= out - 0.15) as u8;
    if r.can_schedule != 0 { r.scheduled_out_seconds = out.min(r.available_out_seconds); }
    r
}

fn handoff(deck: i32, current: i32, size: i32) -> ChoomHandoffPlan {
    let mut p = ChoomHandoffPlan { outgoing_deck: 0, incoming_deck: 1, next_index: -1, valid: 0, has_next: 0 };
    if !(0..=1).contains(&deck) || size < 1 || current < -1 || current >= size { return p; }
    p.outgoing_deck = deck;
    p.incoming_deck = 1 - deck;
    p.next_index = current + 1;
    p.valid = 1;
    p.has_next = (p.next_index < size) as u8;
    p
}

#[no_mangle]
pub extern "C" fn choom_automix_abi_version() -> u32 { ABI_VERSION }

#[no_mangle]
pub unsafe extern "C" fn choom_automix_state_init(state: *mut ChoomState) -> c_int {
    if state.is_null() { return 1; }
    *state = ChoomState { current: 0, held_from: 3 };
    0
}

#[no_mangle]
pub unsafe extern "C" fn choom_automix_state_apply(state: *mut ChoomState, event: u32, accepted: *mut u8) -> c_int {
    if state.is_null() || accepted.is_null() { return 1; }
    if event > 10 { return 2; }
    let mut current = (*state).current;
    let mut held = (*state).held_from;
    let ok = state_apply(&mut current, &mut held, event);
    (*state).current = current;
    (*state).held_from = held;
    *accepted = ok as u8;
    0
}

#[no_mangle]
pub unsafe extern "C" fn choom_automix_startup_plan(
    index_a: i32, index_b: i32, loaded_a: u8, loaded_b: u8, playing_a: u8, playing_b: u8,
    sequence_size: i32, out: *mut ChoomStartupPlan,
) -> c_int {
    if out.is_null() { return 1; }
    *out = startup_plan([index_a, index_b], [loaded_a != 0, loaded_b != 0], [playing_a != 0, playing_b != 0], sequence_size);
    0
}

#[no_mangle]
pub unsafe extern "C" fn choom_automix_transition_window(
    remaining: f64, beat: f64, bpm: f64, beats: i32, lead: f64, out_seconds: f64,
    out: *mut ChoomTransitionWindow,
) -> c_int {
    if out.is_null() { return 1; }
    *out = transition_window(remaining, beat, bpm, beats, lead, out_seconds);
    0
}

#[no_mangle]
pub unsafe extern "C" fn choom_automix_handoff_plan(deck: i32, current: i32, size: i32, out: *mut ChoomHandoffPlan) -> c_int {
    if out.is_null() { return 1; }
    *out = handoff(deck, current, size);
    0
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test] fn abi_layout_sizes_are_stable() {
        assert_eq!(core::mem::size_of::<ChoomState>(), 8);
        assert_eq!(core::mem::size_of::<ChoomStartupPlan>(), 20);
        assert_eq!(core::mem::size_of::<ChoomTransitionWindow>(), 32);
        assert_eq!(core::mem::size_of::<ChoomHandoffPlan>(), 16);
    }
    #[test] fn invalid_event_does_not_mutate_state() {
        let mut s = ChoomState { current: 3, held_from: 4 };
        let mut accepted = 9;
        assert_eq!(unsafe { choom_automix_state_apply(&mut s, 99, &mut accepted) }, 2);
        assert_eq!(s.current, 3); assert_eq!(s.held_from, 4); assert_eq!(accepted, 9);
    }
    #[test] fn invalid_schedule_lead_matches_native_zero_delay_fallback() {
        let p = transition_window(8.0, 1.0, 120.0, 4, f64::NAN, 2.0);
        assert_eq!(p.delay_seconds, 0.0);
        let q = transition_window(8.0, 1.0, 120.0, 4, -0.1, 2.0);
        assert_eq!(q.delay_seconds, 0.0);
    }
    #[test] fn null_pointer_errors_are_reported() {
        assert_eq!(unsafe { choom_automix_state_init(core::ptr::null_mut()) }, 1);
        assert_eq!(unsafe { choom_automix_state_apply(core::ptr::null_mut(), 0, core::ptr::null_mut()) }, 1);
    }
}

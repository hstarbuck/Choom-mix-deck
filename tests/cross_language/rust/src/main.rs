use std::io::{self, BufRead};
use std::time::Instant;

fn finite(v: f64) -> bool { v.is_finite() }
fn next_bar(beat: f64, bpm: f64, beats: i32, tolerance: f64) -> f64 {
    if !finite(beat) || !finite(bpm) || !finite(tolerance) || bpm < 20.0 || bpm > 400.0 || beats < 1 || tolerance < 0.0 { return 0.0; }
    let mut within = beat % beats as f64;
    if within < 0.0 { within += beats as f64; }
    let since = within * 60.0 / bpm;
    if since <= tolerance { return 0.0; }
    let mut remaining = beats as f64 - within;
    if remaining >= beats as f64 - 1.0e-8 { remaining = 0.0; }
    remaining * 60.0 / bpm
}
fn tempo(master: f64, track: f64) -> (bool, i32, f64, f64) {
    if !finite(master) || !finite(track) || !(20.0..=400.0).contains(&master) || !(20.0..=400.0).contains(&track) { return (false, 0, 0.0, 0.0); }
    let ratio = master / track;
    if !finite(ratio) || ratio <= 0.0 { return (false, 0, 0.0, 0.0); }
    let octave = ratio.log2().floor() as i32;
    let mut best_ratio = 0.0;
    let mut best_distance = f64::MAX;
    let mut multiplier = 1.0;
    for k in (octave - 2)..=(octave + 2) {
        let m = 2.0_f64.powi(k);
        let candidate = ratio / m;
        if !(0.84..=1.16).contains(&candidate) { continue; }
        let distance = (candidate - 1.0).abs();
        if distance < best_distance { best_distance = distance; best_ratio = candidate; multiplier = m; }
    }
    if best_distance == f64::MAX { return (false, 0, 0.0, 0.0); }
    let correction = best_ratio - 1.0;
    let ranges = [0.06, 0.10, 0.16];
    let mut range = 2_i32;
    for i in 0..2 { if correction.abs() <= ranges[i] + 1.0e-9 { range = i as i32; break; } }
    let pitch = correction / ranges[range as usize];
    let effective = track * multiplier * (1.0 + correction);
    let valid = finite(pitch) && pitch.abs() <= 1.0 + 1.0e-9 && finite(effective)
        && (effective - master).abs() <= 1.0e-7 * master.max(1.0);
    (valid, range, pitch, effective)
}
fn timing(out_bars: i32, in_bars: i32, beats: i32, out_bpm: f64, in_bpm: f64) -> (bool, f64, f64, f64) {
    if out_bars < 1 || in_bars < 1 || beats < 1 || !finite(out_bpm) || !finite(in_bpm)
        || !(20.0..=400.0).contains(&out_bpm) || !(20.0..=400.0).contains(&in_bpm) { return (false, 0.0, 0.0, 0.0); }
    let out = out_bars as f64 * beats as f64 * 60.0 / out_bpm;
    let incoming = in_bars as f64 * beats as f64 * 60.0 / in_bpm;
    if !finite(out) || !finite(incoming) || out <= 0.0 || incoming <= 0.0 { return (false, 0.0, 0.0, 0.0); }
    (true, out, incoming, out.min(incoming))
}
fn handoff(deck: i32, current: i32, size: i32) -> (bool, i32, i32, i32, bool) {
    if !(0..=1).contains(&deck) || size < 1 || current < -1 || current >= size { return (false, 0, 1, -1, false); }
    let next = current + 1;
    (true, deck, 1 - deck, next, next < size)
}
struct StateMachine { current: i32, held_from: i32 }
impl StateMachine {
    fn new() -> Self { Self { current: 0, held_from: 3 } }
    fn apply(&mut self, event: i32) -> bool {
        if event == 7 {
            if self.current == 0 || self.current == 8 || self.current == 9 { return false; }
            self.current = 7; return true;
        }
        if event == 8 {
            if self.current == 0 || self.current == 8 { return false; }
            self.current = 8; return true;
        }
        if event == 9 {
            if self.current == 0 || self.current == 8 || self.current == 7 { return false; }
            self.current = 9; return true;
        }
        if event == 10 {
            if self.current != 8 && self.current != 9 && self.current != 7 { return false; }
            self.current = 0; return true;
        }
        if event == 5 {
            if self.current != 4 && self.current != 3 { return false; }
            self.held_from = self.current; self.current = 6; return true;
        }
        if event == 6 {
            if self.current != 6 { return false; }
            self.current = self.held_from; return true;
        }
        match (self.current, event) {
            (0,0) => { self.current = 1; true },
            (1,1) => { self.current = 2; true },
            (2,2) => { self.current = 3; true },
            (3,3) => { self.current = 4; true },
            (4,4) => { self.current = 5; true },
            (5,1) => { self.current = 2; true },
            _ => false,
        }
    }
}
fn startup(indices: [i32;2], loaded: [bool;2], playing: [bool;2], size: i32) -> (i32,i32,i32,i32,bool,bool) {
    if size < 1 { return (0,-1,1,-1,false,false); }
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
    if selected < 0 { return (0,-1,1,-1,true,false); }
    let active = selected as usize;
    let incoming = 1 - active;
    let active_index = indices[active];
    let incoming_index = active_index + 1;
    let valid = active_index < size;
    let already = incoming_index < size && loaded[incoming] && indices[incoming] == incoming_index;
    (selected,active_index,incoming as i32,incoming_index,valid,already)
}
fn stopped_deck_is_manual_pause(loaded: bool, playing: bool, ended: bool, observed: bool) -> bool {
    loaded && !playing && !ended && observed
}

fn envelope(elapsed: f64, duration: f64) -> (f64, f64, f64) {
    if !finite(elapsed) || !finite(duration) || duration <= 0.0 { return (0.0, 1.0, 0.0); }
    let p = (elapsed / duration).clamp(0.0, 1.0);
    (p, (p * std::f64::consts::FRAC_PI_2).cos(), (p * std::f64::consts::FRAC_PI_2).sin())
}
fn window(remaining: f64, beat: f64, bpm: f64, beats: i32, lead: f64, out: f64) -> (f64,f64,bool,bool,f64,f64,f64,bool,bool) {
    if !finite(remaining) || remaining < 0.0 || !finite(out) || out <= 0.0 { return (0.0,0.0,false,false,0.0,0.0,0.0,false,false); }
    let delay = next_bar(beat,bpm,beats,0.15).max(if finite(lead) && lead >= 0.0 { lead } else { 0.0 });
    let available = remaining - delay;
    let should = remaining <= out + delay + 0.15;
    let can = available >= 0.05 && available >= out - 0.15;
    let scheduled = if can { out.min(available) } else { 0.0 };
    let (plan_delay, plan_out, recovered, valid) = if can && scheduled > 0.0 { (delay,scheduled,false,true) } else { (0.0,out,true,true) };
    (delay,available,should,can,scheduled,plan_delay,plan_out,recovered,valid)
}
fn fmt(v: f64) -> String { if v.is_nan() { "nan".into() } else if v == f64::INFINITY { "inf".into() } else if v == f64::NEG_INFINITY { "-inf".into() } else { format!("{:.17}",v) } }

fn run_benchmark(mode: &str, iterations: i32) {
    let start = Instant::now();
    let mut checksum = 0.0_f64;
    for i in 0..iterations {
        let beat = (i % 1_000_000) as f64 / 1000.0 - 8.0;
        let master = 20.0 + ((i * 37) % 380_000) as f64 / 1000.0;
        let track = 20.0 + ((i * 53) % 380_000) as f64 / 1000.0;
        let value = match mode {
            "nextbar" => next_bar(beat, master, 4, 0.15),
            "tempo" => { let r = tempo(master, track); (if r.0 { r.2 } else { 0.0 }) + r.3 * 0.0001 },
            "timing" => { let r = timing(1 + i % 32, 1 + (i * 7) % 32, 4, 60.0 + ((i * 29) % 120_000) as f64 / 1000.0, 60.0 + ((i * 31) % 120_000) as f64 / 1000.0); r.1 * 0.001 + r.2 * 0.001 },
            "handoff" => { let r = handoff(i % 2, i % 51 - 1, 50); r.3 as f64 * 0.00001 + if r.4 { 0.0001 } else { 0.0 } },
            "envelope" => { let p = envelope((i % 1000) as f64 / 1000.0, 0.1 + (i % 3000) as f64 / 100.0); (p.1 + p.2) * 0.01 },
            "window" => { let r = window(0.5 + (i % 8000) as f64 / 100.0, beat, 60.0 + ((i * 17) % 120_000) as f64 / 1000.0, 4, 0.15, 1.0 + (i % 3200) as f64 / 100.0); r.0 * 0.001 + r.4 * 0.001 + if r.3 { 0.0001 } else { 0.0 } },
            _ => panic!("unknown benchmark mode: {}", mode),
        };
        checksum += value;
    }
    println!("BENCH {} {} {:.17} {:.17}", mode, iterations, start.elapsed().as_secs_f64(), checksum);
}
fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() == 4 && args[1] == "--bench" {
        let iterations = args[3].parse::<i32>().expect("invalid benchmark iteration count").max(1);
        run_benchmark(&args[2], iterations);
        return;
    }
    for line in io::stdin().lock().lines() {
        let line = line.expect("stdin read failed");
        let p: Vec<&str> = line.split_whitespace().collect();
        if p.is_empty() { continue; }
        let n = |i: usize| -> f64 { p[i].parse::<f64>().expect("invalid numeric input") };
        let i = |j: usize| -> i32 { p[j].parse::<i32>().expect("invalid integer input") };
        let out = match p[0] {
            "startup" => { let r=startup([i(1),i(2)],[i(3)!=0,i(4)!=0],[i(5)!=0,i(6)!=0],i(7)); format!("{} {} {} {} {} {}",r.0,r.1,r.2,r.3,if r.4 {1}else{0},if r.5 {1}else{0}) },
            "pause" => format!("{}",if stopped_deck_is_manual_pause(i(1)!=0,i(2)!=0,i(3)!=0,i(4)!=0) {1}else{0}),
            "state" => { let count=i(1) as usize; if count<1 || count>32 || p.len()!=count+2 { panic!("invalid state event count"); } let mut machine=StateMachine::new(); let mut accepted=String::new(); for n in 0..count { let event=i(2+n); if !(0..=10).contains(&event) { panic!("invalid state event"); } accepted.push(if machine.apply(event) {'1'} else {'0'}); } format!("{} b{}",machine.current,accepted) },
            "nextbar" => fmt(next_bar(n(1),n(2),i(3),n(4))),
            "tempo" => { let (v,r,p,e)=tempo(n(1),n(2)); format!("{} {} {} {}",if v {1}else{0},r,fmt(p),fmt(e)) },
            "timing" => { let (v,o,inc,ov)=timing(i(1),i(2),i(3),n(4),n(5)); format!("{} {} {} {}",if v {1}else{0},fmt(o),fmt(inc),fmt(ov)) },
            "handoff" => { let (v,o,inc,next,has)=handoff(i(1),i(2),i(3)); format!("{} {} {} {} {}",if v {1}else{0},o,inc,next,if has {1}else{0}) },
            "envelope" => { let (p,o,inc)=envelope(n(1),n(2)); format!("{} {} {}",fmt(p),fmt(o),fmt(inc)) },
            "window" => { let (d,a,s,c,scheduled,pd,po,recovered,valid)=window(n(1),n(2),n(3),i(4),n(5),n(6)); format!("{} {} {} {} {} {} {} {} {}",fmt(d),fmt(a),if s {1}else{0},if c {1}else{0},fmt(scheduled),fmt(pd),fmt(po),if recovered {1}else{0},if valid {1}else{0}) },
            _ => panic!("unknown operation: {}",p[0]),
        };
        println!("{}",out);
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test] fn state_machine_holds_and_resumes_previous_state() {
        let mut m=StateMachine::new();
        for event in [0,1,2,5,6,3,4,1] { assert!(m.apply(event)); }
        assert_eq!(m.current,2);
    }
    #[test] fn startup_prefers_earlier_crate_item_when_both_decks_play() {
        let r=startup([7,3],[true,true],[true,true],50);
        assert_eq!((r.0,r.1,r.2,r.3,r.4,r.5),(1,3,0,4,true,false));
    }
    #[test] fn manual_pause_requires_observed_playback() {
        assert!(!stopped_deck_is_manual_pause(true,false,false,false));
        assert!(stopped_deck_is_manual_pause(true,false,false,true));
        assert!(!stopped_deck_is_manual_pause(true,false,true,true));
    }
    #[test] fn tempo_octave_equivalence_does_not_change_physical_pitch() {
        let (ok,_,_,effective)=tempo(120.0,60.0);
        assert!(ok); assert!((effective-120.0).abs()<1.0e-9);
    }
    #[test] fn crate_end_does_not_wrap() {
        let (ok,_,_,next,has)=handoff(1,49,50);
        assert!(ok); assert_eq!(next,50); assert!(!has);
    }
    #[test] fn equal_power_envelopes_are_complementary_in_power() {
        for k in 0..=100 { let (p,o,i)=envelope(k as f64,100.0); let _=p; assert!((o*o+i*i-1.0).abs()<1.0e-12); }
    }
    #[test] fn late_bar_boundary_is_treated_as_current_boundary() {
        assert_eq!(next_bar(0.01,120.0,4,0.15),0.0);
    }
}

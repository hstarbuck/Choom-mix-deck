#!/usr/bin/env python3
"""End-to-end UI smoke test (Linux/Xvfb). Starts the real application, injects REAL mouse input with xdotool, and asserts on the
engine state that the app writes to CHOOM_DEBUG_LOG.  Usage: ui_smoke.py <path-to-exe> <demo-dir>"""
import subprocess, time, math, os, re, sys, shutil
EXE, DEMO = sys.argv[1], sys.argv[2]
env = dict(os.environ, DISPLAY=":99", CHOOM_AUTOLOAD_A=f"{DEMO}/demo_124bpm.wav", CHOOM_AUTOLOAD_B=f"{DEMO}/demo_128bpm.wav", CHOOM_DEBUG_LOG="/tmp/ui.log")
res = []
def check(ok, name, detail=""): res.append(ok); print(("[PASS] " if ok else "[FAIL] ") + name + ("  --  " + detail if detail else ""), flush=True)
def sh(cmd): return subprocess.run(cmd, shell=True, env=env, capture_output=True, text=True).stdout
def state():
    line = open("/tmp/ui.log").read().strip().split("\n")[-1]
    parts = line.split(" | "); d = []
    for p in parts[1:3]: d.append({k: float(v) for k, v in re.findall(r"(\w+)=([-\d.]+)", p)})
    g = {k: float(v) for k, v in re.findall(r"(\w+)=([-\d.]+)", parts[3])}
    return d, g
def wait(cond, t=6.0):
    t0 = time.time()
    while time.time() - t0 < t:
        try:
            if cond(): return True
        except Exception: pass
        time.sleep(0.1)
    return False

subprocess.run("pkill Xvfb; pkill -x 'CHOOM MIX DECK'", shell=True); time.sleep(0.5)
shutil.rmtree(os.path.expanduser("~/.config/CHOOM"), ignore_errors=True)
subprocess.Popen("Xvfb :99 -screen 0 1600x1000x24", shell=True, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True); time.sleep(2)
if os.path.exists("/tmp/ui.log"): os.remove("/tmp/ui.log")
app = subprocess.Popen([EXE], env=env, stdout=open("/tmp/app.log", "w"), stderr=subprocess.STDOUT, start_new_session=True)
ok = wait(lambda: state()[0][0]["bpm"] > 1 and state()[0][1]["bpm"] > 1, 90)
check(ok, "App starts; both decks decode + analyse (BPM/grid) and load", f"deck BPMs {state()[0][0]['bpm']:.2f} / {state()[0][1]['bpm']:.2f}" if ok else "")
if not ok: sys.exit(1)
time.sleep(1.0)
# screen geometry mapping: root coordinates of widgets (measured from the 1500x940 window at 50,30)
S = 1.0 / 0.868
X = lambda sx: int(sx * S); Y = lambda sy: int(sy * S)
CX, CY, R = X(190), Y(406), 146            # deck A platter
def mouse(cmds): sh("xdotool " + " ".join(cmds))
def circle(r, a0, a1, steps, dt=0.012, down=True):
    c = []
    for i in range(steps + 1):
        a = a0 + (a1 - a0) * i / steps
        c += [f"mousemove {int(CX + r*math.cos(a))} {int(CY + r*math.sin(a))}", f"sleep {dt}"]
    return c

# ---- transport via real mouse click on PLAY
mouse([f"mousemove {X(168)} {Y(626)}", "sleep 0.2", "click 1"])
ok = wait(lambda: state()[0][0]["play"] == 1)
p0 = state()[0][0]["pos"]; time.sleep(1.5); p1 = state()[0][0]["pos"]
check(ok and 1.2 < (p1 - p0) < 1.8, "Mouse click on PLAY starts Deck A; position advances in real time", f"{p1 - p0:.2f} s of audio in 1.5 s")
spd = state()[0][0]["spd"]
check(abs(spd - 1.0) < 0.02, "Playback speed is 1.0x", f"spd={spd}")

# ---- scratch: press inside the platter, hold still
a_start = 0.0
mouse([f"mousemove {CX + 70} {CY}", "sleep 0.2", "mousedown 1", "sleep 0.6"])
s = state()[0][0]
check(s["touch"] == 1 and abs(s["spd"]) < 0.05, "Mouse down on platter: touched, audio STOPS while held", f"touch={s['touch']:.0f} spd={s['spd']}")
pTouch = s["pos"]
time.sleep(0.5); pHold = state()[0][0]["pos"]
check(abs(pHold - pTouch) < 0.01, "Holding the platter keeps position fixed", f"drift {abs(pHold-pTouch)*1000:.1f} ms")
# one full clockwise revolution in ~1.4 s -> 1.8 s of audio forward
speeds = []
cmds = circle(70, 0.0, 2 * math.pi, 100, 0.011)
subprocess.Popen("xdotool " + " ".join(cmds), shell=True, env=env)
t0 = time.time()
while time.time() - t0 < 1.5: speeds.append(state()[0][0]["spd"]); time.sleep(0.03)
time.sleep(0.4)
pEnd = state()[0][0]["pos"]
check(abs((pEnd - pTouch) - 1.8) < 0.12, "Dragging the platter one turn clockwise moves audio exactly 1.8 s forward", f"moved {pEnd - pTouch:.3f} s (expected 1.800)")
check(max(speeds) > 0.8, "Scratch speed follows hand speed", f"peak speed {max(speeds):.2f}x")
# counter-clockwise half turn -> -0.9 s
subprocess.Popen("xdotool " + " ".join(circle(70, 2 * math.pi, math.pi, 50, 0.011)), shell=True, env=env)
speeds = []; t0 = time.time()
while time.time() - t0 < 0.9: speeds.append(state()[0][0]["spd"]); time.sleep(0.03)
time.sleep(0.4); pBack = state()[0][0]["pos"]
check(abs((pBack - pEnd) + 0.9) < 0.12 and min(speeds) < -0.3, "Dragging counter-clockwise plays audio in REVERSE", f"moved {pBack - pEnd:.3f} s (expected -0.900), min speed {min(speeds):.2f}x")
import_shot = sh("import -window root /tmp/shot_scratch.png")
mouse(["mouseup 1"]); time.sleep(1.2)
s = state()[0][0]
check(s["touch"] == 0 and abs(s["spd"] - 1.0) < 0.03, "Release: platter lets go and playback resumes at full speed", f"touch={s['touch']:.0f} spd={s['spd']}")

# ---- pitch bend on the outer ring
sp = []
mouse([f"mousemove {CX + 133} {CY}", "sleep 0.2", "mousedown 1"])
subprocess.Popen("xdotool " + " ".join(circle(133, 0, 3.2, 40, 0.012)), shell=True, env=env)
t0 = time.time()
while time.time() - t0 < 0.7: sp.append(state()[0][0]["spd"]); time.sleep(0.03)
mouse(["mouseup 1"]); time.sleep(1.2)
check(max(sp) > 1.02 and state()[0][0]["touch"] == 0 and abs(state()[0][0]["spd"] - 1.0) < 0.02, "Outer ring = pitch bend (speeds up while turned, returns to track speed)", f"peak {max(sp):.3f}x")

# ---- hot cue pad (click sets it at the current position, then jump)
mouse([f"mousemove {X(365)} {Y(305)}", "sleep 0.2", "click 1"]); time.sleep(0.4)
h = state()[0][0]["hot0"]; pAtSet = state()[0][0]["pos"]
check(h > 0 and abs(h - pAtSet) < 0.8, "Hot cue 1 pad: click stores the playback position", f"hot0={h:.3f}s")
time.sleep(1.5)
mouse([f"mousemove {X(365)} {Y(305)}", "sleep 0.1", "mousedown 1", "sleep 0.08", "mouseup 1"]); time.sleep(0.25)
pj = state()[0][0]["pos"]
check(abs(pj - h) < 0.6 and pj < state()[0][0]["pos"] + 1, "Hot cue 1 pad: trigger jumps back to the stored position", f"pos after trigger {pj:.3f}s (cue {h:.3f}s)")

# ---- loop (4 beats)
mouse([f"mousemove {X(353)} {Y(492)}", "sleep 0.2", "click 1"]); time.sleep(0.4)
s = state()[0][0]; check(s["loop"] == 1, "Loop 4 button: beat loop engages")
lo, hi_ = 1e9, 0
t0 = time.time()
while time.time() - t0 < 5.5: p = state()[0][0]["pos"]; lo = min(lo, p); hi_ = max(hi_, p); time.sleep(0.05)
beat = 60.0 / 124.0
check(abs((hi_ - lo) - 4 * beat) < 0.25, "Playhead stays inside the 4-beat loop (1.935 s) while playing", f"range {hi_-lo:.3f} s")
mouse([f"mousemove {X(353)} {Y(492)}", "sleep 0.2", "click 1"]); time.sleep(0.4)
check(state()[0][0]["loop"] == 0, "Loop 4 button again: loop exits")

# ---- crossfader drag with the mouse
fy = Y(603)
mouse([f"mousemove {X(546)} {fy}", "sleep 0.2", "mousedown 1"] + sum([[f"mousemove {X(546 + i * 9)} {fy}", "sleep 0.02"] for i in range(34)], []) + ["mouseup 1"])
time.sleep(0.3); g = state()[1]
check(g["xf"] > 0.9, "Dragging the crossfader cap to the right sets crossfader ~100% B", f"xf={g['xf']}")
mouse([f"mousemove {X(840)} {fy}", "sleep 0.2", "mousedown 1"] + sum([[f"mousemove {X(840 - i * 9)} {fy}", "sleep 0.02"] for i in range(34)], []) + ["mouseup 1"])
time.sleep(0.3); check(state()[1]["xf"] < 0.1, "...and back to the left returns to deck A", f"xf={state()[1]['xf']}")

# ---- FX ON button
mouse([f"mousemove {X(1081)} {Y(698)}", "sleep 0.2", "click 1"]); time.sleep(0.4)
check(state()[1]["fx1"] == 1, "FX 1 ON button engages the effect")
# ---- second deck independent
mouse([f"mousemove {X(980)} {Y(626)}", "sleep 0.2", "click 1"]); time.sleep(1.2)
d = state()[0]; check(d[1]["play"] == 1 and d[0]["play"] == 1, "Deck B starts independently while Deck A keeps playing")
sh("import -window root /tmp/shot_final.png")
# ---- record button
mouse([f"mousemove {X(1157)} {Y(42)}", "sleep 0.2", "click 1"]); time.sleep(1.5)
r1 = state()[1]["rec"]; mouse([f"mousemove {X(1157)} {Y(42)}", "sleep 0.2", "click 1"]); time.sleep(1.0); r0 = state()[1]["rec"]
check(r1 == 1 and r0 == 0, "REC button starts and stops recording")
rec = [f for f in os.popen("ls ~/Music/'CHOOM Recordings'/*.wav 2>/dev/null").read().split("\n") if f]
check(len(rec) > 0 and os.path.getsize(rec[-1]) > 100000, "A WAV recording was written", f"{rec[-1] if rec else '-'} ({os.path.getsize(rec[-1]) if rec else 0} bytes)")
app.terminate(); time.sleep(1)
print(f"\n{sum(res)} passed, {len(res)-sum(res)} failed")
sys.exit(0 if all(res) else 1)

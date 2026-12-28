#!/usr/bin/env python3
"""Differentially compare the production C++ AutoMix primitives with the Rust port."""
import math
import random
import subprocess
import sys
from itertools import product

def token(value):
    if math.isnan(value): return "nan"
    if math.isinf(value): return "inf" if value > 0 else "-inf"
    return format(value, ".17g")

def build_cases():
    rng = random.Random(20261228)
    cases = []
    for beat in [-16.0, -0.01, 0.0, 0.001, 0.01, 3.99, 4.0, 4.01, 127.999, 128.0, 10000.0]:
        for bpm in [19.9, 20.0, 60.0, 87.5, 120.0, 175.0, 200.0, 400.0, 400.1]:
            cases.append(f"nextbar {token(beat)} {token(bpm)} 4 0.15")
    for _ in range(600):
        master = rng.uniform(20.0, 400.0)
        track = rng.uniform(20.0, 400.0)
        cases.append(f"tempo {token(master)} {token(track)}")
    for _ in range(300):
        ob, ib, beats = rng.randint(1, 64), rng.randint(1, 64), rng.randint(1, 12)
        obpm, ibpm = rng.uniform(20,400), rng.uniform(20,400)
        cases.append(f"timing {ob} {ib} {beats} {token(obpm)} {token(ibpm)}")
    for deck in [0,1,-1,2]:
        for current in [-2,-1,0,1,48,49,50]:
            for size in [0,1,2,50]:
                cases.append(f"handoff {deck} {current} {size}")
    for elapsed in [-1.0,0.0,0.001,0.25,0.5,0.75,1.0,2.0]:
        for duration in [0.0,0.001,0.5,1.0]:
            cases.append(f"envelope {token(elapsed)} {token(duration)}")
    for _ in range(500):
        remaining, beat, bpm = rng.uniform(0,80), rng.uniform(-8,32), rng.uniform(20,400)
        lead, out = rng.uniform(0,0.5), rng.uniform(0.1,32)
        cases.append(f"window {token(remaining)} {token(beat)} {token(bpm)} 4 {token(lead)} {token(out)}")
    # Startup reconciliation: all deck ownership/loading/playing combinations.
    indices = [-1, 0, 1, 2, 49, 50, 60]
    for ia, ib in product(indices, repeat=2):
        for la, lb, pa, pb in product([0, 1], repeat=4):
            for size in [0, 1, 2, 50]:
                cases.append(f"startup {ia} {ib} {la} {lb} {pa} {pb} {size}")
    for loaded, playing, ended, observed in product([0, 1], repeat=4):
        cases.append(f"pause {loaded} {playing} {ended} {observed}")
    # Exhaustive short state sequences plus longer seeded transition sequences.
    for length in [1, 2, 3]:
        for events in product(range(11), repeat=length):
            cases.append(f"state {length} " + " ".join(map(str, events)))
    for _ in range(1200):
        length = rng.randint(1, 12)
        events = [rng.randrange(11) for _ in range(length)]
        cases.append(f"state {length} " + " ".join(map(str, events)))
    return cases

def run(exe, cases):
    p = subprocess.run([exe], input="\n".join(cases)+"\n", text=True, capture_output=True, check=False)
    if p.returncode:
        raise RuntimeError(f"{exe} exited {p.returncode}:\n{p.stderr}")
    lines = p.stdout.splitlines()
    if len(lines) != len(cases):
        raise RuntimeError(f"{exe} produced {len(lines)} rows for {len(cases)} cases")
    return [line.split() for line in lines]

def compare(a,b):
    if len(a)!=len(b): return False
    for x,y in zip(a,b):
        try:
            fx,fy=float(x),float(y)
            if math.isnan(fx) and math.isnan(fy): continue
            if math.isinf(fx) or math.isinf(fy):
                if fx != fy: return False
            elif not math.isclose(fx,fy,rel_tol=1e-10,abs_tol=1e-10): return False
        except ValueError:
            if x != y: return False
    return True

def main():
    if len(sys.argv)!=3:
        raise SystemExit("usage: compare.py CPP_REFERENCE RUST_CANDIDATE")
    cases=build_cases()
    cpp=run(sys.argv[1],cases)
    rust=run(sys.argv[2],cases)
    for index,(left,right) in enumerate(zip(cpp,rust)):
        if not compare(left,right):
            raise SystemExit(f"DIFFERENTIAL MISMATCH at case {index}: {cases[index]}\nC++: {' '.join(left)}\nRust: {' '.join(right)}")
    print(f"PASS: {len(cases)} deterministic differential cases; C++ reference and Rust candidate agree within 1e-10 relative/absolute tolerance.")

if __name__=="__main__": main()

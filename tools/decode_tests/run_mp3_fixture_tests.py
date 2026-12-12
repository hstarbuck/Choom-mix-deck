#!/usr/bin/env python3
"""Generates deterministic MP3 fixtures with ffmpeg/libmp3lame, then compares the std-only frame scanner (Mp3Scan.h)
against an independent oracle: ffmpeg's own full decode sample count.  This does NOT test JUCE's MP3 reader.
Requires: ffmpeg with libmp3lame, g++ (or SCAN_BIN pointing at a prebuilt mp3scan_cli).  Usage: python3 run_mp3_fixture_tests.py [workdir]"""
import os, subprocess, sys, struct
W = sys.argv[1] if len(sys.argv) > 1 else "fixtures"; os.makedirs(W, exist_ok=True)
HERE = os.path.dirname(os.path.abspath(__file__))
def sh(c): return subprocess.run(c, shell=True, capture_output=True, text=True)
SCAN = os.environ.get("SCAN_BIN")   # prebuilt scanner CLI (CI builds it with MSVC on Windows); otherwise compile with g++
if not SCAN:
    SCAN = os.path.join(W, "scan")
    assert sh(f"g++ -std=c++17 -O1 -I{HERE}/../../src/engine {HERE}/mp3scan_cli.cpp -o {SCAN}").returncode == 0
def gen(name, secs, sr, ch, enc, extra=""):
    out = f"{W}/{name}.mp3"
    src = f"sine=frequency=440:sample_rate={sr}:duration={secs}"
    noise = f"anoisesrc=seed=1:amplitude=0.05:sample_rate={sr}:duration={secs}"
    layout = "mono" if ch == 1 else "stereo"
    c = f'ffmpeg -y -loglevel error -f lavfi -i "{src}" -f lavfi -i "{noise}" -filter_complex "amix=inputs=2:duration=first,aformat=channel_layouts={layout}" -c:a libmp3lame {enc} {extra} "{out}"'
    r = sh(c); assert r.returncode == 0, r.stderr; return out
def oracle(path, ch):
    r = subprocess.run(f'ffmpeg -loglevel error -i "{path}" -f f32le -ac {ch} -', shell=True, capture_output=True); return len(r.stdout) // (4 * ch)
def patch(path, newname, fn):
    d = bytearray(open(path, "rb").read()); fn(d); p = f"{W}/{newname}.mp3"; open(p, "wb").write(d); return p
cases = []
cases.append(("cbr128_44k_xing", gen("cbr128_44k_xing", 30, 44100, 2, "-b:a 128k"), 2, "clean"))
cases.append(("cbr192_44k_noxing", gen("cbr192_44k_noxing", 30, 44100, 2, "-b:a 192k", "-write_xing 0"), 2, "clean"))
cases.append(("vbr_q2_44k", gen("vbr_q2_44k", 30, 44100, 2, "-q:a 2"), 2, "clean"))
cases.append(("cbr128_48k", gen("cbr128_48k", 30, 48000, 2, "-b:a 128k"), 2, "clean"))
cases.append(("mono_22k_mpeg2", gen("mono_22k_mpeg2", 20, 22050, 1, "-b:a 64k"), 1, "clean"))
cases.append(("id3v2_tagged", gen("id3v2_tagged", 20, 44100, 2, "-b:a 128k", '-id3v2_version 3 -metadata title="Fixture" -metadata artist="Choom"'), 2, "clean"))
cases.append(("crosses_65536x", gen("crosses_65536x", 5, 44100, 2, "-b:a 128k"), 2, "clean"))   # 220500 frames = 3.36 chunks
base = cases[0][1]
cases.append(("truncated_70pct", patch(base, "truncated_70pct", lambda d: d.__delitem__(slice(int(len(d) * .7), None))), 2, "short"))
cases.append(("corrupt_mid_20k", patch(base, "corrupt_mid_20k", lambda d: d.__setitem__(slice(len(d)//2, len(d)//2 + 20000), bytes([0x5a]) * 20000)), 2, "damaged"))
cases.append(("corrupt_near_end_8k", patch(base, "corrupt_near_end_8k", lambda d: d.__setitem__(slice(len(d) - 20000, len(d) - 12000), bytes([0x5a]) * 8000)), 2, "damaged"))
def liar(d):
    i = d.find(b"Xing"); i = i if i >= 0 else d.find(b"Info"); assert i > 0; d[i + 8:i + 12] = struct.pack(">I", struct.unpack(">I", d[i + 8:i + 12])[0] * 2)
cases.append(("misleading_xing_2x", patch(base, "misleading_xing_2x", liar), 2, "liar"))
fails = 0; rows = []
for name, path, ch, kind in cases:
    o = oracle(path, ch); out = subprocess.run([SCAN, path, str(o)], capture_output=True, text=True).stdout.strip(); kv = dict(x.split("=") for x in out.split())
    ok = kv["ok"] == "1"
    if kind == "clean": ok = ok and kv["state"] == "Complete" and kv["resyncs"] == "0" and (kv["hdrframes"] in ("-1", kv["frames"]))
    elif kind == "short": ok = ok and kv["state"] == "Complete" and (kv["truncfinal"] == "1" or kv["hdrframes"] != kv["frames"])   # physical scan agrees with decoder; header exposes the loss
    elif kind == "damaged": ok = ok and int(kv["junk"]) > 0 and int(kv["hdrframes"]) > int(kv["frames"])                               # scan sees skipped region; header says frames are missing
    elif kind == "liar": ok = ok and kv["state"] == "Complete" and abs(int(kv["hdrframes"]) - 2 * int(kv["frames"])) <= 2
    fails += (not ok); rows.append((name, "PASS" if ok else "FAIL", o, out))
for r in rows: print(f"{r[1]}  {r[0]:22s} ffmpeg_decoded={r[2]:8d}  {r[3]}")
print(f"{len(rows)} fixtures, {fails} failed"); sys.exit(1 if fails else 0)

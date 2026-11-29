#!/usr/bin/env python3
"""Gate a physical-board gameplay capture, not a hosted-runner FPS estimate."""
import argparse
import re
import statistics
import sys
from pathlib import Path

PATTERN = re.compile(
    r"NES perf: ([\d.]+) FPS emu=([\d.]+) FPS input=(\d+) us "
    r"core\+queue=(\d+) us worst=(\d+) us over-budget=(\d+)/120 "
    r"displayWait=(\d+) us/frame volume=(\d+)% audioDrops=(\d+) audioStarves=(\d+)"
)

def evaluate(text, min_windows=30, min_fps=59.0, max_late_fraction=.05, skip=2):
    rows = [tuple(map(float, m.groups())) for m in PATTERN.finditer(text)]
    # First retained row establishes cumulative audio counters; compare all later windows.
    rows = rows[skip:]
    if len(rows) < min_windows:
        return False, f"Insufficient capture: {len(rows)} windows, need {min_windows}"
    fps = [r[0] for r in rows]
    emu = [r[1] for r in rows]
    late = sum(r[5] for r in rows) / (120 * len(rows))
    drops = sum(max(0, b[8] - a[8]) for a, b in zip(rows, rows[1:]))
    starves = sum(max(0, b[9] - a[9]) for a, b in zip(rows, rows[1:]))
    reset = any(b[8] < a[8] or b[9] < a[9] for a, b in zip(rows, rows[1:]))
    errors = []
    if min(fps) < min_fps: errors.append("display FPS")
    if min(emu) < min_fps: errors.append("emulation FPS")
    if late > max_late_fraction: errors.append("late frames")
    if drops or starves or reset: errors.append("audio discontinuity or reset")
    if "LCD async output ready" not in text: errors.append("async LCD startup not confirmed")
    if "PCM output task ready" not in text: errors.append("PCM startup not confirmed")
    if "MMC3 ROM preload: PSRAM" not in text: errors.append("MMC3 PSRAM preload not confirmed")
    if "LCD DMA timeout" in text or "LCD frame queue stalled" in text: errors.append("LCD failure")
    summary = (f"{len(rows)} windows: display avg/min {statistics.mean(fps):.2f}/{min(fps):.2f} FPS, "
               f"emu avg/min {statistics.mean(emu):.2f}/{min(emu):.2f} FPS, late {late:.1%}, "
               f"drops {drops}, starvation timeouts {starves}, "
               f"mean display wait {statistics.mean(r[6] for r in rows):.0f} us/frame")
    return not errors, summary + ("; FAIL: " + ", ".join(errors) if errors else "; PASS")

def self_test():
    startup = "LCD async output ready\nPCM output task ready\nMMC3 ROM preload: PSRAM\n"
    line = ("NES perf: 60.10 FPS emu=60.10 FPS input=1000 us core+queue=9000 us "
            "worst=14000 us over-budget=0/120 displayWait=5 us/frame volume=70% audioDrops=0 audioStarves=0\n")
    good = startup + line * 32
    assert evaluate(good)[0]
    assert not evaluate(good.replace("60.10 FPS", "40.00 FPS"))[0]
    assert not evaluate(good.replace("PCM output task ready", "PCM output task unavailable"))[0]
    assert not evaluate(good + line.replace("audioDrops=0", "audioDrops=1"))[0]
    assert not evaluate(startup + line)[0]
    print("Hardware log gate self-tests passed")

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture", nargs="?")
    p.add_argument("--self-test", action="store_true")
    p.add_argument("--min-windows", type=int, default=30)
    p.add_argument("--min-fps", type=float, default=59.0)
    p.add_argument("--skip", type=int, default=2)
    args = p.parse_args()
    if args.self_test: self_test()
    elif args.capture:
        ok, summary = evaluate(Path(args.capture).read_text(errors="replace"), args.min_windows, args.min_fps, skip=args.skip)
        print(summary)
        sys.exit(0 if ok else 1)
    else: p.error("capture or --self-test required")

#!/usr/bin/env python3
"""Reads a frame list ([debug] frame_list=1, src/core/frame_list.h: frames-<date>-<time>.csv beside mod.log) and prints how the
presents the meters were drawn on are spaced, and how long the mod held each one.

Usage:  python -I tools/frame-pacing.py <frames-*.csv>

With NVIDIA Smooth Motion the presents come in pairs (a generated frame and the game's own; at a 60 fps game their real Present
calls are about 0.3 ms apart, then about 16 ms to the next pair; the owner's races of 2026-12-13 to 2026-12-15). The tool splits the gaps between drawn presents at 8 ms into "inside a pair" and "between pairs"
and prints the median of each, plus the time from entering the hook to calling the real Present (the mod's own work, and any
[debug] draw_delay_us). Pure Python, no packages; nothing here touches the game.
"""
import csv
import statistics
import sys


def main():
    path = sys.argv[1]
    with open(path, newline='', encoding='utf-8') as f:
        first = f.readline()
        freq = int(first.split('QueryPerformanceFrequency ')[1].split(';')[0])
        rows = [r for r in csv.DictReader(f) if r['outcome'] == 'drawn']
    if len(rows) < 3:
        print(f'{path}: {len(rows)} drawn presents, too few to measure')
        return
    ms = 1000.0 / freq
    calls = [int(r['call_qpc']) for r in rows]
    gaps = [(b - a) * ms for a, b in zip(calls, calls[1:])]
    held = [(int(r['call_qpc']) - int(r['enter_qpc'])) * ms for r in rows]
    inside = [g for g in gaps if g < 8.0]
    between = [g for g in gaps if g >= 8.0]
    span = (calls[-1] - calls[0]) * ms / 1000.0
    print(f'{path}')
    print(f'  drawn presents: {len(rows)} over {span:.1f} s ({len(rows) / span:.0f} a second)')
    if inside:
        print(f'  gaps inside a pair (< 8 ms):   {len(inside)}, median {statistics.median(inside):.2f} ms')
    if between:
        print(f'  gaps between pairs (>= 8 ms):  {len(between)}, median {statistics.median(between):.2f} ms')
    held.sort()
    print(f'  hook entered to real Present: median {statistics.median(held):.2f} ms, 99 % {held[int(0.99 * (len(held) - 1))]:.2f} ms, '
          f'longest {held[-1]:.2f} ms')


main()

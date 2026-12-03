#!/usr/bin/env python3
"""Reads a flight-recorder file (src/meters/gamemem/flight_recorder.h, [meters] capture=1) and prints what each block of the car's memory did.

Usage:  python tools/analyze-capture.py <capture-*.bin> [section ...]
Sections (default all): summary tyres wheels boost lateral accel scan

The recorder writes, four times a second while a car is driven, fixed windows of the car's memory; this tool turns them into numbers you can read:
which floats move, how far, and how they move against the speed and the rpm the skin reads. Nothing here touches the game. Pure Python, no packages.
"""
import math
import struct
import sys


def read_capture(path):
    data = open(path, 'rb').read()
    if data[:8] != b'RMMCAP01':
        raise SystemExit('not a capture file')
    (hlen,) = struct.unpack_from('<I', data, 8)
    header = data[12:12 + hlen].decode('utf8', 'replace')
    blocks = {}
    for line in header.splitlines():
        if line.startswith('block '):
            parts = line.split()
            blocks[int(parts[1])] = {'kind': parts[3], 'base': int(parts[5], 16), 'size': int(parts[7].rstrip(':'), 16)}
    pos = 12 + hlen
    records = []
    while pos + 8 <= len(data):
        magic, length = struct.unpack_from('<II', data, pos)
        if magic != 0x31434552 or pos + 8 + length > len(data):
            break
        body = data[pos + 8:pos + 8 + length]
        pos += 8 + length
        ms, speed, rpm, gear, limit, count = struct.unpack_from('<QfffI', body, 0) if False else (None,) * 6
        ms = struct.unpack_from('<Q', body, 0)[0]
        speed, rpm = struct.unpack_from('<ff', body, 8)
        gear = struct.unpack_from('<i', body, 16)[0]
        limit = struct.unpack_from('<f', body, 20)[0]
        count = struct.unpack_from('<I', body, 24)[0]
        p = 28
        rec = {'ms': ms, 'speed': speed, 'rpm': rpm, 'gear': gear, 'limit': limit, 'blocks': {}}
        for _ in range(count):
            bid, ok, size = struct.unpack_from('<HHI', body, p)
            p += 8
            rec['blocks'][bid] = (ok, body[p:p + size])
            p += size
        records.append(rec)
    return header, blocks, records


def layout_shift(header):
    """How far the state's engine region and everything after it sit from the studied build (the 'layout shift:' line; 0 in files made before it)."""
    for line in header.splitlines():
        if line.startswith('layout shift: '):
            return int(line.split()[2], 16)
    return 0


def floats(raw):
    n = len(raw) // 4
    return struct.unpack('<%df' % n, raw[:n * 4])


def corr(a, b):
    n = len(a)
    if n < 3:
        return 0.0
    ma, mb = sum(a) / n, sum(b) / n
    va = sum((x - ma) ** 2 for x in a)
    vb = sum((y - mb) ** 2 for y in b)
    if va <= 0 or vb <= 0:
        return 0.0
    return sum((x - ma) * (y - mb) for x, y in zip(a, b)) / math.sqrt(va * vb)


def sane(v):
    return not (math.isnan(v) or math.isinf(v)) and abs(v) < 1e7


def summary(header, blocks, records):
    print('records: %d, from %.1f s to %.1f s (%.1f minutes of driving records)' % (
        len(records), records[0]['ms'] / 1000.0, records[-1]['ms'] / 1000.0, len(records) * 0.25 / 60.0))
    gaps = [i for i in range(1, len(records)) if records[i]['ms'] - records[i - 1]['ms'] > 3000]
    print('separate drives (gaps over 3 s):', len(gaps) + 1)
    for bid, info in sorted(blocks.items()):
        have = [r for r in records if bid in r['blocks']]
        ok = sum(1 for r in have if r['blocks'][bid][0])
        print('  block %2d %s base 0x%X size 0x%X: readable in %d of %d records that have it' % (bid, info['kind'], info['base'], info['size'], ok, len(have)))
    print('speed km/h: max %.0f; rpm: max %.0f; rev limits seen: %s' % (
        max(r['speed'] for r in records), max(r['rpm'] for r in records), sorted(set(round(r['limit']) for r in records))))


def tyres(records):
    rows = [r['blocks'][20][1] for r in records if 20 in r['blocks'] and r['blocks'][20][0]]
    rows += [r['blocks'][21][1] for r in records if 21 in r['blocks'] and r['blocks'][21][0]]
    print('tyre array (on the car object, or on its actor): %d records with it readable' % len(rows))
    if not rows:
        return
    nums = sorted(set(struct.unpack_from('<i', raw, 8)[0] for raw in rows))
    print('number of entries seen:', nums)
    series = {}
    for raw in rows:
        num = struct.unpack_from('<i', raw, 8)[0]
        for i in range(min(num, 8)):
            vals = struct.unpack_from('<16f', raw, 16 + i * 64)
            for j, v in enumerate(vals):
                series.setdefault((i, j), []).append(v)
    for (i, j), vs in sorted(series.items()):
        good = [v for v in vs if sane(v)]
        if not good or max(good) == min(good):
            continue
        print('  tyre %d float %2d (offset 0x%02X): min %10.3f  max %10.3f  mean %10.3f  first %10.3f  last %10.3f' % (
            i, j, j * 4, min(good), max(good), sum(good) / len(good), good[0], good[-1]))

WHEEL_BASE, WHEEL_STRIDE = 0xF9B8, 0x3C0   # found in the second capture (2026-11-30): three temperatures (kelvin) per wheel, a wheel structure every 0x3C0
                                           # (the studied build's place; it moves with the layout shift, as the engine region does)


def wheels(records, shift):
    """Tyre temperatures from the whole-state dumps: three floats in kelvin at state+0xF9B8 (+ the layout shift) + wheel*0x3C0 (wheels 0 to 3: rear left,
    rear right, front left, front right)."""
    full = [r for r in records if 40 in r['blocks'] and r['blocks'][40][0]]
    print('whole-state dumps: %d' % len(full))
    if not full:
        return
    for w in range(4):
        off = WHEEL_BASE + shift + w * WHEEL_STRIDE
        series = [struct.unpack_from('<3f', r['blocks'][40][1], off) for r in full]
        good = [s for s in series if all(sane(v) and 200 < v < 500 for v in s)]
        if not good:
            print('  wheel %d: no plausible temperatures at +0x%X' % (w, off))
            continue
        c = lambda v: v - 273.15
        print('  wheel %d (+0x%05X): start %.1f/%.1f/%.1f C, end %.1f/%.1f/%.1f C, hottest %.1f C' % (
            w, off, c(good[0][0]), c(good[0][1]), c(good[0][2]), c(good[-1][0]), c(good[-1][1]), c(good[-1][2]), c(max(max(s) for s in good))))


def lateral(records):
    out = []
    for r in records:
        if not all(r['blocks'][b][0] for b in (2, 3, 4)):
            continue
        v = struct.unpack_from('<4f', r['blocks'][2][1], 0xA0)
        axis = struct.unpack_from('<4f', r['blocks'][3][1], 0x30)
        flag = struct.unpack_from('<B', r['blocks'][4][1], 0x10)[0]
        div = struct.unpack_from('<f', r['blocks'][4][1], 0x14)[0]
        if flag == 0 and div:
            out.append((r['ms'], sum(a * b for a, b in zip(v[:3], axis[:3])) / div, r['speed'], v, axis, div))
    print('lateral G as the game computes it (vector at +0xD9A0 dot axis at +0x4B0, over the divisor in block 4): %d samples' % len(out))
    if out:
        g = [o[1] for o in out]
        print('  min %.2f  max %.2f  mean %.3f; divisor %.3f; example vector %s axis %s' % (min(g), max(g), sum(g) / len(g), out[0][5], tuple(round(x, 3) for x in out[0][3][:3]), tuple(round(x, 3) for x in out[0][4][:3])))


def scan(records, bid, name, top=14):
    rows = [floats(r['blocks'][bid][1]) for r in records if r['blocks'][bid][0]]
    if not rows:
        print('%s: nothing readable' % name)
        return
    rpm = [r['rpm'] for r in records if r['blocks'][bid][0]]
    spd = [r['speed'] for r in records if r['blocks'][bid][0]]
    base = None
    cands = []
    for k in range(len(rows[0])):
        col = [row[k] for row in rows]
        if not all(sane(v) for v in col):
            continue
        lo, hi = min(col), max(col)
        if hi - lo < 1e-6:
            continue
        cands.append((k, lo, hi, corr(col, rpm), corr(col, spd)))
    print('%s: %d of %d floats move' % (name, len(cands), len(rows[0])))
    print('  by correlation with rpm:')
    for k, lo, hi, cr, cs in sorted(cands, key=lambda c: -abs(c[3]))[:top]:
        print('    +0x%03X  min %12.4f  max %12.4f  corr rpm %+.2f speed %+.2f' % (k * 4, lo, hi, cr, cs))
    print('  by range (the widest movers):')
    for k, lo, hi, cr, cs in sorted(cands, key=lambda c: -(c[2] - c[1]))[:top]:
        print('    +0x%03X  min %12.4f  max %12.4f  corr rpm %+.2f speed %+.2f' % (k * 4, lo, hi, cr, cs))


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    header, blocks, records = read_capture(sys.argv[1])
    shift = layout_shift(header)
    want = sys.argv[2:] or ['summary', 'tyres', 'wheels', 'boost', 'lateral', 'accel', 'scan']
    if not records:
        raise SystemExit('no records')
    if 'summary' in want:
        print('layout shift: %s0x%X' % ('-' if shift < 0 else '', abs(shift)))
        summary(header, blocks, records)
    if 'tyres' in want:
        tyres(records)
    if 'wheels' in want:
        wheels(records, shift)
    if 'boost' in want:
        scan(records, 1, 'engine region of the state (+0x%X), boost and turbo are expected here' % blocks[1]['base'], 20)
    if 'lateral' in want:
        lateral(records)
    if 'accel' in want:
        scan(records, 7, "physics part of the car object (+0xF00; GetPhysicsAcceleration at +0xFE4)", 12)
    if 'scan' in want:
        scan(records, 2, 'velocity region of the state (+0xD900)', 10)
        scan(records, 5, 'downforce region of the state (+0xE800)', 6)
        scan(records, 6, 'head of the car object', 6)


if __name__ == '__main__':
    main()

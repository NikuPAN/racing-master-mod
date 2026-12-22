"""Find frames of a game recording where the meters' fixed white print is missing.

Usage: python -I tools/count-blinks.py <ffmpeg.exe> <video.mp4> <out.txt> [crop=640:640:1920:732]
The crop is scaled to 320x320. A pixel counts as "white print" when all channels are above 200. For each frame the
reference is the set of pixels that are white in at least 70 % of the frames within +-60 frames (the printed numbers,
labels and rim that do not move), and the score is the share of that set that is white in this frame. Scores are
reported per zone (tyres, dial left half, dial right half, G meter) so a partial loss can be told from a whole one.
"""
import subprocess
import sys

import numpy as np

ff, video, out = sys.argv[1], sys.argv[2], sys.argv[3]
crop = sys.argv[4] if len(sys.argv) > 4 else '640:640:1920:732'
S = 320
cmd = [ff, '-hide_banner', '-loglevel', 'error', '-i', video, '-vf', f'crop={crop},scale={S}:{S}:flags=area',
       '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-']
p = subprocess.Popen(cmd, stdout=subprocess.PIPE)
frame_bytes = S * S * 3
packed = []
while True:
    b = p.stdout.read(frame_bytes)
    if len(b) < frame_bytes:
        break
    a = np.frombuffer(b, np.uint8).reshape(S, S, 3)
    packed.append(np.packbits((a > 200).all(axis=2)))
p.wait()
n = len(packed)
P = np.stack(packed)
del packed


def unpack(lo, hi):
    return np.unpackbits(P[lo:hi], axis=1)[:, :S * S].reshape(hi - lo, S, S)


zones = {
    'tyres': (slice(70, 145), slice(190, 265)),
    'dialL': (slice(150, 310), slice(150, 228)),
    'dialR': (slice(150, 310), slice(228, 305)),
    'g': (slice(230, 310), slice(70, 150)),
}
H, B = 60, 30
rows = []
for start in range(0, n, B):
    end = min(n, start + B)
    lo, hi = max(0, start - H), min(n, end + H)
    win = unpack(lo, hi)
    ref = win.sum(axis=0, dtype=np.uint16) >= 0.7 * (hi - lo)
    for i in range(start, end):
        w = win[i - lo]
        rec = [i]
        for ys, xs in zones.values():
            r = ref[ys, xs]
            k = int(r.sum())
            rec.append((w[ys, xs][r].sum() / k) if k >= 20 else -1.0)
        rows.append(rec)

fps = 59.5
low = 0
with open(out, 'w', encoding='utf-8') as f:
    f.write(f'frames {n}\n')
    for r in rows:
        vals = [v for v in r[1:] if v >= 0]
        if vals and min(vals) < 0.6:
            low += 1
            f.write('%6d %7.2fs  ' % (r[0], r[0] / fps) + '  '.join('%s %.2f' % (k, v) for k, v in zip(zones, r[1:])) + '\n')
print('frames', n, 'low', low)

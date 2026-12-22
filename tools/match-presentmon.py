"""Match the mod's frame list with PresentMon's CSV for one race.

usage: python -I tools/match-presentmon.py <frames.csv> <presentmon.csv>
"""
import csv
import sys
from bisect import bisect_left
from collections import Counter, defaultdict

frames_path, pm_path = sys.argv[1], sys.argv[2]

# --- the mod's list
with open(frames_path, newline='') as f:
    first = f.readline()
    freq = int(first.split('QueryPerformanceFrequency ')[1].split(';')[0])
    mod = list(csv.DictReader(f))
for r in mod:
    r['enter'] = int(r['enter_qpc']); r['call'] = int(r['call_qpc']); r['back'] = int(r['back_qpc'])
    r['chain'] = r['swap_chain'].upper().lstrip('0')
print(f'mod list: {len(mod)} presents, clock {freq} Hz')

# --- PresentMon
with open(pm_path, newline='', encoding='utf-8-sig') as f:
    pm = list(csv.DictReader(f))
cols = list(pm[0].keys())
print(f'PresentMon: {len(pm)} rows; columns: {", ".join(cols)}')
for r in pm:
    r['chain'] = r['SwapChainAddress'].upper().replace('0X', '').lstrip('0')
print('PresentMon rows per application / swap chain / runtime / mode / flags / sync:')
for k, n in Counter((r['Application'], r['chain'], r.get('PresentRuntime'), r.get('PresentMode'), r.get('PresentFlags'), r.get('SyncInterval')) for r in pm).most_common(20):
    print(f'  {n:6d}  {k}')
print('mod rows per swap chain:', Counter(r['chain'] for r in mod).most_common(10))

def f_or_none(x):
    try:
        return float(x)
    except (TypeError, ValueError):
        return None

# Present call time in PresentMon: CPUStartQPC is when the CPU started the frame; MsCPUBusy later is the Present call.
start_col = 'CPUStartQPC'
for r in pm:
    s = f_or_none(r.get(start_col))
    busy = f_or_none(r.get('MsCPUBusy'))
    r['start'] = s
    r['call'] = f_or_none(r.get('TimeInQPC'))
    r['shown'] = f_or_none(r.get('MsUntilDisplayed'))

# --- match, per swap chain, each PresentMon row to the mod row whose call time is nearest
by_chain = defaultdict(list)
for r in mod:
    by_chain[r['chain']].append(r)
for lst in by_chain.values():
    lst.sort(key=lambda r: r['call'])
offsets = []
unmatched = []
matched = []
for r in pm:
    lst = by_chain.get(r['chain'])
    if not lst or r['call'] is None:
        unmatched.append(r); continue
    keys = [m['call'] for m in lst] if 'keys' not in r else None
for chain, lst in by_chain.items():
    keys = [m['call'] for m in lst]
    for r in pm:
        if r['chain'] != chain or r['call'] is None:
            continue
        i = bisect_left(keys, r['call'])
        best = None
        for j in (i - 1, i):
            if 0 <= j < len(keys):
                d = r['call'] - keys[j]
                if best is None or abs(d) < abs(best[0]):
                    best = (d, lst[j])
        r['match'] = best
        offsets.append(best[0] * 1000.0 / freq)

offsets.sort()
if offsets:
    q = lambda p: offsets[min(len(offsets) - 1, int(p * len(offsets)))]
    print(f'offset PresentMon call - mod call (ms): min {offsets[0]:.3f} 1% {q(.01):.3f} median {q(.5):.3f} 99% {q(.99):.3f} max {offsets[-1]:.3f}')

tol = 2.0  # ms
game_chains = set(by_chain)
pm_game = [r for r in pm if r['chain'] in game_chains]
pm_other = [r for r in pm if r['chain'] not in game_chains]
print(f'PresentMon rows on swap chains the mod saw: {len(pm_game)}; on others: {len(pm_other)}')
if pm_other:
    print('  others:', Counter((r['chain'], r.get('PresentMode'), r['shown'] is not None) for r in pm_other).most_common(10))

# Race window: from the first to the last 'drawn' row of the mod.
drawn = [r for r in mod if r['outcome'] == 'drawn']
t0, t1 = drawn[0]['call'], drawn[-1]['call']
print(f'race window: {(t1 - t0) / freq:.1f} s, mod presents in it {sum(1 for r in mod if t0 <= r["call"] <= t1)}, drawn {len(drawn)}')
in_race = [r for r in pm if r['call'] is not None and t0 <= r['call'] <= t1]
print(f'PresentMon rows in the race window: {len(in_race)} (displayed {sum(1 for r in in_race if r["shown"] is not None)})')
kinds = Counter()
odd = []
for r in in_race:
    m = r.get('match')
    shown = r['shown'] is not None
    if m is None or abs(m[0] * 1000.0 / freq) > tol:
        kinds[('no mod row within 2 ms', r['chain'] in game_chains, shown)] += 1
        odd.append(r)
    else:
        kinds[(m[1]['outcome'], 'displayed' if shown else 'not displayed')] += 1
        if m[1]['outcome'] != 'drawn' and shown:
            odd.append(r)
for k, n in kinds.most_common():
    print(f'  {n:6d}  {k}')
print('PresentMode in race:', Counter(r.get('PresentMode') for r in in_race).most_common())
print('first odd rows:')
for r in odd[:20]:
    m = r.get('match')
    print('  ', r['chain'], r.get('PresentMode'), r['shown'], None if m is None else (round(m[0] * 1000.0 / freq, 3), m[1]['number'], m[1]['outcome']))

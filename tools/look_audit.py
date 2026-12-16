"""Match bench cosmetic inputs and death labels on a shared monotonic clock.

Each file is a single mission session. Pass host and one guest animation CSV,
then the guest's assigned player number (2..4), not its process number.
"""
from bisect import bisect_left
from collections import Counter, defaultdict
import json
import sys


def collect(rows, side, seat):
    looks, labels = defaultdict(list), defaultdict(list)
    for line in rows:
        if line.startswith('QAlook,'):
            a = line.strip().split(',')
            if len(a) != 26 or a[1] != side:
                raise ValueError('Unexpected cosmetic sample')
            t, epoch, room, actor, life, *values = map(int, a[2:])
            looks[epoch, room, actor, life].append((t, tuple(values)))
        elif line.startswith('E,') and ',skull-' in line:
            _, t, stage, actor, life, value = line.strip().split(',')
            if side == 'H' and (stage != 'skull-queued' or int(value) != seat):
                continue
            if side == 'G' and stage not in ('skull-received', 'skull-drawn'):
                continue
            labels[int(actor), int(life), stage].append(int(t))
    return looks, labels


def compare(host, guest, seat):
    if seat not in (2, 3, 4):
        raise ValueError('Expected guest player number')
    h, sent = collect(host, 'H', seat)
    g, seen = collect(guest, 'G', seat)
    stats = Counter()
    for key, track in g.items():
        if key not in h:
            stats['unknown_actor_samples'] += len(track)
            continue
        source = sorted(h[key])
        times = [v[0] for v in source]
        for at, values in track:
            k = bisect_left(times, at)
            nearest, ref = min(source[max(0, k-1):k+1], key=lambda v: abs(v[0]-at))
            if abs(nearest-at) > 120000:
                stats['outside_window'] += 1
                continue
            stats['pairs'] += 1
            if values[:7] != ref[:7]:
                stats['parts_differ'] += 1
            if -1 in values[7:] or -1 in ref[7:]:
                stats['invalid_tint'] += 1
            elif values[7:] != ref[7:]:
                stats['tints_differ'] += 1
    # Require a queue, receipt and draw in order. Do not count a redraw or
    # use a repeated notification as evidence for another generation.
    for (actor, life, _), times in sent.items():
        receipts = sorted(seen[actor, life, 'skull-received'])
        draws = sorted(seen[actor, life, 'skull-drawn'])
        times.sort()
        for j, t in enumerate(times):
            end = min(t+2000000, times[j+1]) if j+1 < len(times) else t+2000000
            stats['queued'] += 1
            at = bisect_left(receipts, t)
            if at >= len(receipts) or receipts[at] >= end:
                continue
            stats['received'] += 1
            pos = bisect_left(draws, receipts[at])
            if pos < len(draws) and draws[pos] < end:
                stats['drawn'] += 1
    return dict(stats)


if __name__ == '__main__':
    with open(sys.argv[1], encoding='ascii') as host, open(sys.argv[2], encoding='ascii') as guest:
        print(json.dumps(compare(host, guest, int(sys.argv[3])), indent=2))

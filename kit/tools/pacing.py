"""pacing.py [--from S] [--to S] FILE..      how evenly pictures came: reads what TMX_SHOWN=FILE wrote (runtime/src/show_watch.h). Seconds count from the first picture.
Three moments of each picture: the call that shows it; ready = the later one of the call and the card being done (then the window gets it); screen = when the driver says it was seen (in a hidden window this says little)."""
import sys
def words(name, t, even):
    d = sorted((b - a) / 1000 for a, b in zip(t, t[1:])); n = len(d)
    if n < 100: return f'  {name:7} too few pictures ({n})'
    mean = sum(d) / n; step = even or mean; low = lambda part: 1000 / (sum(d[-max(1, int(n * part)):]) / max(1, int(n * part)))      # the mean of the longest 1 % or 0.1 %
    return f'  {name:7} {1000 / mean:7.2f} a second, 1 % low {low(.01):6.1f}, 0.1 % low {low(.001):6.1f}, longest {d[-1]:6.2f} ms, more than 0.25 ms off {100 * sum(abs(x - step) > .25 for x in d) / n:5.1f} %'
def read(file, a=0, b=1e9):
    rows = [tuple(map(int, l.split())) for l in open(file) if l.count(' ') >= 4 and l.endswith('\n')]; rows = [r for r in rows if r[2]]
    if not rows: return []
    t0 = rows[0][0]; return [r for r in rows if a <= (r[0] - t0) / 1e6 < b]
def main(args):
    a, b, step, files = 0., 1e9, None, []
    it = iter(args)
    for x in it:
        if x == '--from': a = float(next(it))
        elif x == '--to': b = float(next(it))
        elif x == '--cap': step = 1000 / float(next(it))
        else: files.append(x)
    for f in files:
        rows = read(f, a, b); print(f'{f}: {len(rows)} pictures')
        if len(rows) < 100: print('  too few pictures: no numbers'); continue
        print(words('call', [r[0] for r in rows], step)); print(words('ready', [max(r[0], r[2]) for r in rows], step)); seen = [r[3] for r in rows if r[3]]
        print(words('screen', seen, step) if len(seen) > len(rows) * .9 else '  screen  the driver did not say'); long = sorted(r[1] - r[0] for r in rows); print(f'  the call itself takes {long[len(long) // 2] / 1000:.2f} ms, 99 % within {long[int(len(long) * .99)] / 1000:.2f}')
if __name__ == '__main__': main(sys.argv[1:]) if len(sys.argv) > 1 else print(__doc__)

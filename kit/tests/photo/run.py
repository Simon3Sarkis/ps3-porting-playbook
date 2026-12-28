"""python tests/photo/run.py [--mutants]     eye: the camera of the photo mode and the order of a large picture; mode: what controller, keyboard and mouse do in it, with a pretended game. --mutants: with planted mistakes, each has to be noticed"""
import os, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; sys.path.insert(0, str(R / 'tools')); import where; O = Path(os.environ.get('TMX_OUT') or Path(tempfile.gettempdir()) / 'tmx_photo_test'); O.mkdir(parents=True, exist_ok=True);      # nothing of it lands in the kit
CL = str(where.CLANG_CL); S = R / 'runtime/parts/photo'; I = R / 'runtime/src'
MUTANTS = [('if (now - since > kSeconds && pictures >= kPictures) return GIVE_UP;', ''), ('&& pictures >= kPictures', ''), ('since = now; pictures = lost = 0;', 'pictures = lost = 0;'), ('lost = 0; return AGAIN;', 'lost = 0; return WAIT;'), ('(float)(cp * sy)', '(float)(-cp * sy)'), ('to = to - h.normal * deep;', ''), ('if (i == 3) return start;', 'if (i == 3) return to;'), ('kAway / far_', '0 / far_'), ('if (room >= kAway) continue;', 'continue;'), ('from + h.normal * (kAway - room)', 'from - h.normal * (kAway - room)'), ('* seconds * slower, 2 * kPi', '* slower * 0.03, 2 * kPi'), ('+ 0.5f) / k', ') / k'), ('px = p % times', 'px = p / times'), ('s == n - 1', 's == 0'), ('std::clamp(to.z, box.low.z, box.high.z)', 'to.z'), ('u * (float)-sr', 'u * (float)sr'), ('if (!h.ahead && !h.right && !h.up) return;', 'e.x += 1e-3;')]
def one(name, text=None):
    d = O / name; d.mkdir(exist_ok=True)
    if text: (d / 'photo_eye.h').write_text(text, 'utf8')
    e = d / 'eye_test.exe'; r = subprocess.run([CL, '-nologo', '-std:c++20', '-O2', '-EHsc', '-W3', '-D_CRT_SECURE_NO_WARNINGS', f'-I{d if text else S}', str(Path(__file__).parent / 'eye_test.cpp'), f'-Fe{e}', f'-Fo{d}/x.obj'], capture_output=True, text=True, errors='replace')
    if r.returncode: sys.exit(r.stdout + r.stderr)
    r = subprocess.run([str(e)], capture_output=True, text=True, timeout=120); return r.returncode, r.stdout
MODE = [('(n.upside ? -.0022 : .0022)', '.0022'), ('if (upside_kept) upside_kept(n.upside); ', ''), ('upside_kept ? upside_kept(-1) : keep.upside', 'false'), (' || seconds() - stepped < .5', ''), ('++flips < 20 || ', ''), ('shows no camera any more"); shut();', 'shows no camera any more");'), ('if (from_play) game.stand(false); /*', '/*'), ('colour_override(nullptr); ', ''), ('pads_take(false); ', ''), ('if (from_play && game.still()) game.stand(false);', ''), ('game.stand(false);', ''), ('n.stopped = true; } return; } n.stopped', 'n.stopped = true; } } n.stopped'), ('(leave_ && (n.stopped || card_news().work != Work::TAKING))', '(leave_ && card_news().work != Work::TAKING)'), ('card_cancel(); n.stopped = true; } return;', 'n.stopped = true; } return;'), ('if (n.stopped) leave_ = true; card_cancel();', 'card_cancel();'), ('card_cancel(), n.stopped = leave_ = true;', ''), ('tr(w.more.empty() ? "The picture could not be saved." : w.more)', 'tr("The picture could not be saved.")'), ('". " + tr(w.more)', '""'), ('return; } n.stopped = false;', 'return; }'), ('|| !game.still()) {', ') {'), ('press.waits = false; }', '}'), ('if (any && t - press.since < 2) return;', ''), ('key(keys.r), t)) n.eye = n.start;', 'key(keys.r), t)) ;'), ('m.up = (b[input::R2] - b[input::L2])', 'm.up = (b[input::L2] - b[input::R2])'), ('two(keys.a, keys.d)', 'two(keys.d, keys.a)'), ('const float none[8]{}; photo_look_set(none);', ''),
    ('n.hide.mine = !n.hide.mine', 'n.hide.others = !n.hide.others'), ('kTimes[n.times], kShapes[n.shape].shape, n.light', 'kTimes[n.times], 0, n.light'), ('d < 0 ? 3000 :', ''), ('w.file.substr(cut == string::npos ? 0 : cut + 1)', 'w.file'), ('if (n.hidden) n.hidden = false; else leave_ = true;', 'leave_ = true;'), ('card_smoke(true); ', ''), ('n.unsharp == 1, n.unsharp == 2', 'n.unsharp == 2, n.unsharp == 1'), ('clicked && over != ov::PANEL_NOTHING', 'false'), ('n.times = keep.times;', '')]
def mode(name, text=None):
    d = O / name; d.mkdir(exist_ok=True); src = S / 'photo.cpp'
    if text: src = d / 'photo.cpp'; src.write_text(text.replace('#include "../../launcher/', f'#include "{(R / "launcher").as_posix()}/'), 'utf8')
    e = d / 'mode_test.exe'; r = subprocess.run([CL, '-nologo', '-std:c++20', '-O1', '-EHsc', '-W0', '-arch:AVX2', '-D_CRT_SECURE_NO_WARNINGS', '-DNOMINMAX', '-DTMX_PHOTO_PRETENDED', f'-I{S}', f'-I{I}', f'-I{R}/runtime/include', f'-I{R}/third_party', f'-I{R}/launcher', f'-I{R}/launcher/shared', f'-I{R}/launcher/src', str(Path(__file__).parent / 'mode_test.cpp'), str(src), str(I / 'menu_texts.cpp'), f'-Fe{e}', f'-Fo{d}/', '-link', 'user32.lib', 'shell32.lib', 'ole32.lib', 'advapi32.lib'], capture_output=True, text=True, errors='replace')
    if r.returncode: sys.exit((r.stdout + r.stderr)[:3000])
    try: r = subprocess.run([str(e)], capture_output=True, text=True, timeout=60, errors='replace')
    except subprocess.TimeoutExpired: return 99, 'does not end\n'
    return r.returncode, r.stdout
c, t = one('own'); print(t, end=''); m, t = mode('mode'); print(t, end=''); c |= m
if '--mutants' in sys.argv:
    s = (S / 'photo_eye.h').read_text('utf8'); missed = 0
    for i, (a, b) in enumerate(MUTANTS):
        assert s.count(a) == 1, (a, s.count(a)); r, _ = one(f'm{i}', s.replace(a, b)); missed += r == 0; print('noticed' if r else 'NOT NOTICED', ':', a, '->', b)
    s = (S / 'photo.cpp').read_text('utf8'); from concurrent.futures import ThreadPoolExecutor
    for a, b in MODE: assert s.count(a) >= 1, a
    with ThreadPoolExecutor(6) as ex: res = list(ex.map(lambda k: mode(f'p{k}', s.replace(*MODE[k], 1))[0], range(len(MODE))))
    for (a, b), r in zip(MODE, res): missed += r == 0; print('noticed' if r else 'NOT NOTICED', ':', a, '->', b)
    MUTANTS += MODE
    print(f'{len(MUTANTS) - missed} of {len(MUTANTS)} planted mistakes noticed'); c |= missed != 0
sys.exit(c)

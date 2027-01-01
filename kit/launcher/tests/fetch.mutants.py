"""Does fetch_test notice mistakes in the setup's downloads?  python ../kit/launcher/tests/fetch.mutants.py OUT [NUMBER ...]      after `build.py tests`, in the game's folder. Each one is put into a copy of fetch.cpp and linked with the other parts (changed.py), and the test has to fail; four at a time. Nothing real is needed, nothing goes to the internet"""
import re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import changed
sys.stdout.reconfigure(encoding='utf-8'); out = Path(sys.argv[1]).resolve(); out.mkdir(parents=True, exist_ok=True)
MISTAKES = [('== p.sha256;', '!= "";', 'the sum is not looked at'), ('have != p.bytes) { g = Got::AGAIN;', 'false) { g = Got::AGAIN;', 'half a file is taken for done'), ('from ? L"ab" : L"wb"', 'L"ab"', 'a server that begins anew: added to what is there'), ('a != std::format(L"bytes {}-{}/{}", from, p.bytes - 1, p.bytes)', 'false', 'goes on at another place'),
    ('!a.empty() && a != std::to_wstring(p.bytes)', 'false && !a.empty()', 'another size is not said at once'), ('if (too_much) fs::remove(part, e);', '', 'the bad beginning stays'), ('stop = true; request.close();', 'stop = true;', 'a stop waits for the server'), ('if (code == 404 || code == 410)', 'if (false)', 'the missing file is called an error'), ('code >= 500 || code == 429 ? Got::AGAIN : Got::NEVER', 'Got::NEVER', 'no other try after an error of the server'),
    ('fs::remove(part, e); why = "What came', 'why = "What came', 'a wrong file is not thrown away'), ('!strncmp(t, "http://127.0.0.1:", 17)', 'true', 'the address for tests may lead anywhere'), ('from = 0; if (const std::wstring a = header(WINHTTP_QUERY_CONTENT_LENGTH)', 'if (const std::wstring a = header(WINHTTP_QUERY_CONTENT_LENGTH)', 'counts on after the server has begun anew')]
def one(job):
    i, (a, b, what) = job; d = out / f'm{i:02}'
    if bad := PROGRAM.make(d, 'src/fetch.cpp', a, b): return i, what, bad
    t = subprocess.run([sys.executable, str(Path(__file__).parent / 'fetch_test.py'), str(d / 'fetch_test.exe'), str(d / 't')], capture_output=True, text=True, encoding='utf8', errors='replace', creationflags=changed.LOW); lines = re.findall(r'FAILED line (\d+)', t.stdout); shutil.rmtree(d, ignore_errors=True)
    return i, what, f'noticed: {lines[:4]}' if lines else 'NOT NOTICED' if not t.returncode else 'broke: ' + (t.stdout + t.stderr)[-300:]
if __name__ == '__main__':
    PROGRAM = changed.Program(changed.where.need_game(), 'tests/fetch_test.exe'); only = [int(x) for x in sys.argv[2:]]; jobs = [(-1, ('', None, 'no mistake'))] + [(i, m) for i, m in enumerate(MISTAKES) if not only or i in only]
    with ThreadPoolExecutor(4) as x: res = list(x.map(one, jobs))
    missed = res[0][2] != 'NOT NOTICED'; print('without a mistake:', res[0][2])
    for i, what, how in res[1:]: print(f'{i:2} {what}: {how}'); missed += not how.startswith('noticed')
    print(f'{len(res) - 1} mistakes, {missed} not noticed or not tried'); sys.exit(missed != 0)

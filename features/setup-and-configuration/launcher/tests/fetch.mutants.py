"""Does fetch_test notice mistakes in the setup's downloads?  python launcher/tests/fetch.mutants.py OUT      each one is put into a copy of fetch.cpp, built, and the test has to fail. Nothing real is needed, nothing goes to the internet"""
import re, shutil, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]; O = R.parent / 'build/release'; out = Path(sys.argv[1]).resolve(); out.mkdir(parents=True, exist_ok=True)
MISTAKES = [('== p.sha256;', '!= "";', 'the sum is not looked at'), ('have != p.bytes) { g = Got::AGAIN;', 'false) { g = Got::AGAIN;', 'half a file is taken for done'), ('from ? L"ab" : L"wb"', 'L"ab"', 'a server that begins anew: added to what is there'), ('a != std::format(L"bytes {}-{}/{}", from, p.bytes - 1, p.bytes)', 'false', 'goes on at another place'),
    ('!a.empty() && a != std::to_wstring(p.bytes)', 'false && !a.empty()', 'another size is not said at once'), ('if (too_much) fs::remove(part, e);', '', 'the bad beginning stays'), ('stop = true; request.close();', 'stop = true;', 'a stop waits for the server'), ('if (code == 404 || code == 410)', 'if (false)', 'the missing file is called an error'), ('code >= 500 || code == 429 ? Got::AGAIN : Got::NEVER', 'Got::NEVER', 'no other try after an error of the server'),
    ('fs::remove(part, e); why = "What came', 'why = "What came', 'a wrong file is not thrown away'), ('!strncmp(t, "http://127.0.0.1:", 17)', 'true', 'the address for tests may lead anywhere'), ('from = 0; if (const std::wstring a = header(WINHTTP_QUERY_CONTENT_LENGTH)', 'if (const std::wstring a = header(WINHTTP_QUERY_CONTENT_LENGTH)', 'counts on after the server has begun anew')]
src = (R / 'src/fetch.cpp').read_bytes().decode('utf8'); missed = 0
if __name__ == '__main__':
    for i, (a, b, what) in enumerate(MISTAKES):
        if sys.argv[2:] and str(i) not in sys.argv[2:]: continue      # only these numbers
        if src.count(a) != 1: print(f'{i} is there {src.count(a)} times: {a[:60]}'); missed += 1; continue
        (R / 'src/fetch.cpp').write_bytes(src.replace(a, b).encode('utf8'))
        try: r = subprocess.run([sys.executable, str(R / 'build.py'), 'tests', '--input-layer', '--jobs', '1'], capture_output=True, text=True, errors='replace')
        finally: (R / 'src/fetch.cpp').write_bytes(src.encode('utf8'))
        if r.returncode: print(f'{i} does not build: {what}', r.stdout[-300:]); missed += 1; continue
        t = subprocess.run([sys.executable, str(Path(__file__).parent / 'fetch_test.py'), str(O / 'tests/fetch_test.exe'), str(out / str(i))], capture_output=True, text=True, errors='replace'); ok = t.returncode != 0; missed += not ok; lines = re.findall(r'FAILED line (\d+)', t.stdout); print(f'{i} {"noticed" if ok else "NOT NOTICED"}: {what} {lines[:4]}', flush=True)
    subprocess.run([sys.executable, str(R / 'build.py'), 'tests', '--input-layer', '--jobs', '1'], capture_output=True); print(f'{len(MISTAKES)} mistakes, {missed} missed'); sys.exit(missed != 0)

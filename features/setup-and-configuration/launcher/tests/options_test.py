# python options_test.py "PATH/Twisted Metal.exe"   a slip on the command line must end with code 2 and a message, never with a window; a right line still works
import subprocess, sys, tempfile, os, json
exe = sys.argv[1]; bad = 0; out = os.path.join(tempfile.mkdtemp(), 'list.json')
for line, code in [(['--list-options'], 2), (['--help'], 2), (['--hiden'], 2), (['--data'], 2), (['nonsense'], 2), (['--hidden', '--root'], 2), (['--list-options', out], 0)]:
    try: r = subprocess.run([exe] + line, capture_output=True, text=True, timeout=5, startupinfo=subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=0)); got = r.returncode; said = 'Nothing was started' in r.stderr
    except subprocess.TimeoutExpired: got = said = 'still running'
    ok = got == code and (code != 2 or said is True); bad += not ok; print('ok ' if ok else 'BAD', line, got)
print(len(json.load(open(out))), 'settings listed'); sys.exit(bad != 0)

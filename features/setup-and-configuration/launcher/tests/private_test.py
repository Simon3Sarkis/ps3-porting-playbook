"""Does look_private.py notice what it is there for?   python launcher/tests/private_test.py OUT      Planted, one at a time, into a small made-up release: a made-up person, their mail, a folder of theirs, in every kind of file. And nothing is said where nothing is."""
import shutil, subprocess, sys, zlib
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'packaging')); import look_private as look
from PIL import Image, ImageDraw, ImageFont, PngImagePlugin
EDGE = next(p for p in (Path(r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'), Path(r'C:\Program Files\Microsoft\Edge\Application\msedge.exe')) if p.exists()); O = Path(sys.argv[1]).resolve(); shutil.rmtree(O, ignore_errors=True); O.mkdir(parents=True); WHO, PC = {'Zebulon', 'ZEBS-TOWER'}, [r'Q:\Zeb Work\port']; bad = 0
def pdf(p, body, **says):
    h = O / 'page.html'; h.write_text(f'<meta charset="utf8"><title>Guide</title><body style="font:20px Segoe UI">{body}', 'utf8'); subprocess.run([str(EDGE), '--headless=new', '--disable-gpu', '--no-first-run', f'--user-data-dir={O / "edge"}', '--no-pdf-header-footer', f'--print-to-pdf={p}', h.as_uri()], capture_output=True, check=True); b = p.read_bytes()
    for k, v in says.items(): b = b.replace(b'/Producer', f'/{k} ({v})\n/Producer'.encode(), 1)
    p.write_bytes(b)
def png(p, words='', **says):
    i = Image.new('RGB', (900, 120), 'white'); ImageDraw.Draw(i).text((20, 30), words or 'Settings', 'black', ImageFont.truetype('segoeui.ttf', 40)); m = PngImagePlugin.PngInfo(); [m.add_text(k, v) for k, v in says.items()]; i.save(p, pnginfo=m if says else None)
def clean(d): (d / 'bin/tools/python/Lib').mkdir(parents=True); (d / 'README.txt').write_text('Put it into C:\\Games\\Twisted Metal. Simply start.\n'); (d / 'Game.exe').write_bytes(b'MZ' + bytes(50) + b'a program@\0' + bytes(range(256))); (d / 'bin/tools/python/Lib/x.py').write_text('# by Zebulon Smith, zeb@example.org\n'); pdf(d / 'Guide.pdf', '<h1>Install</h1>Put it into C:\\Games\\Twisted Metal and start.'); png(d / 'menu.png')
CASES = {'nothing': None, 'the name in the README': lambda d: (d / 'README.txt').write_text('made by zebulon'), 'a mail address in a text': lambda d: (d / 'README.txt').write_text('ask somebody@example.org'), 'a folder of the PC in the program': lambda d: (d / 'Game.exe').write_bytes(b'MZ' + PC[0].encode('utf-16-le')), 'the PC in the program, wide letters': lambda d: (d / 'Game.exe').write_bytes(b'MZx' + 'on ZEBS-TOWER now'.encode('utf-16-le')),
    'a folder of the PC in other people\'s files': lambda d: (d / 'bin/tools/python/Lib/x.pyc').write_bytes(b'q:/zeb work/port/x.py'), 'the name in the name of a file': lambda d: (d / 'Zebulon.txt').write_text('x'), 'the name in the text of the guide': lambda d: pdf(d / 'Guide.pdf', 'Hello from Zebulon'), 'a folder in the text of the guide': lambda d: pdf(d / 'Guide.pdf', 'Look into D:\\My things\\mine'), 'an author in the properties of the guide': lambda d: pdf(d / 'Guide.pdf', 'Install', Author='somebody'),
    'the name in a picture': lambda d: png(d / 'menu.png', 'C:\\Users\\Zebulon\\Games'), 'the name in a picture inside the guide': lambda d: (png(O / 'in.png', 'Welcome Zebulon'), pdf(d / 'Guide.pdf', f'Install<br><img src="{(O / "in.png").as_uri()}">')), 'who made a picture': lambda d: png(d / 'menu.png', Artist='x')}
for what, plant in CASES.items():
    d = O / 'release'; shutil.rmtree(d, ignore_errors=True); clean(d); plant and plant(d); found, files, pictures = look.look([d], PC, person=WHO); ok = bool(found) == bool(plant) and files >= 5 and pictures >= 2; bad += not ok; print('right:' if ok else 'WRONG:', what, found[:3])
print(f'{len(CASES)} cases, {bad} wrong'); sys.exit(bool(bad))

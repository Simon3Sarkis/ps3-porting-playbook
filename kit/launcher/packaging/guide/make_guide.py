"""The guide as PDF:  python make_guide.py GAME_FOLDER [LANGUAGE ...] [--draft]
GAME_FOLDER (twisted_metal/) holds everything that belongs to one game: en.py with the pages, LANGUAGE.py with their translation, pictures/ (pictures/LANGUAGE/ first) and icon.png. This script and guide.css belong to none: the next game brings its own folder.
Out comes GAME_FOLDER/out/"NAME - Guide.pdf" (other languages: "NAME - Guide (French).pdf") and out/pages_LANGUAGE/page_01.png ..., to be looked at by a person. Made with the Edge that every Windows has, without a window,
with a profile of its own that is thrown away. The PDF says nothing about who made it, when or where. A picture that is missing stops it (--draft: an empty frame with its name).
What a page can be (PAGES in en.py, a list of dicts):
  title, step (a number or ''), lead (one or two sentences), picture (a file in pictures/) or sketch (HTML that is drawn as a clear sketch), wide=True (the picture over the whole width, the texts below it),
  tags [(y, text, class)]: a word at the right edge of the picture, y in percent; class may (grey) or ''
  marks [(x, y, text)]: numbered circles on the picture, x and y in percent of it, and the same numbers beside their texts; in a sketch also @1 in its text and None, None here; points [text]: texts without a number; note, warn: a box; table [(left, right)]; html: anything else; {pic:NAME.png} in it is a picture, {icon} the icon, {version} what launcher/src/version.inc says
In texts: **bold**, `file name`, [[BUTTON]]"""
import html, re, runpy, shutil, subprocess, sys, tempfile, time
from pathlib import Path
from PIL import Image
HERE = Path(__file__).resolve().parent; EDGES = [Path(r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'), Path(r'C:\Program Files\Microsoft\Edge\Application\msedge.exe')]
def rich(s): s = html.escape(s, quote=False); s = re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', s); s = re.sub(r'`(.+?)`', r'<code>\1</code>', s); return re.sub(r'\[\[(.+?)\]\]', r'<span class="key">\1</span>', s)
LANG = ['en']
def picture(G, name, marks, draft, tags=()):
    f = G / 'pictures' / LANG[0] / name; f = f if f.exists() else G / 'pictures' / name; dots = ''.join(f'<i class="mark" style="left:{x}%;top:{y}%">{n}</i>' for n, (x, y, _) in enumerate(marks, 1) if x is not None) + ''.join(f'<span class="on {c}" style="top:{y}%">{html.escape(t)}</span>' for y, t, c in tags)
    if not f.exists():
        if not draft: sys.exit(f'missing: {f}')
        return f'<div class="shot none">{html.escape(name)} is not there yet{dots}</div>'
    kind = 'game' if name.startswith('game_') else 'plain' if name.startswith('folder_') else 'window'; return f'<div class="shot {kind}"><img src="{f.as_uri()}">{dots}</div>'
def page(G, p, words, n, many, draft):
    marks = p.get('marks', []); o = [f'<section class="{"wide" if p.get("wide") else "side"} {p.get("kind", "")}"><header><img src="{(G / "icon.png").as_uri()}"><span>{html.escape(words["NAME"])}</span><span class="where">{html.escape(words["HEAD"])}</span></header>']
    o.append('<h1>' + (f'<em>{p["step"]}</em>' if p.get('step') else '') + rich(p['title']) + '</h1>'); o.append(f'<p class="lead">{rich(p["lead"])}</p>' if p.get('lead') else '')
    pic = picture(G, p['picture'], marks, draft, p.get('tags', ())) if p.get('picture') else f'<div class="shot sketch"><div class="said">{html.escape(words["SKETCH"])}</div>{re.sub(r'@(\d)', lambda m: '<i class="mark in">' + m[1] + '</i>', p["sketch"])}{"".join(f"<i class=mark style=left:{x}%;top:{y}%>{k}</i>" for k, (x, y, _) in enumerate(marks, 1) if x is not None)}</div>' if p.get('sketch') else ''
    boxes = ''.join(f'<div class="box {k}">{rich(p[k])}</div>' for k in ('note', 'warn') if p.get(k))
    text = ('<ol>' + ''.join(f'<li><i class="mark">{k}</i><div>{rich(t)}</div></li>' for k, (_, _, t) in enumerate(marks, 1)) + '</ol>' if marks else '') + ''.join(f'<p>{rich(t)}</p>' for t in p.get('points', [])) + ('' if p.get('table') else boxes)
    o.append(f'<div class="both"><div class="pic" style="{p.get("size", "")}">{pic}</div><div class="text">{text}</div></div>' if pic else f'<div class="text">{text}</div>' if text else '')
    if p.get('table'): o.append('<table>' + ''.join(f'<tr><td>{rich(a)}</td><td>{rich(b)}</td></tr>' for a, b in p['table']) + '</table>' + boxes)
    o.append(p.get('html', '')); o.append(f'<footer>{n} / {many}</footer></section>'); return ''.join(o)
def clean(b):                                                         # nobody's name, no program, no date. The same length, so that the PDF's own list of places stays right
    for k in (b'CreationDate', b'ModDate'): b = re.sub(rb"(/" + k + rb"\s*\(D:)([^)]*)(\))", lambda m: m[1] + b"20000101000000+00'00'"[:len(m[2])].ljust(len(m[2]), b"0") + m[3], b)
    for k in (b'Creator', b'Producer', b'Author'): b = re.sub(rb'(?s)(/' + k + rb'\s*\()((?:\\.|[^\\)])*)(\))', lambda m: m[1] + b' ' * len(m[2]) + m[3], b)
    return b
# Another language: LANGUAGE.py has TEXTS = {English: translated}, for every piece of text in en.py (HTML is taken apart at its tags), and NAME, LANGUAGE, TITLE, HEAD, SKETCH, MENU (the words of the game's menu that stand in texts as {menu:name}). A piece that is missing stops it, so that no English is left by accident
def in_language(w, own):
    T, lost = own['TEXTS'], []
    def one(s):
        k = s.strip()
        if k == 'may' or re.fullmatch(r'\{[\w:.]+\}', k): return s
        if not k or not re.search(r'[A-Za-z]{2}', re.sub(r'&\w+;', '', k)): return s
        if k not in T: lost.append(k); return s
        T[k] = re.sub(r' (?=[:;?!»])|(?<=«) ', '\u00a0', T[k])      # French: no line may begin with one of these
        return s.replace(k, T[k]) if T[k][0] not in ',.' else s.replace(k, T[k]).lstrip()
    def all_(x):
        if isinstance(x, str): return ''.join(p if p.startswith('<') else one(p) for p in re.split(r'(<[^>]+>)', x)) if re.search(r'<\w', x) else one(x)
        if isinstance(x, tuple): return tuple(all_(v) for v in x)
        if isinstance(x, list): return [all_(v) for v in x]
        return x
    P = [{k: all_(v) if k in ('title', 'lead', 'marks', 'points', 'note', 'warn', 'table', 'html', 'sketch', 'tags') else v for k, v in p.items()} for p in w['PAGES']]; cover = all_(w['COVER'])
    if lost: sys.exit(f'{len(lost)} texts are not translated:\n' + '\n'.join(repr(x) for x in dict.fromkeys(lost)))
    return {**w, **{k: v for k, v in own.items() if k in ('NAME', 'LANGUAGE', 'TITLE', 'HEAD', 'SKETCH', 'MENU')}, 'PAGES': P, 'COVER': cover}
def lighter(body, t):                                                  # photographs and pictures of games as JPEG: a guide of 25 pages has 5 MB then and not 25. Folders and small pictures stay as they are
    from urllib.parse import unquote, urlparse; from urllib.request import url2pathname
    for u in set(re.findall(r'src="(file:[^"]+\.png)"', body)):
        p = Path(url2pathname(urlparse(u).path))
        if p.stat().st_size > 250000 and (i := Image.open(p)).mode == 'RGB':
            lit = f'<div class="shot game"><img src="{u}' in body and '_main' not in p.name      # guide.css makes these brighter; a filter in the page would have Edge store them without loss again, so it is done here with the same numbers
            if lit: i = i.point([min(255, max(0, round((min(255, v * 1.45) - 127.5) * 1.03 + 127.5))) for v in range(256)] * 3)
            i.save(q := t / (p.stem + ('_lit' if lit else '') + '.jpg'), quality=90, subsampling=0); body = body.replace(u, q.as_uri())
    return body
def version_of(G):                                                     # of the port: from its game.txt, which lies above GAME_FOLDER; else what launcher/src/version.inc says
    for d in G.parents:
        if (d / 'game.txt').exists() and (m := re.search(r'(?m)^version\s*=\s*([^\s;]+)', (d / 'game.txt').read_text('utf8'))): return m[1]
    f = HERE.parents[1] / 'src/version.inc'; return f.read_text().strip().strip('"') if f.exists() else ''
def make(G, language, draft=False):
    version = version_of(G); LANG[0] = language; w = runpy.run_path(str(G / 'en.py')); w = w if language == 'en' else in_language(w, runpy.run_path(str(G / f'{language}.py'))); P = w['PAGES']; out = G / 'out'; out.mkdir(exist_ok=True); edge = next((e for e in EDGES if e.exists()), None) or sys.exit('there is no Edge on this PC')
    body = w['COVER'] + ''.join(page(G, p, w, n, len(P) + 1, draft) for n, p in enumerate(P, 2)); body = body.replace('{version}', version).replace('{said}', html.escape(w['SKETCH']))
    for k, v in w.get('MENU', {}).items(): body = body.replace('{menu:' + k + '}', html.escape(v))      # words that stand in the game's menu, in one place
    if m := re.search(r'\{menu:\w+\}', body): sys.exit(f'{m[0]}: MENU has no such word')
    body = re.sub(r'\{pic:([\w.]+)\}', lambda m: picture(G, m[1], [], draft), body).replace('{icon}', (G / 'icon.png').as_uri())
    name = f'{w["NAME"]} - Guide' + (f' ({w["LANGUAGE"]})' if language != 'en' else ''); pdf = out / f'{name}.pdf'
    # a page that is too full is cut at its end without a word (27 December, the last page of 1.0.3): the browser itself says which pages' texts reach their footer
    look = """<script>document.documentElement.dataset.full=[...document.querySelectorAll('section')].map((s,i)=>{const f=s.querySelector('footer');if(!f)return 0;const e=f.getBoundingClientRect().top;return [...s.querySelectorAll('h1,p,li,tr,.box,.shot')].some(x=>x.getBoundingClientRect().bottom>e+1)?i+1:0}).filter(Boolean).join(' ')||'none'</script>"""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        body = lighter(body, Path(t)); h = Path(t) / 'guide.html'; h.write_text(f'<!doctype html><html lang="{language}"><meta charset="utf-8"><title>{html.escape(w["TITLE"])}</title><style>{(HERE / "guide.css").read_text("utf8")}{w.get("CSS", "")}</style><body>{body}{look}</body></html>', 'utf8'); new = Path(t) / 'guide.pdf'
        r = subprocess.run([str(edge), '--headless=new', '--disable-gpu', '--no-first-run', '--disable-extensions', '--disable-background-networking', f'--user-data-dir={Path(t) / "edge"}', '--no-pdf-header-footer', f'--print-to-pdf={new}', h.as_uri()], capture_output=True, timeout=180)
        d = subprocess.run([str(edge), '--headless=new', '--disable-gpu', '--no-first-run', '--disable-extensions', '--disable-background-networking', '--window-size=1000,1400', f'--user-data-dir={Path(t) / "edge2"}', '--dump-dom', h.as_uri()], capture_output=True, timeout=180).stdout.decode('utf8', 'replace'); m = re.search(r'data-full="([^"]*)"', d); full = m[1] if m else 'nothing was measured'
        if not new.exists(): sys.exit('Edge made no PDF: ' + r.stderr.decode('utf8', 'replace')[-500:])
        pdf.write_bytes(clean(new.read_bytes())); time.sleep(.5)
    pages = out / f'pages_{language}'; shutil.rmtree(pages, ignore_errors=True); r = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', str(HERE / 'windows_pdf.ps1'), '-Pdf', str(pdf), '-Out', str(pages), '-Width', '1240'], capture_output=True, text=True)
    got = len(list(pages.glob('*.png'))); print(f'{pdf.name}: {pdf.stat().st_size / 1e6:.1f} MB, {got} pages'); 
    if full != 'none': sys.exit(f'too full, their texts reach the footer: pages {full}')
    if got != len(P) + 1: sys.exit(f'{len(P) + 1} pages were written and {got} came out: a page is too full. Look at {pages}')
if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--draft']
    if not a: sys.exit(__doc__)
    G = Path(a[0]).resolve(); [make(G, l, '--draft' in sys.argv) for l in a[1:] or ['en']]

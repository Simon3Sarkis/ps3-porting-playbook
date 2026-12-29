"""picker_test.py     the desktop's own window for files: a made-up portal on a session bus of our own (dbus-daemon and python3-gi are needed), made-up kdialog and zenity. No window opens"""
import json, os, shutil, subprocess, sys, tempfile, time
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path[:0] = [str(H.parent / 'engine')]; n = bad = 0; R = Path(tempfile.mkdtemp(prefix='picker '))
PORTAL = r'''
import json, sys; from gi.repository import Gio, GLib
answer = json.loads(open(sys.argv[1]).read) if 0 else None; loop = GLib.MainLoop()
X = Gio.DBusNodeInfo.new_for_xml('<node><interface name="org.freedesktop.portal.FileChooser"><method name="OpenFile"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="a{sv}" direction="in"/><arg type="o" direction="out"/></method></interface></node>')
def call(c, who, path, face, member, args, inv):
    parent, title, o = args.unpack(); how = json.load(open(sys.argv[1])); json.dump(dict(title=title, options={k: v if not isinstance(v, (list, tuple)) else str(v) for k, v in o.items()}), open(sys.argv[2], 'w'))
    if how.get('refuse'): inv.return_dbus_error('org.freedesktop.DBus.Error.UnknownMethod', 'no'); return
    p = '/org/freedesktop/portal/desktop/request/' + (who[1:].replace('.', '_') + '/' + o['handle_token'] if not how.get('old') else 'old/1'); inv.return_value(GLib.Variant('(o)', (p,)))
    d = {'uris': GLib.Variant('as', how['uris']), 'choices': GLib.Variant('a(ss)', [('a', 'b')]), 'writable': GLib.Variant('b', True), 'current_filter': GLib.Variant('(sa(us))', ('x', [(0, '*.x')]))} if 'uris' in how else {}
    GLib.timeout_add(150, lambda: c.emit_signal(who, p, 'org.freedesktop.portal.Request', 'Response', GLib.Variant('(ua{sv})', (how.get('code', 0), d))) and False)
c = Gio.bus_get_sync(Gio.BusType.SESSION); c.register_object('/org/freedesktop/portal/desktop', X.interfaces[0], call, None, None); Gio.bus_own_name_on_connection(c, 'org.freedesktop.portal.Desktop', 0, lambda *a: print('ready', flush=True), None); loop.run()
'''
def ok(what, x, more=''):
    global n, bad
    n += 1
    if not x: bad += 1; print('WRONG', what, more)
bus = subprocess.Popen(['dbus-daemon', '--session', '--print-address', '--nofork'], stdout=subprocess.PIPE, text=True); address = bus.stdout.readline().strip(); os.environ.update(DBUS_SESSION_BUS_ADDRESS=address, DISPLAY=':77', HOME=str(R)); [os.environ.pop(k, 0) for k in ('GAMESCOPE_WAYLAND_DISPLAY', 'SteamGamepadUI')]; os.environ['XDG_CURRENT_DESKTOP'] = 'KDE'
(R / 'portal.py').write_text(PORTAL.replace("answer = json.loads(open(sys.argv[1]).read) if 0 else None; ", '')); ask, got = R / 'answer.json', R / 'asked.json'; ask.write_text('{}'); P = subprocess.Popen([sys.executable, str(R / 'portal.py'), str(ask), str(got)], stdout=subprocess.PIPE, text=True); P.stdout.readline(); sys.dont_write_bytecode = True
import picker
def program(name, text): p = R / 'bin' / name; p.parent.mkdir(exist_ok=True); p.write_text('#!/bin/bash\nprintf "%s\\n" "$@" > "$HOME/args"\n' + text); p.chmod(0o755)
def choose(answer, *a, **k): ask.write_text(json.dumps(answer)); return picker.choose(*a, **k)
try:
    ok('a window is possible', picker.there()); d = R / 'my files ü'; d.mkdir(); f = d / 'Game #1 100%.iso'; f.write_text('x'); uri = f.as_uri()
    ok('a file', choose(dict(uris=[uri]), 'Choose “it”', False, d, '*.iso') == f); o = json.loads(got.read_text()); ok('what the portal was asked', o['title'] == 'Choose “it”' and 'directory' not in o['options'] and 'my files' in bytes(eval(o['options']['current_folder'])).decode() and "('*.iso', [(0, '*.[iI][sS][oO]')])" in o['options']['filters'], o)
    ok('a folder', choose(dict(uris=[d.as_uri()]), 'Folder', True, None) == d); o = json.loads(got.read_text()); ok('asked for a folder', o['options'].get('directory') is True and 'filters' not in o['options'], o); ok('an old portal with another handle', choose(dict(uris=[uri], old=1), 'x') == f); ok('closed by the player', choose(dict(code=1), 'x') is None)
    os.environ['PATH'] = f'{R / "bin"}:/usr/bin:/bin'; program('kdialog', f'echo "{f}"'); ok('the portal has no such window: kdialog', choose(dict(refuse=1), 'x', False, d, '*.iso') == f); a = (R / 'args').read_text(); ok('what kdialog was asked', '--getopenfilename' in a and str(d) in a and '*.iso' in a, a); choose(dict(code=2), 'x', True, d); ok('the portal ended some other way: kdialog', '--getexistingdirectory' in (R / 'args').read_text())
    program('kdialog', 'exit 1'); ok('kdialog closed', choose(dict(refuse=1), 'x') is None); (R / 'bin/kdialog').unlink(); program('zenity', f'echo "{d}"'); ok('zenity', choose(dict(refuse=1), 'x', True, d) == d and '--directory' in (R / 'args').read_text()); (R / 'bin/zenity').unlink()
    try: choose(dict(refuse=1), 'x'); ok('nothing there', shutil.which('kdialog') or shutil.which('zenity'))
    except picker.Missing: ok('nothing there: said', True)
    P.kill(); program('kdialog', f'echo "{f}"'); ok('no portal at all', picker.choose('x') == f); os.environ['DBUS_SESSION_BUS_ADDRESS'] = 'unix:path=/nowhere'; ok('no bus', picker.choose('x') == f); os.environ['DBUS_SESSION_BUS_ADDRESS'] = 'nonsense'; ok('nonsense for a bus', picker.choose('x') == f); os.environ['SteamGamepadUI'] = '1'; ok('Gaming Mode: never', not picker.there())
finally: P.kill(); bus.kill(); shutil.rmtree(R, ignore_errors=True)
print(n, 'checked,', bad, 'wrong'); sys.exit(bool(bad))

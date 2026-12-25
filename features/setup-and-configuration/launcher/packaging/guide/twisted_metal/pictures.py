# The pictures of the setup window in the guide, for make_pictures.py. W: the work folder, comes from there
import os, subprocess
import made_up as m
EXE = 'Twisted Metal.exe'
def all_there(d): m.image(d / 'Twisted Metal (USA).iso', films=13); m.packages(d / 'Update'); m.archive7(d / m.RPCS3_7Z); m.system(d / 'PS3UPDAT.PUP')
def missing(d): m.image(d / 'Twisted Metal (USA).iso', films=13)
def encrypted(d): m.image(d / 'Twisted Metal (USA).iso', encrypted=True, films=13); m.archive7(d / m.RPCS3_7Z); m.system(d / 'PS3UPDAT.PUP')
def older():                                                          # an installed 0.2.0, as its shortcut shows it
    at, s = W / 'installed', W / 'shortcuts/Desktop'; (at / 'data/user').mkdir(parents=True, exist_ok=True); s.mkdir(parents=True, exist_ok=True); c = W / 'one/copy'
    if not c.exists(): m.all_folder(c)
    if not (at / EXE).exists(): (at / EXE).write_bytes(b'MZ')
    (at / 'data/user/setup.ini').write_text('[setup]\n' + ''.join(f'{k} = {(c / v).as_posix()}\n' for k, v in dict(disc='Twisted Metal', update='RPCS3/dev_hdd0/game/BCUS98106', decrypt='RPCS3/rpcs3.exe').items()) + 'version = 1.06\ninstalled = 0.2.0\n', 'utf8')
    subprocess.run(['powershell', '-NoProfile', '-Command', f'$s = (New-Object -ComObject WScript.Shell).CreateShortcut("{s / "Twisted Metal.lnk"}"); $s.TargetPath = "{at / EXE}"; $s.Save()'], check=True); return ''
def damaged(home):                                                    # an installation that has lost a file, while the player's own copy is still there
    c = W / 'one/copy'; c.exists() or m.all_folder(c); m.game(home / 'data/game/disc', leave=('PS3_GAME/USRDIR/EBOOT.BIN',)); m.installed(home / 'data/game/update'); u = home / 'data/user'; u.mkdir(parents=True)
    (u / 'setup.ini').write_text('[setup]\ndisc = game/disc\nupdate = game/update\n' + ''.join(f'{k} = {(c / v).as_posix()}\n' for k, v in dict(disc_from='Twisted Metal', update_from='RPCS3/dev_hdd0/game/BCUS98106', decrypt='RPCS3/rpcs3.exe').items()) + 'version = 1.06\ninstalled = 1.0.0\n', 'utf8')
SNAP = 'snap guide; close'
PICTURES = {
    'dialog_repair': dict(exe=EXE, message=True, fill=damaged),
    'setup_all': dict(exe=EXE, fill=all_there, script=SNAP), 'setup_missing': dict(exe=EXE, fill=missing, script=SNAP), 'setup_encrypted': dict(exe=EXE, fill=encrypted, script=SNAP),
    'setup_options': dict(exe=EXE, fill=all_there, script='press options; ' + SNAP), 'setup_update': dict(exe=EXE, fill=lambda d: d.mkdir(parents=True), at=older, shortcuts=W / 'shortcuts', script=SNAP, **{'as': [(W / 'one/copy', 'C:\\Games\\My game')]}),
    'setup_progress': dict(exe=EXE, real=True, script='press install', take='progress', env=dict(TMX_JOBS='4'), line=['--snap-at', '80', '--no-shaders'], at=W / 'installed_real', **{'as': [(W / 'installed_real', 'C:\\Users\\You\\AppData\\Local\\Programs\\Twisted Metal')]}),
}
# Folders as Windows shows them (explorer_pictures.py)
NAME = 'TwistedMetal2012-v1.0.0-Windows-x64'
def zipped(d):                                                        # the download: a real zip file with the names that are in it
    import zipfile; d.mkdir(parents=True); z = zipfile.ZipFile(d / f'{NAME}.zip', 'w'); [z.writestr(f'{NAME}/{n}', b'x') for n in ('bin/VERSION', 'Twisted Metal - Guide.pdf', 'Twisted Metal Configuration.exe', EXE, 'README.txt', 'recomplauncher.json')]; z.writestr(f'{NAME}/bin/tools', os.urandom(1 << 20) * 100); z.close()
def unpacked(d): release = W / 'release'; d.mkdir(parents=True); [__import__('shutil').copy2(p, d) for p in release.iterdir() if p.is_file()]; (d / 'bin').mkdir()
def one_folder(d): m.image(d / 'Twisted Metal (USA).iso', films=13); m.archive7(d / m.RPCS3_7Z); m.system(d / 'PS3UPDAT.PUP'); (d / NAME).mkdir(); m.packages(d / 'Update')
def one_folder_dirs(d): [(d / n).mkdir(parents=True) for n in (NAME, 'RPCS3', 'Twisted Metal')]
SHOWN = W / 'shown3'
FOLDERS = {
    'folder_zip': dict(folder=SHOWN / '1/My game', fill=zipped, size=(1120, 560), more=f'--menu "{NAME}.zip"'), 'folder_extract': dict(folder=SHOWN / '1/My game', fill=zipped, size=(1120, 560), more=f'--do extract "{NAME}.zip" "C:\\Games\\My game\\{NAME}"', only=True),
    'folder_unpacked': dict(folder=SHOWN / f'2/{NAME}', fill=unpacked, size=(900, 440), more='--no-types'), 'folder_all': dict(folder=SHOWN / '3/My game', fill=one_folder, size=(1120, 440)), 'folder_dirs': dict(folder=SHOWN / '4/My game', fill=one_folder_dirs, size=(1000, 340)),
}

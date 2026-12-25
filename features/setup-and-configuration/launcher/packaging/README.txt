Twisted Metal - PC version 1.0.0
================================

The PlayStation 3 game Twisted Metal (2012) as a PC program. It is made on your PC, once, from your own copy of the
game. You need your own copy: no game files are included.

The guide with pictures: "Twisted Metal - Guide.pdf" (French and Spanish: folder bin\guide). The same in short:

1. Put everything into one folder, in any order. Folders inside it are fine.
     Needed     this download, unpacked (right click, Extract All)
     Needed     your copy of the game, the edition for the USA (BCUS98106): a decrypted .iso, or a folder with PS3_GAME
     Needed     RPCS3, as it is downloaded from rpcs3.net (.7z) or as a folder. It decrypts the game on your PC, once.
                This program has no keys
     Needed     the PS3 system software from playstation.com (PS3UPDAT.PUP), if your RPCS3 does not have it yet.
                Tested with 4.93 and 4.92
     Optional   update 1.06: its five packages (.pkg), or installed in RPCS3
2. Start "Twisted Metal.exe". It looks through the folder by itself and shows what it found and what is missing.
   "Get what is missing" downloads RPCS3, the system software and the update from their makers. Only when you press it.
   The game is never downloaded.
3. Press INSTALL. It usually takes 5 to 15 minutes, can be stopped, and goes on from there. Then the game starts.

What your PC needs
- Windows 10 or 11 (64 bit), a processor with AVX2 (Intel from 2013, AMD from 2015), 8 GB of memory, a graphics card
  with Vulkan 1.3.
- 16 GB of free space for an .iso; 2 to 4 GB if your copy is a folder, which is then played from where it is: keep it
  there.

Playing
- Settings: in the game under OPTIONS, PC SETTINGS, also in the pause menu. Or outside the game: start "Twisted Metal
  Configuration" (Start menu, or beside Twisted Metal.exe). Close the game first: while it runs, nothing is saved there.
- No picture, or a wrong one, after a change? Close the game, start Twisted Metal Configuration, RESTORE DEFAULTS, SAVE.
- F2 shows the frame rate, F11 or Alt+Enter changes between whole screen and window. Alt+F4 ends the game.
- Controllers, keyboard and mouse work by themselves; what you used last leads.
- Photo mode: F3 in a match, or the tab in the pause menu. The pictures are in your folder Pictures\Twisted Metal.
- HDR: switch it on in Windows first, then PC SETTINGS, DISPLAY, HDR and HDR CALIBRATION.
- Any button skips a logo, held for one second it skips a film. SKIP INTRO (PC SETTINGS, SYSTEM) starts in the main menu.

Good to know
- A new version: start the new download. It finds the installed one and brings it up to date. Saved games and settings
  stay. Close the game first. The graphics are prepared once then, and after a new graphics driver: about half a minute,
  on small PCs one to two minutes. Esc plays at once, and the rest is made while you play.
- Keep your .iso or your game folder: Repair needs it. Downloads (.7z, PS3UPDAT.PUP, .pkg) may be deleted. Never delete
  an RPCS3 folder that you use: the saved games of all your games are in it.
- The update later: in the game, PC SETTINGS, SYSTEM, GAME VERSION.
- Something is damaged? The game says so and offers Repair.
- The setup again: hold Shift while the game starts.
- To remove it: delete its folder (normally %LOCALAPPDATA%\Programs\Twisted Metal) and the shortcuts. Your saved games
  are in data\user there. There are no registry entries.
- A fault? PC SETTINGS, SYSTEM, SAVE A REPORT writes one file without your name and folders, and sends nothing. Never pass
  on anything from the folder data itself: it contains the game.
- Saved games in RPCS3 are offered at the first start; they are copied.
- This program connects to the internet only when you press a button that says so. It sends nothing about you. If you
  install DLSS, NVIDIA's own software (driver, NVIDIA App) may still bring newer DLSS files by itself: its licence allows
  that, and the game neither asks for it nor can prevent it.

For those who like the command line
- "Twisted Metal.exe" --prepare --folder "D:\Games\Twisted Metal" does all of it without a window. --game, --update,
  --decrypt and --system name single things, --data the place for what is made, --without-update goes on when there is
  none, --download is the button "Get what is missing". --repair looks at all files. A folder with decrypted files
  (EBOOT.elf, libsre.prx, libspurs_jq.prx, tmxconfig.sdat.unedat) can take the place of RPCS3.
- With an empty file portable.txt beside the program it installs right where it is.
- With RecompLauncher (recomplauncher.com): it reads recomplauncher.json and asks for the game, the update (it may be left
  out) and RPCS3. The game then opens no windows but its own, makes no shortcuts, and everything it writes is in the
  folder recompdata. To add the update or to repair the game: Set Up Again on the game's page.

Licences: bin\licenses\READ-ME-FIRST.txt. This is a fan project. It has nothing to do with Sony and is not approved by
it. "Twisted Metal" and "PlayStation" are trademarks of Sony Interactive Entertainment.

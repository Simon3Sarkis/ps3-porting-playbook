# Builds the release folder and zip of a PC port: dist\NAME-<version>-windows-x64[.zip]. Names and lists come from game.txt
# Usage, in the folder of the game: & ..\kit\tools\make_release.ps1 [-Version 0.1.0] [-NoZip] [-Out FOLDER] [-Built FOLDER] [-LLVM FOLDER] [-Python FOLDER] [-OwnerTest]
#
# A release never contains anything of the game or anything made from it: no game files, no decrypted files, no translated code (generated\), no compiled translated code
# (tmx_code.dll) and no shaders. Instead it holds what makes all that on the player's PC: the translators, the headers, a compiler (LLVM) and Python, both free to pass on.
# The check at the end (launcher\packaging\check_release.py) stops the release if anything of the game or a folder of this PC slipped in, or if a tool misses something.
#
# Before: python ..\kit\launcher\build.py program config [--input-layer]   (build\release: PROGRAM.exe without game code, Configuration.exe, and bin with what they load)
# After:  python ..\kit\launcher\tests\release_proof.py                                  (the whole setup and a match, with nothing but what is in the folder)
param(
  [string]$Version = '',                                             # default: what game.txt says
  [string]$Project = (Get-Location).Path,                            # the folder of the game: src, launcher, lists, build
  [string]$Out = '',
  [string]$Built = '',                                               # what launcher\build.py made; default: build\release
  [string]$LauncherSource = '', [string]$RuntimeSource = '', [string]$Tools = '',      # default: launcher, runtime and tools of the kit
  [string]$LLVM = '',                                                # LLVM's own release for Windows; default: what where.py says
  [string]$Python = (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312'),
  [switch]$NoZip,
  [switch]$Trial,                                                      # only for our own tests, never handed to anybody: the list of the player standard is not asked for
  [switch]$OwnerTest                                                  # not for the public: NVIDIA's library may be linked into the program, and the guide may still be missing (both are said)
)
$ErrorActionPreference = 'Stop'
if (-not $Built) { $Built = Join-Path $Project 'build\release' }
$Kit = Split-Path $PSScriptRoot -Parent
if (-not $LLVM) { $LLVM = & (Join-Path $Python 'python.exe') -B (Join-Path $PSScriptRoot 'where.py') llvm-release }
if (-not $LauncherSource) { $LauncherSource = Join-Path $Kit 'launcher' }
if (-not $RuntimeSource) { $RuntimeSource = Join-Path $Kit 'runtime' }
if (-not $Tools) { $Tools = Join-Path $Kit 'tools' }
# What game.txt says. A mistake in it ends this here, with its line
$say = Join-Path $Tools 'game_file.py'; $Made = Join-Path $Project 'build\made'; $env:PORT_GAME = $Project
function Get-Value([string]$what) { $v = & (Join-Path $Python 'python.exe') -B $say value $what; if ($LASTEXITCODE) { throw "game.txt: $what" }; $v }
& (Join-Path $Python 'python.exe') -B $say made; if ($LASTEXITCODE) { throw 'game.txt is not right' }
$Name_ = Get-Value 'game.program'; $Short = Get-Value 'game.short_name'; if (-not $Version) { $Version = Get-Value 'game.version' }
$Program = Join-Path $Built "$Name_.exe"; $Include = Join-Path $RuntimeSource 'include'
$name = "$Short-$($Version -replace ' ', '-')-windows-x64"
# Rule 6.7: no version without its list. STANDARD.txt lies beside the game's folder. A line without a word, a proof without its test, a fault of another game that nobody looked for: it stops here
if ($Trial) { Write-Host 'TRIAL: the player standard was not asked. This package is not for anybody else' } else {
  $list = @($Project, (Split-Path $Project -Parent)) | Where-Object { Test-Path -LiteralPath (Join-Path $_ 'STANDARD.txt') } | Select-Object -First 1
  if (-not $list) { throw 'STANDARD.txt is missing: python kit\tools\standard.py new GAME_FOLDER' }
  & (Join-Path $Python 'python.exe') -B (Join-Path $PSScriptRoot 'standard.py') handover $list; if ($LASTEXITCODE) { throw 'standard.py handover: this version may not be handed over yet (see above). For our own tests: -Trial' }
}
if (-not $Out) { $Out = Join-Path $Project "dist\$name" }
if (Test-Path -LiteralPath $Out) { throw "$Out is there already. Remove it first (this script deletes nothing)." }
function Add-Folder([string]$path) { New-Item -ItemType Directory -Force $path | Out-Null; $path }
function Copy-One([string]$from, [string]$to) { if (-not (Test-Path -LiteralPath $from)) { throw "missing: $from" }; Add-Folder (Split-Path $to -Parent) | Out-Null; Copy-Item -LiteralPath $from -Destination $to }
Add-Folder $Out | Out-Null

# One program: setup and game. Everything that is not for the player's eyes lies in subfolders; what is made on the player's PC goes into data\
Copy-One $Program (Join-Path $Out "$Name_.exe")
Copy-One (Join-Path $Built 'Configuration.exe') (Join-Path $Out "$Name_ Configuration.exe")      # the settings outside the game
Copy-One (Join-Path $Built 'bin\libshaderc_shared.dll') (Join-Path $Out 'bin\libshaderc_shared.dll')
Copy-One (Join-Path $LauncherSource 'third_party\sdl3\gamecontrollerdb.txt') (Join-Path $Out 'bin\gamecontrollerdb.txt')      # controllers SDL does not know by itself
# A program that is older than its sources is not what anybody wants to give away
$from = "$LauncherSource\src", "$LauncherSource\shared", "$LauncherSource\packaging\LICENCES.txt", "$RuntimeSource\src", $Include, "$LauncherSource\overlay", "$LauncherSource\code\parts.h", "$LauncherSource\code\parts_all.h", "$LauncherSource\code\parts.cpp", "$Project\game.txt", "$Project\src", "$Project\launcher"
foreach ($f in Get-Value 'named') { if (-not (Test-Path -LiteralPath (Join-Path $Project $f))) { throw "game.txt names $f, but it is not there" }; $from += Join-Path $Project $f }      # its lists: part of the program (pipelines, native loops, what the log says of them)
# Get-ChildItem -Recurse on a single file looks for its name in the whole folder around it (also in what tests left in build\), so a file is taken as it is and only a folder is searched
$newest = $from | ForEach-Object { $i = Get-Item -LiteralPath $_ -ErrorAction Stop; if ($i.PSIsContainer) { Get-ChildItem -LiteralPath $_ -Recurse -File } else { $i } } | Where-Object Extension -in '.cpp', '.h', '.inc', '.txt', '.json' | Sort-Object LastWriteTime | Select-Object -Last 1
if ($newest.LastWriteTime -gt (Get-Item -LiteralPath $Program).LastWriteTime) { throw "$Program is older than $($newest.FullName): run launcher\build.py again" }
$ppu = Join-Path $Built 'ppu.exe'; $newest = Get-ChildItem (Join-Path $Tools 'ppu') -Recurse -File | Where-Object Extension -in '.cpp', '.h' | Sort-Object LastWriteTime | Select-Object -Last 1
if (-not (Test-Path -LiteralPath $ppu) -or $newest.LastWriteTime -gt (Get-Item -LiteralPath $ppu).LastWriteTime) { throw "$ppu is missing or older than $($newest.FullName): run launcher\build.py program again" }
$pack = Join-Path $LauncherSource 'packaging'
# The manifest of RecompLauncher is made from the table of options of this very program, so that RecompLauncher shows the same as the game
$options = Join-Path ([IO.Path]::GetTempPath()) "tmx_options_$PID.json"
$run = Start-Process -FilePath $Program -ArgumentList '--list-options', "`"$options`"" -Wait -PassThru
if ($run.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $options)) { throw 'the program did not list its options' }
& (Join-Path $Python 'python.exe') -B (Join-Path $pack 'make_manifest.py') $options (Join-Path $Out 'recomplauncher.json'); if ($LASTEXITCODE) { throw 'make_manifest.py failed' }
Remove-Item -LiteralPath $options
$own = Join-Path $Project 'launcher\packaging'                       # the game's own texts
Copy-One (Join-Path $own 'README.txt') (Join-Path $Out 'README.txt')
# The guide with pictures (player standard, section 2): looked at by a person
$guide = Join-Path $own "$Name_ - Guide.pdf"
if (Test-Path -LiteralPath $guide) { Copy-One $guide (Join-Path $Out "$Name_ - Guide.pdf") } elseif ($OwnerTest) { Write-Host "NOTE: no guide yet ($guide)" } else { throw "missing: $guide" }
Set-Content -Path (Join-Path $Out 'bin\VERSION') -Value $Version -NoNewline

# The translators, and what the translated code is compiled with
$t = Join-Path $Out 'bin\tools'
Copy-One $ppu (Join-Path $t 'ppu\ppu.exe')
foreach ($f in 'ppu\link_prx.py', 'scan\prx.py', 'scan\spu_library.py', 'scan\spu_programs.py', 'scan\spu_files.py') { Copy-One (Join-Path $Tools $f) (Join-Path $t $f) }
# What the game adds to the translators
foreach ($f in Get-Value 'lists') { Copy-One (Join-Path $Project $f) (Join-Path $t "game\$(Split-Path $f -Leaf)") }
# The translator of the SPU programs: all its scripts and tables, so that a new one cannot be forgotten. Left out: what only counts and measures for us
Get-ChildItem (Join-Path $Tools 'spu') -File | Where-Object { $_.Extension -in '.py', '.json' -and $_.Name -notin 'census.py', 'sizes.py' } | ForEach-Object { Copy-One $_.FullName (Join-Path $t "spu\$($_.Name)") }
Add-Folder (Join-Path $t 'code\include') | Out-Null
Copy-Item -Recurse (Join-Path $Include '*') (Join-Path $t 'code\include')
foreach ($f in 'parts.h', 'parts_all.h', 'module.cpp') { Copy-One (Join-Path $LauncherSource "code\$f") (Join-Path $t "code\split\$f") }
foreach ($f in 'parts.inc', 'spu_natives.inc', 'prepare.txt') { Copy-One (Join-Path $Made $f) (Join-Path $t "code\split\$f") }      # which parts there are, and the recipe for them
if (Test-Path (Join-Path $Made 'prepare_extra.txt')) { Copy-One (Join-Path $Made 'prepare_extra.txt') (Join-Path $t 'code\split\prepare_extra.txt') }      # the same with what the player may bring besides (game.txt: [extra])
Copy-Item -Recurse (Join-Path $LauncherSource 'code\include') (Join-Path $t 'code\split\include')
# Only when the runtime has the step: a runtime without it would start the game instead
$inside = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($Program)); $knows = $inside.Contains('TMX_SHADER_PROGRESS') -and $inside.Contains('TMX_BUILD_SHADERS')
if ($knows) { Copy-One (Join-Path $pack 'shaders.txt') (Join-Path $t 'shaders.txt') } else { Write-Host 'NOTE: this runtime cannot make shaders ahead (runtime\src\prepare.cpp is missing): the setup leaves the step out and the game makes them while it is played' }

# The compiler: LLVM's own Windows release, only what is needed (Apache 2.0 with LLVM exceptions)
Copy-One (Join-Path $LLVM 'bin\clang-cl.exe') (Join-Path $t 'llvm\bin\clang-cl.exe')
Copy-One (Join-Path $LLVM 'bin\lld-link.exe') (Join-Path $t 'llvm\bin\lld-link.exe')
$clang = Get-ChildItem (Join-Path $LLVM 'lib\clang') -Directory | Select-Object -First 1
if ($clang.Name -ne '20') { throw "LLVM 20 expected, found $($clang.Name): change the folder in launcher\code\prepare.txt too" }
$h = Add-Folder (Join-Path $t 'llvm\lib\clang\20\include')
# all headers that lie directly there; the subfolders are for other languages and graphics cards
Get-ChildItem (Join-Path $clang.FullName 'include') -File | Copy-Item -Destination $h

# Python: the program and its whole library but for tests, windows, databases, other people's packages and what fetches things from the internet (PSF licence). A list of single modules
# was too short as soon as a script wanted one more, or when one of them wanted another
$py = Add-Folder (Join-Path $t 'python')
foreach ($f in 'python.exe', 'python312.dll', 'vcruntime140.dll', 'vcruntime140_1.dll', 'LICENSE.txt') { Copy-One (Join-Path $Python $f) (Join-Path $py $f) }
Set-Content -Path (Join-Path $py 'python312._pth') -Value "Lib`r`nDLLs`r`n." -Encoding ascii
$leave = 'test', 'idlelib', 'tkinter', 'turtledemo', 'lib2to3', 'ensurepip', 'venv', 'pydoc_data', 'site-packages', 'msilib', 'sqlite3', 'curses', 'dbm', 'distutils', 'wsgiref', 'xmlrpc', '__pycache__'
$from = Join-Path $Python 'Lib'
Get-ChildItem $from -Recurse -File -Filter *.py | Where-Object { $x = $_.FullName.Substring($from.Length + 1).Split('\'); $x[0] -notin $leave -and '__pycache__' -notin $x } | ForEach-Object { Copy-One $_.FullName (Join-Path $py ('Lib\' + $_.FullName.Substring($from.Length + 1))) }
foreach ($n in '_multiprocessing.pyd', '_socket.pyd', 'select.pyd', '_queue.pyd', '_decimal.pyd', '_overlapped.pyd', '_asyncio.pyd', '_bz2.pyd', '_lzma.pyd', '_ctypes.pyd', 'libffi-8.dll', '_uuid.pyd', '_wmi.pyd', 'unicodedata.pyd') { Copy-One (Join-Path $Python "DLLs\$n") (Join-Path $py "DLLs\$n") }

# Licences
$lic = Add-Folder (Join-Path $Out 'bin\licenses')
$mine = Join-Path $own 'LICENCES.txt'; if (-not (Test-Path -LiteralPath $mine)) { $mine = Join-Path $pack 'LICENCES.txt' }
Copy-One $mine (Join-Path $lic 'READ-ME-FIRST.txt')
Copy-Item (Join-Path $pack 'licenses\*') $lic
Copy-One (Join-Path $LauncherSource 'shared\LICENSE') (Join-Path $lic 'rexglue-sdk.txt')
Copy-One (Join-Path $LauncherSource 'third_party\imgui\LICENSE.txt') (Join-Path $lic 'imgui.txt')
Copy-One (Join-Path $LauncherSource 'fonts\Anton-OFL.txt') (Join-Path $lic 'Anton-font-OFL-1.1.txt')      # the text of the OFL is Inter's too
$title = Join-Path $Project 'launcher\look\title_licence.txt'; if (Test-Path -LiteralPath $title) { Copy-One $title (Join-Path $lic 'title-font.txt') }
Copy-One (Join-Path $Python 'LICENSE.txt') (Join-Path $lic 'Python.txt')

# Everything there, nothing of the game, nothing about this PC: looked at with the packed Python
& (Join-Path $py 'python.exe') -I -B -X utf8 (Join-Path $pack 'check_release.py') $Out $(if (-not $OwnerTest) { '--public' }) $Project (Split-Path $LauncherSource -Parent) $Built $env:USERPROFILE $env:TEMP
if ($LASTEXITCODE) { throw "the release is not right (see above): $Out" }
# No name of a person, of a PC or of a folder here, in no text, picture or property of a file
& (Join-Path $Python 'python.exe') -B -X utf8 (Join-Path $pack 'look_private.py') $Out --also $Project
if ($LASTEXITCODE) { throw "something in the release tells who made it (see above): $Out" }
# The half that every player's PC makes, with stand-ins for the translated code: it is built with what lies in the release, and its first call is made
& (Join-Path $Python 'python.exe') -B -X utf8 (Join-Path $LauncherSource 'tests\module_test.py') $Out
if ($LASTEXITCODE) { throw "the game would not start from this release (see above): $Out" }

$bytes = (Get-ChildItem $Out -Recurse -File | Measure-Object Length -Sum).Sum
"release folder: $Out ({0:N0} MB, {1} files)" -f ($bytes / 1MB), (Get-ChildItem $Out -Recurse -File).Count
if (-not $NoZip) {
  $zip = "$Out.zip"; if (Test-Path -LiteralPath $zip) { throw "$zip is there already" }
  Add-Type -AssemblyName System.IO.Compression.FileSystem
  [IO.Compression.ZipFile]::CreateFromDirectory($Out, $zip, 'Optimal', $true)
  "release zip: $zip ({0:N0} MB)" -f ((Get-Item $zip).Length / 1MB)
}

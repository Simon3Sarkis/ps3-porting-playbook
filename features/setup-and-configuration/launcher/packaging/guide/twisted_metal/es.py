# The guide in Spanish: every piece of text of en.py and its translation (make_guide.py says how)
NAME = 'Twisted Metal'
LANGUAGE = 'Spanish'
TITLE = 'Twisted Metal en tu PC: instalación y primer inicio'
HEAD = 'Instalación y primer inicio'
SKETCH = 'un dibujo, no una foto'
MENU = dict(save='GUARDAR', defaults='RESTABLECER VALORES', downloads='REESCALADO: ARCHIVOS', download='DESCARGAR', accept='ACEPTAR Y DESCARGAR', restart='REINICIAR AHORA', remove='QUITAR', apply='APLICAR', beta='beta', report='GUARDAR UN INFORME')
TEXTS = {
    'HDR, and the colours':
        'HDR y colores',
    'Sun, fire, sparks and lamps brighter than white. You need a display with HDR, and HDR has to be switched on **in Windows first**: Settings, System, Display, HDR.':
        'Sol, fuego, chispas y lámparas más brillantes que el blanco. Hace falta una pantalla HDR, y el HDR debe estar **activado antes en Windows**: Configuración, Sistema, Pantalla, HDR.',
    '**Brightest light:** raise it until the square in the middle can just no longer be seen.':
        '**Luz máxima:** súbela hasta que el cuadrado del centro apenas deje de verse.',
    '**Scene:** as bright as you like to look at. The menus and signs below it should not dazzle.':
        '**Escena:** el brillo que más te guste. Los menús e indicadores, debajo, no deben deslumbrar.',
    '**Light above white,** three looks. Faithful: close to the console. Medium: fire glows, sparks and lamps shine. Strong: as much light as the display has.':
        '**Más allá del blanco,** tres estilos. Fiel: cerca de la consola. Medio: el fuego arde, chispas y lámparas brillan. Fuerte: toda la luz de la pantalla.',
    '**Where it is:** PC SETTINGS, DISPLAY. Switch **HDR** on, then open **HDR CALIBRATION** below it. In the pause menu of a match the game stands beside the window. At the end press {menu:apply}.':
        '**Dónde está:** AJUSTES DE PC, PANTALLA. Activa **HDR** y abre **CALIBRACIÓN HDR**, justo debajo. En el menú de pausa de una partida ves el juego junto a la ventana. Al final pulsa {menu:apply}.',
    '**The page COLOUR** works without HDR too: exposure, contrast, highlights, shadows, saturation, temperature, gamma and black level. You see each change at once.':
        '**La página COLOR** funciona también sin HDR: exposición, contraste, luces altas, sombras, saturación, temperatura, gamma y nivel de negro. Cada cambio se ve enseguida.',
    '**The row HDR is grey?** Then HDR is switched off in Windows, or the display has none. The line at the bottom says which.':
        '**¿La línea HDR está en gris?** El HDR está desactivado en Windows o la pantalla no lo tiene. La línea de abajo dice cuál de las dos cosas.',
    'The photo mode':
        'El modo foto',
    'The match stands still, and a free camera flies over the whole map. Afterwards the game goes on exactly where it stood, and your settings stay as they are.':
        'La partida se detiene y una cámara libre vuela por todo el mapa. Después el juego sigue justo donde estaba, y tus ajustes no cambian.',
    'Four pages: camera, colours, what is in the scene, and the frame.':
        'Cuatro páginas: la cámara, los colores, lo que muestra la escena y el marco.',
    'The keys, or the buttons of your controller.':
        'Las teclas, o los botones de tu mando.',
    '**Open it** in a match: [[F3]], or the pause menu, tab **PHOTO MODE**. In the pause menu Select or the touchpad does it too.':
        '**Ábrelo** durante una partida: [[F3]], o la pestaña **MODO FOTO** del menú de pausa. En ese menú también lo abre Select o el panel táctil.',
    '**Your pictures** are in your Windows folder Pictures, in the folder `Twisted Metal`. They can be two or four times as wide and as high as the screen. The panel, the lines and the signs of the game are not in them.':
        '**Tus fotos** están en la carpeta Imágenes de Windows, carpeta `Twisted Metal`. Pueden ser dos o cuatro veces más anchas y altas que la pantalla. El panel, las líneas y los indicadores del juego no salen.',
    'It does not work in split screen or while a film is shown.':
        'No funciona con la pantalla dividida ni mientras se ve un vídeo.',
    'Skipping, and the trophies':
        'Saltar vídeos, y los trofeos',
    'Skip a logo at the start':
        'Saltar un logotipo al inicio',
    'Press any button.':
        'Pulsa cualquier botón.',
    'Skip a film':
        'Saltar un vídeo',
    'Hold any button for one second. A sign in the picture shows how far it is.':
        'Mantén cualquier botón durante un segundo. Una señal en la imagen muestra cuánto falta.',
    'No logos and no film at the start':
        'Sin logotipos ni vídeo al inicio',
    'PC SETTINGS, SYSTEM, **SKIP INTRO**: the game starts in the main menu.':
        'AJUSTES DE PC, SISTEMA, **SALTAR LA INTRODUCCIÓN**: el juego empieza en el menú principal.',
    'Where are the trophies?':
        '¿Dónde están los trofeos?',
    'PC SETTINGS, **TROPHIES** shows all 40, what they ask for, and when you earned them. If you bring a saved game over from RPCS3, its trophies come along.':
        'AJUSTES DE PC, **TROFEOS** muestra los 40, lo que piden y cuándo los ganaste. Si traes una partida guardada de RPCS3, sus trofeos vienen con ella.',
    'Can I earn all of them?':
        '¿Se pueden ganar todos?',
    "27 of the 40. Twelve need games over the network, and Sony's servers for them are gone. The platinum needs all the others, so it cannot be earned either.":
        '27 de 40. Doce necesitan partidas en red, y los servidores de Sony ya no existen. El platino necesita todos los demás, así que tampoco se puede ganar.',
    '**DualSense:** ADAPTIVE TRIGGERS lets you feel weapons, gas and brake in the triggers, together with the vibration. **Xbox One and newer:** TRIGGER VIBRATION lets the triggers shake along. Both are off until you switch them on.':
        '**DualSense:** GATILLOS ADAPTATIVOS te hace sentir armas, gas y freno en los gatillos, junto con la vibración. **Xbox One y posteriores:** VIBRACIÓN DE LOS GATILLOS los hace vibrar también. Ambos están desactivados al principio.',
    'DLSS PRESET':
        'PREAJUSTE DLSS',
    "on the page GRAPHICS chooses which of NVIDIA's models makes the picture. Default is NVIDIA's own choice. If the NVIDIA App forces a preset, that one counts, and the menu says so.":
        'en la página GRÁFICOS elige qué modelo de NVIDIA crea la imagen. Por defecto es la elección de NVIDIA. Si la NVIDIA App impone un preajuste, cuenta ese, y el menú lo dice.',
    '**APPLY** appears as soon as something is changed: at the end of the page, and with its button in the last line.':
        '**APLICAR** aparece en cuanto algo ha cambiado: al final de la página, y con su tecla en la última línea.',
    'Only when you press a button that says so: "Get what is missing", or a download in the menu of the game. It sends nothing about you. With DLSS installed, NVIDIA\'s own software may fetch newer DLSS files by itself.':
        'Solo cuando pulsas un botón que lo dice: «Get what is missing», o una descarga en el menú del juego. No envía nada sobre ti. Con DLSS instalado, el software de NVIDIA puede buscar por su cuenta archivos DLSS más nuevos.',
    'This port is free software under the GPL, version 3. The icon is by LittleMissGhostess, from SteamGridDB. It shows artwork of the game, which belongs to Sony Interactive Entertainment. RPCS3 is made by its own team and is not part of this program. All licences: `bin\\licenses\\READ-ME-FIRST.txt`.':
        'Este port es software libre bajo la licencia GPL, versión 3. El icono es de LittleMissGhostess, de SteamGridDB. Muestra una imagen del juego, que pertenece a Sony Interactive Entertainment. RPCS3 lo hace su propio equipo y no forma parte de este programa. Todas las licencias: `bin\\licenses\\READ-ME-FIRST.txt`.',
    'Delete the folder of the game and the shortcuts. Your saved games are in it (`data\\user`): copy that folder first if you want to keep them. There is nothing else: no entries in Windows, no services.':
        'Borra la carpeta del juego y los accesos directos. Tus partidas están dentro (`data\\user`): copia antes esa carpeta si quieres conservarlas. No hay nada más: ni entradas en Windows ni servicios.',
    '**Three things are only in the game:** the downloads for upscaling, changing the buttons of the controller, and setting up a controller that the game does not know.':
        '**Tres cosas solo se hacen en el juego:** las descargas para el reescalado, cambiar los botones del mando y configurar un mando que el juego no conoce.',
    'This one, `Twisted Metal.exe`. The one with **Configuration** in its name is for the settings, later.':
        'Este, `Twisted Metal.exe`. El que lleva **Configuration** en el nombre es para los ajustes, más tarde.',
    'Upscaling: what you can download':
        'Reescalado: lo que puedes descargar',
    'Reports are welcome, above all from Radeon and Intel cards.':
        'Los informes son bienvenidos, sobre todo de tarjetas Radeon e Intel.',
    "In the game FSR 3 was tried on an NVIDIA card; its upscaling step alone was also tried on the Steam Deck's AMD chip. Nobody has tried it on a desktop Radeon or an Intel card yet. If you have a Radeon, please try FSR 4 too: nobody has. Then PC SETTINGS, SYSTEM, {menu:report}, whether it went well or not. The report is a file on your PC; nothing is sent by itself.":
        'En el juego, FSR 3 se probó en una tarjeta NVIDIA; su paso de reescalado solo se probó también en el chip AMD de la Steam Deck. Nadie lo ha probado todavía en una Radeon de escritorio ni en una tarjeta Intel. Si tienes una Radeon, prueba también FSR 4: nadie lo ha hecho. Después AJUSTES DE PC, SISTEMA, {menu:report}, haya ido bien o mal. El informe es un archivo en tu PC; nada se envía solo.',
    "If you install DLSS, NVIDIA's own software (driver, NVIDIA App) may still bring newer DLSS files by itself: its licence allows that, and the game neither asks for it nor can prevent it.":
        'Si instalas DLSS, el software de NVIDIA (controlador, NVIDIA App) puede traer por su cuenta archivos DLSS más nuevos: su licencia lo permite, y el juego ni lo pide ni puede impedirlo.',
    'In the main menu or in the pause menu choose **OPTIONS**, then **PC SETTINGS**. What you change is seen at once, but it is only kept when you say so.':
        'En el menú principal o en el menú de pausa elige **OPTIONS** (opciones) y después **AJUSTES DE PC**. Lo que cambias se ve enseguida, pero solo se guarda cuando tú lo dices.',
    '**No picture, or a wrong one, after you changed a setting?** Close the game, start **Twisted Metal Configuration**, choose **{menu:defaults}** and **{menu:save}**. Your saved games and downloaded upscalers stay.':
        '**¿No hay imagen, o sale mal, tras cambiar un ajuste?** Cierra el juego, inicia **Twisted Metal Configuration**, elige **{menu:defaults}** y después **{menu:save}**. Tus partidas y los archivos de reescalado descargados se quedan.',
    'Settings without the game':
        'Los ajustes sin el juego',
    '**Twisted Metal Configuration** has the same PC settings, in a window of its own. It helps when a setting has made the picture wrong.':
        '**Twisted Metal Configuration** tiene los mismos ajustes de PC, en una ventana propia. Ayuda cuando un ajuste ha estropeado la imagen.',
    '**Where it is:** in the Start menu, or beside `Twisted Metal.exe` in the folder of the game.':
        '**Dónde está:** en el menú Inicio, o junto a `Twisted Metal.exe` en la carpeta del juego.',
    '**{menu:save}** keeps what you have changed.':
        '**{menu:save}** conserva lo que has cambiado.',
    '**{menu:defaults}** puts everything back to what suits your PC, keys and buttons too. It asks first, and nothing is written before you save. Your saved games stay.':
        '**{menu:defaults}** devuelve todo a lo que conviene a tu PC, también las teclas y los botones. Pregunta primero, y nada se escribe antes de guardar. Tus partidas se quedan.',
    '**Close the game first.** While it runs, nothing is saved from here.':
        '**Cierra primero el juego.** Mientras funciona, desde aquí no se guarda nada.',
    'Every graphics card. It is built in and works at once.':
        'Todas las tarjetas gráficas. Ya está integrado.',
    'GeForce RTX cards. Download: 63 MB.':
        'Tarjetas GeForce RTX. Descarga: 63 MB.',
    'Radeon RX 6000 and newer. Download: 36 MB.':
        'Radeon RX 6000 y más nuevas. Descarga: 36 MB.',
    'Most cards, best on Intel Arc. Download: 78 MB.':
        'La mayoría de las tarjetas, ideal en Intel Arc. Descarga: 78 MB.',
    "Take only what you want, on the page GRAPHICS under {menu:downloads}. {menu:download} shows you the licence of the maker first. {menu:accept} gets the files from the maker's page on GitHub; you can play on meanwhile. Then press {menu:restart}, choose it under UPSCALING and press {menu:apply}. {menu:remove} takes the files away again.":
        'Toma solo lo que quieras, en la página GRÁFICOS bajo {menu:downloads}. {menu:download} muestra primero la licencia del fabricante. {menu:accept} trae los archivos de la página del fabricante en GitHub; mientras tanto puedes seguir jugando. Después pulsa {menu:restart}, elígelo en REESCALADO y pulsa {menu:apply}. {menu:remove} vuelve a quitar los archivos.',
    'FSR 4 ({menu:beta})':
        'FSR 4 ({menu:beta})',
    'DLSS, FSR 4 and XeSS are not in the download of this game.':
        'DLSS, FSR 4 y XeSS no están en la descarga de este juego.',
    'A processor with AVX2 (Intel from 2013, AMD from 2015), 8 GB of memory, a graphics card with Vulkan 1.3, and free space: 16 GB if your copy of the game is an .iso, 2 to 4 GB if it is a folder.':
        'Un procesador con AVX2 (Intel desde 2013, AMD desde 2015), 8 GB de memoria, una tarjeta gráfica con Vulkan 1.3 y espacio libre: 16 GB si tu copia del juego es un .iso, de 2 a 4 GB si es una carpeta.',
    'Choose **Extract All...**':
        'Elige **Extraer todo...** (Extract All)',
    'On Windows 11 the first menu looks a little different, but **Extract All** is in it too.':
        'En Windows 11 el primer menú es algo distinto, pero **Extraer todo** también está en él.',
    'Your Windows may hide the endings of the names, such as .zip and .exe. The files are the same.':
        'Quizá tu Windows oculta el final de los nombres, como .zip y .exe. Los archivos son los mismos.',
    '... and choose where':
        '... y elegir dónde',
    'Windows asks for a folder. You can leave it as it is.':
        'Windows pregunta por una carpeta. Puedes dejar lo que pone.',
    'Where the new folder will be. Any place will do.':
        'Dónde estará la carpeta nueva. Sirve cualquier sitio.',
    'Press **Extract**.':
        'Pulsa **Extraer** (Extract).',
    'A new folder appears. In it is the program, together with its files. **Leave them together.**':
        'Aparece una carpeta nueva. Dentro está el programa con sus archivos. **Déjalos juntos.**',
    'Windows makes a folder inside a folder. That is fine.':
        'Windows crea una carpeta dentro de otra. Es normal.',
    'The unpacked download.':
        'La descarga descomprimida.',
    'Update 1.06: a folder with the five .pkg files.':
        'Actualización 1.06: una carpeta con los cinco archivos .pkg.',
    'The PS3 system software.':
        'El software del sistema de PS3.',
    'RPCS3, as it was downloaded.':
        'RPCS3, tal como se descargó.',
    'Your copy of the game.':
        'Tu copia del juego.',
    'The same with folders:':
        'Lo mismo con carpetas:',
    'your game is a folder, the one that has PS3_GAME in it. RPCS3 is a folder too, the one with rpcs3.exe.':
        'tu juego es una carpeta, la que contiene PS3_GAME. RPCS3 también es una carpeta, la de rpcs3.exe.',
    '**You use RPCS3 already?** If the system software and the update are installed in it, they are found there. Nothing in your RPCS3 is changed.':
        '**¿Ya usas RPCS3?** Si el software del sistema y la actualización están instalados en él, se encuentran ahí. En tu RPCS3 no se cambia nada.',
    'The program. It has the icon with the flames.':
        'El programa. Su icono muestra llamas.',
    'Windows may show a blue window like this one. Click':
        'Windows puede mostrar una ventana azul como esta. Haz clic en',
    ', then':
        ', y después en',
    'Why?':
        '¿Por qué?',
    'Windows knows programs by a paid signature or by how many people have used them. This is a free fan project: it has no signature, and it is new. So Windows cannot say whether it is good or bad.':
        'Windows conoce los programas por una firma de pago o por cuánta gente los ha usado. Este es un proyecto gratuito de aficionados: no tiene firma y es nuevo. Por eso Windows no puede decir si es bueno o malo.',
    "Only go on when you have this download from the project's own page.":
        'Sigue solo si esta descarga viene de la página del proyecto.',
    'If somebody sent it to you or you found it elsewhere, do not run it. The program needs no administrator rights.':
        'Si alguien te la envió o la encontraste en otro sitio, no la ejecutes. El programa no necesita permisos de administrador.',
    'More pictures a second: upscaling':
        'Más imágenes por segundo: reescalado',
    'PC SETTINGS, GRAPHICS, **UPSCALING**: the scene is drawn smaller and made large again out of several pictures. That gives more pictures a second and smooth edges. Off is the original.':
        'AJUSTES DE PC, GRÁFICOS, **REESCALADO**: la escena se dibuja más pequeña y se agranda a partir de varias imágenes. Eso da más imágenes por segundo y bordes suaves. Lo original es «No».',
    'FSR 3':
        'FSR 3',
    'DLSS':
        'DLSS',
    'FSR 4':
        'FSR 4',
    'XeSS':
        'XeSS',
    'UPSCALING QUALITY':
        'CALIDAD DE REESCALADO',
    'says how much smaller the scene is drawn: Native AA (DLSS: DLAA) not at all, only the edges get smoother; then Quality, Balanced, Performance and Ultra Performance, each faster and less fine than the one before. XeSS has two more steps. The size stands beside each step.':
        'dice cuánto más pequeña se dibuja la escena: AA nativo (DLSS: DLAA) la deja a tamaño normal y solo suaviza los bordes; después Calidad, Equilibrado, Rendimiento y Ultra rendimiento, cada uno más rápido y menos fino que el anterior. XeSS tiene dos niveles más. El tamaño está escrito al lado.',
    'While upscaling is on,':
        'Mientras el reescalado está activado,',
    'Internal resolution':
        'Resolución interna',
    'and':
        'y',
    'Anti-aliasing':
        'Suavizado de bordes',
    'are grey: it does both. It needs "Effects on the graphics card" to be on.':
        'están en gris: se encarga de los dos. Hace falta que «Efectos en la gráfica» esté activado.',
    'Needs 15.9 GB, 5.0 GB free on C:':
        'Needs 15.9 GB, 5.0 GB free on C:',
    'The main menu. **OPTIONS** leads to the settings of the game and to **PC SETTINGS**.':
        'El menú principal. **OPTIONS** lleva a los ajustes del juego y a **AJUSTES DE PC**.',
    'What you need':
        'Lo que necesitas',
    'Four things and one that is optional. The setup recognises all of them by itself, whatever their names are.':
        'Cuatro cosas y una opcional. El programa las reconoce todas por sí mismo, se llamen como se llamen.',
    'needed':
        'necesario',
    'This download':
        'Esta descarga',
    'The zip file with the program in it. No game is inside: the PC version is made on your PC, from your copy.':
        'El archivo zip con el programa. No contiene el juego: la versión para PC se hace en tu PC, a partir de tu copia.',
    'Your own copy of the game':
        'Tu propia copia del juego',
    'Twisted Metal (2012) for PlayStation 3, the disc for the USA with the number BCUS98106. Decrypted: an':
        'Twisted Metal (2012) para PlayStation 3, el disco de Estados Unidos con el número BCUS98106. Descifrado: un archivo',
    '.iso':
        '.iso',
    'file, or a':
        ', o una',
    'folder':
        'carpeta',
    'with PS3_GAME in it. This guide does not say where to download games.':
        'con PS3_GAME dentro. Esta guía no dice dónde descargar juegos.',
    'RPCS3':
        'RPCS3',
    'A free program from':
        'Un programa gratuito, en',
    'rpcs3.net':
        'rpcs3.net',
    ". The game's program on your disc is encrypted; RPCS3 decrypts it on your PC, once. The file as you download it (.7z) is enough. You do not have to open it.":
        '. El programa del juego está cifrado en tu disco; RPCS3 lo descifra en tu PC, una sola vez. Basta el archivo tal como lo descargas (.7z). No hace falta abrirlo.',
    'PS3 system software':
        'Software del sistema de PS3',
    'A free file from Sony: on':
        'Un archivo gratuito de Sony: en',
    'playstation.com':
        'playstation.com',
    ', look for "PS3 system software update". It is called':
        ', busca «software del sistema PS3». Se llama',
    'PS3UPDAT.PUP':
        'PS3UPDAT.PUP',
    '. If your RPCS3 has it installed already, you do not need the file.':
        '. Si tu RPCS3 ya lo tiene instalado, no necesitas el archivo.',
    'optional':
        'opcional',
    'Update 1.06':
        'Actualización 1.06',
    "Sony's last update of the game: five files that end in .pkg, or installed in your RPCS3. Recommended, but the game works without it, and you can add it later.":
        'La última actualización del juego de Sony: cinco archivos .pkg, o instalada en tu RPCS3. Recomendada, pero el juego funciona sin ella y puedes añadirla más tarde.',
    'your PC':
        'tu PC',
    'Windows 10 or 11, 64 bit':
        'Windows 10 u 11, 64 bits',
    'A processor with AVX2 (Intel from 2013, AMD from 2015), 8 GB of memory, a graphics card with Vulkan 1.3, and 17 GB of free space (4 GB if your copy of the game is a folder).':
        'Un procesador con AVX2 (Intel desde 2013, AMD desde 2015), 8 GB de memoria, una tarjeta gráfica con Vulkan 1.3 y 17 GB libres (4 GB si tu copia del juego es una carpeta).',
    'You do not have RPCS3, the system software or the update?':
        '¿No tienes RPCS3, el software del sistema o la actualización?',
    'The setup can get these three for you':
        'El programa puede traértelos',
    ', from their makers, when you press a button. See the page "Something is missing". Only the game you must have yourself.':
        ', de sus autores, cuando pulsas un botón. Mira la página «Falta algo». Solo el juego tienes que ponerlo tú.',
    'Unpack the download':
        'Descomprimir la descarga',
    'Windows shows you what is inside a zip file without unpacking it. The program does not work from there, so unpack it first.':
        'Windows muestra lo que hay en un archivo zip sin descomprimirlo. El programa no funciona desde ahí: descomprímelo primero.',
    'C: &rsaquo; Games &rsaquo; My game':
        'C: &rsaquo; Games &rsaquo; My game',
    'TwistedMetal-1.0.0-windows-x64.zip':
        'TwistedMetal-1.0.0-windows-x64.zip',
    'Open':
        'Abrir',
    'Extract All...':
        'Extraer todo...',
    'Copy':
        'Copiar',
    'TwistedMetal-1.0.0-windows-x64':
        'TwistedMetal-1.0.0-windows-x64',
    'bin':
        'bin',
    'Twisted Metal - Guide.pdf':
        'Twisted Metal - Guide.pdf',
    'Twisted Metal.exe':
        'Twisted Metal.exe',
    'README.txt':
        'README.txt',
    'recomplauncher.json':
        'recomplauncher.json',
    'Click on the zip file with the **right** mouse button.':
        'Haz clic en el archivo zip con el botón **derecho** del ratón.',
    'Choose **Extract All**, then Extract.':
        'Elige **Extraer todo** y después Extraer.',
    'A new folder appears. In it is the program, together with its files. Leave them together.':
        'Aparece una carpeta nueva. Dentro está el programa con sus archivos. Déjalos juntos.',
    '"Extract All" makes a folder inside a folder. That is fine.':
        '«Extraer todo» crea una carpeta dentro de otra. Es normal.',
    'Put everything into one folder':
        'Ponerlo todo en una carpeta',
    'Any folder will do. The order and the names do not matter, and folders inside it are fine too.':
        'Sirve cualquier carpeta. El orden y los nombres no importan, y puede haber carpetas dentro.',
    '&nbsp;the unpacked download':
        '&nbsp;la descarga descomprimida',
    'Twisted Metal (USA).iso':
        'Twisted Metal (USA).iso',
    '&nbsp;your copy of the game':
        '&nbsp;tu copia del juego',
    'rpcs3-v0.0.44-win64.7z':
        'rpcs3-v0.0.44-win64.7z',
    '&nbsp;as it was downloaded':
        '&nbsp;tal como se descargó',
    '&nbsp;the PS3 system software':
        '&nbsp;el software del sistema de PS3',
    'Update':
        'Update',
    '&nbsp;with the five .pkg files':
        '&nbsp;con los cinco archivos .pkg',
    '**Your game is a folder?** Then put the whole folder here instead of the .iso, the one that has `PS3_GAME` in it.':
        '**¿Tu juego es una carpeta?** Pon aquí, en lugar del .iso, la carpeta entera que contiene `PS3_GAME`.',
    '**You use RPCS3 already?** Then you can put its folder here, the one with `rpcs3.exe`. If the system software and the update are installed in it, they are found there. Nothing in your RPCS3 is changed.':
        '**¿Ya usas RPCS3?** Puedes poner aquí su carpeta, la de `rpcs3.exe`. Si el software del sistema y la actualización están instalados en él, se encuentran ahí. En tu RPCS3 no se cambia nada.',
    '**Something is missing?** Go on anyway. The next steps show what can be done.':
        '**¿Falta algo?** Sigue de todos modos. Los pasos siguientes muestran qué hacer.',
    'the same with folders':
        'lo mismo con carpetas',
    'Twisted Metal':
        'Twisted Metal',
    '&nbsp;with PS3_GAME in it':
        '&nbsp;con PS3_GAME dentro',
    '&nbsp;with rpcs3.exe':
        '&nbsp;con rpcs3.exe',
    'Start the program':
        'Iniciar el programa',
    'Open the unpacked folder and double click `Twisted Metal.exe`.':
        'Abre la carpeta descomprimida y haz doble clic en `Twisted Metal.exe`.',
    'Windows protected your PC':
        'Windows protegió su PC',
    'Microsoft Defender SmartScreen prevented an unrecognized app from starting. Running this app might put your PC at risk.':
        'Microsoft Defender SmartScreen impidió el inicio de una aplicación no reconocida. Si ejecuta esta aplicación, podría poner en riesgo su PC.',
    'More info':
        'Más información',
    'Run anyway':
        'Ejecutar de todas formas',
    "Don't run":
        'No ejecutar',
    'Windows may show a blue window like this. Click **More info**.':
        'Windows puede mostrar una ventana azul como esta. Haz clic en **Más información**.',
    'Then click **Run anyway**.':
        'Después haz clic en **Ejecutar de todas formas**.',
    '**Why this window?** Windows knows programs by a paid signature or by how many people have used them. This is a free fan project: it has no signature, and it is new. So Windows cannot say whether it is good or bad.':
        '**¿Por qué sale?** Windows conoce los programas por una firma de pago o por cuánta gente los ha usado. Este es un proyecto gratuito de aficionados: no tiene firma y es nuevo. Por eso Windows no puede decir si es bueno o malo.',
    "**What is right to do?** Only go on when you have this download from the project's own page. If somebody sent it to you or you found it elsewhere, do not run it.":
        '**¿Qué es lo correcto?** Sigue solo si esta descarga viene de la página del proyecto. Si alguien te la envió o la encontraste en otro sitio, no la ejecutes.',
    'The program needs no administrator rights. If Windows asks for them, something is not as it should be.':
        'El programa no necesita permisos de administrador. Si Windows los pide, algo no es como debería.',
    'Look at the list':
        'Mirar la lista',
    'The program looks through the folder by itself, for some seconds. Then it shows what it has found.':
        'El programa recorre la carpeta por sí mismo durante unos segundos y muestra lo que ha encontrado. Su ventana está en inglés.',
    'The folder that was looked through.':
        'La carpeta que se ha recorrido.',
    '**Green:** found, and right. The line below says what it is and where.':
        '**Verde:** encontrado y correcto. La línea de abajo dice qué es y dónde está.',
    '**Optional.** Without the update there is a grey sign here instead. That is no problem.':
        '**Opcional (optional).** Sin la actualización hay aquí un signo gris. No es ningún problema.',
    '**Change...** if you want another file than the one that was found. Hardly ever needed.':
        '**Change...** si quieres otro archivo que el encontrado. Casi nunca hace falta.',
    '**Options...** if the game is to go to another place, or without shortcuts.':
        '**Options...** si el juego debe ir a otro sitio, o sin accesos directos.',
    'All needed lines are green? Press **INSTALL**.':
        '¿Todas las líneas necesarias están verdes? Pulsa **INSTALL**.',
    'You have put something into the folder just now? Press **Look again**. Your things are in another place? **Other folder...**, or drop the folder on the window.':
        '¿Acabas de añadir algo a la carpeta? Pulsa **Look again** (buscar otra vez). ¿Tus archivos están en otro sitio? **Other folder...** (otra carpeta), o suelta la carpeta sobre la ventana.',
    'Something is missing':
        'Falta algo',
    'A red sign: this is needed and was not found. The line says what it is and where it comes from.':
        'Un signo rojo: es necesario y no se ha encontrado. La línea dice qué es y de dónde viene.',
    '**Red:** needed, and not here.':
        '**Rojo:** necesario, y no está.',
    '**Grey:** optional. The game works without it.':
        '**Gris:** opcional. El juego funciona sin ello.',
    '**Get what is missing** downloads it for you. It only starts when you press it.':
        '**Get what is missing** (traer lo que falta) lo descarga por ti, y solo cuando lo pulsas.',
    'What it gets, how large it is and from whom: RPCS3 from its makers, the rest from Sony.':
        'Qué se descarga, cuánto ocupa y de quién viene: RPCS3 de sus autores, lo demás de Sony.',
    'You do not want the update? Switch it **off** here.':
        '¿No quieres la actualización? Ponlo aquí en **Off**.',
    'When everything is there, the red signs turn green, and [[INSTALL]] can be pressed.':
        'Cuando está todo, los signos rojos se vuelven verdes y se puede pulsar [[INSTALL]].',
    '**No internet on this PC?** Then get the files on another one, put them into the folder as they are and press **Look again**. The setup itself needs no internet.':
        '**¿Este PC no tiene internet?** Descarga los archivos en otro, ponlos tal cual en la carpeta y pulsa **Look again**. La instalación misma no necesita internet.',
    'Press INSTALL':
        'Pulsar INSTALL',
    "Now the PC version is made from your copy: files are copied, the game's program is translated and compiled for your PC.":
        'Ahora se hace la versión para PC a partir de tu copia: se copian archivos, y el programa del juego se traduce y se compila para tu PC.',
    'What is being done just now.':
        'Lo que se está haciendo ahora.',
    'How far it is, and how long it still takes.':
        'Por dónde va y cuánto falta.',
    '**Cancel** stops it. Nothing is lost: next time it goes on from there.':
        '**Cancel** lo detiene. No se pierde nada: la próxima vez sigue desde ahí.',
    '**How long?** Usually 5 to 15 minutes, on an old PC up to half an hour. The PC is busy meanwhile.':
        '**¿Cuánto tarda?** Normalmente de 5 a 15 minutos, en un PC viejo hasta media hora. Mientras tanto el PC está ocupado.',
    '**Your own files are not changed**, neither the game nor RPCS3.':
        '**Tus propios archivos no se cambian**, ni el juego ni RPCS3.',
    "If your virus scanner asks about a new file `tmx_code.dll`: that is the game's program, made on your PC a moment ago.":
        'Si tu antivirus pregunta por un archivo nuevo `tmx_code.dll`: es el programa del juego, hecho hace un momento en tu PC.',
    '**Keep your .iso or your game folder.** Repair needs it, and a game that was a folder is played from there. (Or switch that off under Options before you install.) What you have only downloaded for this may go: the .7z of RPCS3, PS3UPDAT.PUP and the .pkg files. **Never delete an RPCS3 folder that you use:** the saved games of all your games are in it.':
        '**Conserva tu .iso o la carpeta de tu juego.** Repair la necesita, y un juego que era una carpeta se juega desde ahí. (Se puede cambiar en Options antes de instalar.) Lo que solo descargaste para esto puede irse: el .7z de RPCS3, PS3UPDAT.PUP y los archivos .pkg. **No borres nunca una carpeta de RPCS3 que uses:** contiene las partidas de todos tus juegos.',
    'Play':
        'Jugar',
    'When the installation is done, the game starts by itself. Next time, use the shortcut on the desktop or in the Start menu.':
        'Cuando termina la instalación, el juego empieza solo. La próxima vez usa el acceso directo del escritorio o del menú Inicio.',
    'The first start chooses settings that suit your PC and your display. After an update of this program or a new graphics driver, the graphics are prepared once: about half a minute, on small PCs one to two minutes. With **Esc** you play at once, and the rest is made while you play.':
        'El primer inicio elige ajustes adecuados para tu PC y tu pantalla. Tras una actualización de este programa o un nuevo controlador gráfico, los gráficos se preparan una vez: medio minuto más o menos, de uno a dos minutos en un PC pequeño. Con **Esc** juegas enseguida y el resto se hace mientras juegas.',
    'Controller':
        'Mando',
    'Plug it in or connect it by Bluetooth, at any time. The button pictures in the game follow it.':
        'Conéctalo por cable o Bluetooth, en cualquier momento. Las imágenes de los botones en el juego lo siguen.',
    'Mouse':
        'Ratón',
    'Move it and the pointer appears. Use the controller and the pointer goes away.':
        'Muévelo y aparece el puntero. Usa el mando y desaparece.',
    'Shows how many pictures a second your PC makes.':
        'Muestra cuántas imágenes por segundo hace tu PC.',
    'Whole screen or window.':
        'Pantalla completa o ventana.',
    'Alt':
        'Alt',
    'Enter':
        'Intro',
    'does the same.':
        'hace lo mismo.',
    'Ends the game. In a match it asks first.':
        'Cierra el juego. En una partida pregunta antes.',
    'The settings, and APPLY':
        'Los ajustes, y APLICAR',
    'Left and right change a setting.':
        'Izquierda y derecha cambian un ajuste.',
    '**APPLY** appears as soon as something is changed. Choose it, or press the button that is shown in the last line.':
        '**APLICAR** aparece en cuanto algo ha cambiado. Elígelo, o pulsa la tecla que se ve en la última línea.',
    '{pic:game_question.png}':
        '{pic:game_question.png}',
    'The game asks:':
        'El juego pregunta:',
    'Do you want to save the changes?':
        '¿Quieres guardar los cambios?',
    'YES':
        'SÍ',
    'keeps them.':
        'los guarda.',
    'NO':
        'NO',
    'puts everything back as it was.':
        'deja todo como estaba.',
    'If you leave the page without APPLY, it asks the same.':
        'Si sales de la página sin APLICAR, pregunta lo mismo.',
    'Controllers, keyboard and mouse':
        'Mandos, teclado y ratón',
    'Controllers of PlayStation, Xbox and Nintendo and many others work by themselves. Everything else is under PC SETTINGS, CONTROLS.':
        'Los mandos de PlayStation, Xbox, Nintendo y muchos otros funcionan solos. Todo lo demás está en AJUSTES DE PC, CONTROLES.',
    '**Button pictures:** by themselves those of the controller you use. Here you can choose others.':
        '**Imágenes de botones:** por sí mismas, las del mando que usas. Aquí puedes elegir otras.',
    '**Vibration:** how strong.':
        '**Vibración:** su fuerza.',
    '**Stick deadzone:** for a worn stick that steers although nobody touches it.':
        '**Zona muerta de sticks:** para un stick gastado que gira aunque nadie lo toque.',
    'Further down on the same page: every button of the controller and every key can be changed, and a controller that the game does not know can be **set up**: it asks for one button after the other.':
        'Más abajo en la misma página: se puede cambiar cada botón del mando y cada tecla, y un mando que el juego no conoce se puede **configurar**: pide un botón tras otro.',
    'What you used last leads. A controller that is lost pauses the game.':
        'Manda lo último que has usado. Si el mando se desconecta, el juego hace una pausa.',
    'Preparing the shaders again':
        'Rehacer los shaders',
    'Shaders are small programs for your graphics card. They are prepared when the game is installed. If the picture has faults or stutters, for example after a change of the graphics card, have them made again.':
        'Los shaders son pequeños programas para tu tarjeta gráfica. Se preparan al instalar. Si la imagen tiene fallos o va a tirones, por ejemplo tras cambiar de tarjeta gráfica, haz que se rehagan.',
    'PC SETTINGS, SYSTEM, **PREPARE SHADERS AGAIN**.':
        'AJUSTES DE PC, SISTEMA, **REHACER LOS SHADERS**.',
    'The game closes for it, shows how far it is, and starts again. Your saved games and settings stay.':
        'El juego se cierra para ello, muestra por dónde va y empieza otra vez. Tus partidas guardadas y ajustes se conservan.',
    'On the same page: **GAME VERSION** adds the update later, and **SETUP AGAIN** opens the window of the setup.':
        'En la misma página: **VERSIÓN DEL JUEGO** añade la actualización más tarde, y **REPETIR LA INSTALACIÓN** abre la ventana de instalación.',
    'A new version of this program':
        'Una versión nueva de este programa',
    'Download it, unpack it, start it. It finds the installed version by itself. Your copy of the game, and an RPCS3 that you have chosen, should still be where they were.':
        'Descárgala, descomprímela, iníciala. Encuentra por sí misma la versión instalada. Tu copia del juego, y un RPCS3 que hayas elegido, deben seguir donde estaban.',
    'It says which version is installed and which one it will be.':
        'Aquí se lee qué versión está instalada y cuál será.',
    'Press **UPDATE**. Only what is new is made again.':
        'Pulsa **UPDATE**. Solo se rehace lo que es nuevo.',
    'Your saved games and settings stay as they are.':
        'Tus partidas guardadas y ajustes quedan como están.',
    '**Close the game** before you do this.':
        '**Cierra el juego** antes de hacerlo.',
    '**The update of the game itself** (1.06) is something else. You can add it at any time in the game: PC SETTINGS, SYSTEM, GAME VERSION.':
        '**La actualización del propio juego** (1.06) es otra cosa. Puedes añadirla en cualquier momento en el juego: AJUSTES DE PC, SISTEMA, VERSIÓN DEL JUEGO.',
    'If you like to do it yourself: RPCS3':
        'Si prefieres hacerlo tú: RPCS3',
    'You do not need this page: the setup does it by itself. It is for those who use RPCS3 anyway and want to have the system software and the update in it.':
        'No necesitas esta página: el programa lo hace por sí mismo. Es para quien usa RPCS3 de todas formas y quiere tener en él el software del sistema y la actualización.',
    'Unpack RPCS3 and start `rpcs3.exe`. Open the menu **File**.':
        'Descomprime RPCS3 e inicia `rpcs3.exe`. Abre el menú **File** (Archivo).',
    'The system software: **Install Firmware**, then the file `PS3UPDAT.PUP`. It takes a minute or two.':
        'El software del sistema: **Install Firmware**, y después el archivo `PS3UPDAT.PUP`. Tarda uno o dos minutos.',
    'The update (optional): **Install Packages/Raps/Edats**, then the five .pkg files, all at once.':
        'La actualización (opcional): **Install Packages/Raps/Edats**, y después los cinco archivos .pkg, todos a la vez.',
    'Then put the folder of RPCS3 into your one folder, or leave it where it is and choose it in the setup with **Change...** in the line RPCS3. The setup shows "Already installed in your RPCS3".':
        'Pon después la carpeta de RPCS3 en tu carpeta única, o déjala donde está y elígela con **Change...** en la línea RPCS3. La ventana muestra entonces «Already installed in your RPCS3».',
    'When something fails':
        'Cuando algo falla',
    'The window says what is wrong. Here is what the messages mean and what helps.':
        'La ventana dice qué está mal, en inglés. Aquí está lo que significan los mensajes y qué ayuda.',
    'The line with the red sign has the message.':
        'El mensaje está en la línea del signo rojo.',
    '**This disc image is encrypted** You have a copy of the right disc, but nobody can read what is inside. The program that made the copy can usually save it decrypted too. This program cannot do that for you: it has no keys.':
        '**This disc image is encrypted: la imagen del disco está cifrada.** Tienes una copia del disco correcto, pero nadie puede leer lo que contiene. El programa que hizo la copia normalmente también puede guardarla descifrada. Este programa no puede hacerlo: no tiene claves.',
    'Nothing in your files was changed. Put the right copy into the folder and press **Look again**.':
        'En tus archivos no se ha cambiado nada. Pon la copia correcta en la carpeta y pulsa **Look again**.',
    'What the messages mean':
        'Qué significan los mensajes',
    'Twisted Metal was not found here.':
        'Twisted Metal was not found here.',
    'Is your copy in this folder? A game in a zip, rar or 7z file has to be unpacked first. Then press **Look again**.':
        'No se ha encontrado el juego. ¿Está tu copia en esta carpeta? Un juego dentro de un archivo zip, rar o 7z hay que descomprimirlo antes. Después pulsa **Look again**.',
    'This is another edition of Twisted Metal: BCES...':
        'This is another edition of Twisted Metal: BCES...',
    'Only the disc for the USA works, BCUS98106. Discs of other regions and the download version have another program inside.':
        'Es otra edición. Solo sirve el disco de Estados Unidos, BCUS98106. Los discos de otras regiones y la versión descargable contienen otro programa.',
    'The disc image ends too early: it is not complete.':
        'The disc image ends too early: it is not complete.',
    'The file was not copied or downloaded to its end. Copy your disc again.':
        'La imagen del disco está incompleta. Vuelve a copiar tu disco.',
    '... is missing: the copy is damaged or not complete.':
        '... is missing: the copy is damaged or not complete.',
    'A file of the game is not there. Copy the disc again.':
        'Falta un archivo del juego. Vuelve a copiar el disco.',
    'RPCS3 was not found. / PS3UPDAT.PUP was not found.':
        'RPCS3 was not found. / PS3UPDAT.PUP was not found.',
    'Press **Get what is missing**, or put the file into the folder and press **Look again**.':
        'No se ha encontrado. Pulsa **Get what is missing**, o pon el archivo en la carpeta y pulsa **Look again**.',
    '... is not complete: 15 MB of 35 MB are there.':
        '... is not complete: 15 MB of 35 MB are there.',
    'A download that broke off. Delete the file and get it again.':
        'Una descarga que se cortó. Borra el archivo y descárgalo otra vez.',
    'The update is not complete: 1.04 is missing.':
        'The update is not complete: 1.04 is missing.',
    'All five packages belong together: 1.01, 1.02, 1.04, 1.05 and 1.06. You can also go on without the update.':
        'La actualización está incompleta. Los cinco archivos van juntos: 1.01, 1.02, 1.04, 1.05 y 1.06. También puedes seguir sin ella.',
    '... is not on this PC, only in the cloud.':
        '... is not on this PC, only in the cloud.',
    'Your folder is in OneDrive. Click on the file with the right mouse button: **Always keep on this device**. Or use a folder outside of OneDrive, like C:\\Games.':
        'Tu carpeta está en OneDrive. Clic derecho en el archivo: **Mantener siempre en este dispositivo**. O usa una carpeta fuera de OneDrive, como C:\\Games.',
    'Needs 17 GB, 5 GB free on C:':
        'Needs 17 GB, 5 GB free on C:',
    '**Options...**, **Change...**, and choose a folder on a drive with more room.':
        'No hay bastante espacio. **Options...**, **Change...**, y elige una carpeta en una unidad con más sitio.',
    'The program lies here alone, without the files that belong to it.':
        'The program lies here alone, without the files that belong to it.',
    'It was started from inside the zip file. Go back to step 1.':
        'El programa se inició desde dentro del archivo zip. Vuelve al paso 1.',
    '... could not be downloaded.':
        '... could not be downloaded.',
    'The line says why. Press the button again: it goes on where it was. Or get the file yourself.':
        'No se pudo descargar; la línea dice por qué. Pulsa otra vez: sigue donde estaba. O descarga tú el archivo.',
    "This PC's processor is too old":
        "This PC's processor is too old",
    'The game needs AVX2: Intel from 2013, AMD from 2015. There is no way around that.':
        'El procesador es demasiado antiguo. El juego necesita AVX2: Intel desde 2013, AMD desde 2015. No hay otra manera.',
    'The compiled game code cannot be loaded.':
        'The compiled game code cannot be loaded.',
    'Your virus scanner has probably taken `tmx_code.dll` away. Allow the folder of the game there and start again.':
        'Probablemente tu antivirus ha quitado `tmx_code.dll`. Permite ahí la carpeta del juego e inícialo otra vez.',
    'When the game does not start or stops':
        'Cuando el juego no empieza o se detiene',
    'The game looks at its files and tells you what is wrong. **Repair** makes damaged files new, from your own copy.':
        'El juego mira sus archivos y dice qué está mal. **Repair** (reparar) rehace los archivos dañados a partir de tu copia.',
    '**Repair** looks at every file. That takes some minutes; saved games and settings stay.':
        '**Repair** mira cada archivo. Tarda unos minutos; las partidas guardadas y los ajustes se conservan.',
    '**Choose the files again** opens the setup, if your copy lies somewhere else now.':
        '**Choose the files again** abre la instalación, si tu copia está ahora en otro sitio.',
    '**"The game had to stop"** and the files are all right? Start it once more. If it happens again, install the newest driver of your graphics card.':
        '**«The game had to stop»** (el juego tuvo que parar), aunque los archivos están bien: inícialo otra vez. Si se repite, instala el controlador más nuevo de tu tarjeta gráfica.',
    '**You want to tell somebody about a fault?** In the game: PC SETTINGS, SYSTEM, **SAVE A REPORT**. It writes one file, without your name and your folders, and sends nothing. Never pass on anything from the folder `data` itself: it contains the game.':
        '**¿Quieres informar de un fallo?** En el juego: AJUSTES DE PC, SISTEMA, **GUARDAR UN INFORME**. Escribe un solo archivo, sin tu nombre ni tus carpetas, y no envía nada. Nunca des nada de la carpeta `data` misma: contiene el juego.',
    'I have saved games in RPCS3.':
        'Tengo partidas guardadas en RPCS3.',
    'At its first start the game asks whether you want to go on with one of them. It is copied; nothing in RPCS3 is changed. Later: PC SETTINGS, SYSTEM, SAVED GAMES FROM RPCS3.':
        'En el primer inicio el juego pregunta si quieres seguir con una de ellas. Se copia; en RPCS3 no se cambia nada. Más tarde: AJUSTES DE PC, SISTEMA, PARTIDAS DE RPCS3.',
    'Good to know':
        'Es bueno saberlo',
    'Where is the game?':
        '¿Dónde está el juego?',
    'Normally in `%LOCALAPPDATA%\\Programs\\Twisted Metal`. Type that into the address line of a folder. The window of the setup shows the place.':
        'Normalmente en `%LOCALAPPDATA%\\Programs\\Twisted Metal`. Escríbelo en la barra de direcciones de una carpeta. La ventana de instalación muestra el lugar.',
    'Where are my saved games?':
        '¿Dónde están mis partidas guardadas?',
    'In `data\\user` there. That is the folder to keep when you move to another PC.':
        'Allí, en `data\\user`. Es la carpeta que debes conservar si cambias de PC.',
    'How do I remove it?':
        '¿Cómo lo quito?',
    'Does it use the internet?':
        '¿Usa internet?',
    'Only when you press a button that says so: "Get what is missing", or a download in the menu of the game. It sends nothing about you.':
        'Solo cuando pulsas un botón que lo dice: «Get what is missing», o una descarga en el menú del juego. No envía nada sobre ti.',
    'Can I give it to a friend?':
        '¿Puedo dárselo a un amigo?',
    'The download, yes. The installed game, no: it is made from your copy. Your friend needs a copy too.':
        'La descarga, sí. El juego instalado, no: está hecho de tu copia. Tu amigo también necesita una.',
    'Steam Deck':
        'Steam Deck',
    'A version for the Steam Deck comes as an add-on. It is made on your PC from the same copy and then copied to the Deck. It brings its own short guide.':
        'Hay una versión para Steam Deck como complemento. Se hace en tu PC a partir de la misma copia y luego se copia a la Deck. Trae su propia guía corta.',
    'RecompLauncher':
        'RecompLauncher',
    'If you use it: it can install and start this game too.':
        'Si lo usas: también puede instalar e iniciar este juego.',
    'Who made what?':
        '¿Quién hizo qué?',
    'The icon is by LittleMissGhostess, from SteamGridDB. It shows artwork of the game, which belongs to Sony Interactive Entertainment. RPCS3 is made by its own team and is not part of this program. All licences: `bin\\licenses\\READ-ME-FIRST.txt`.':
        'El icono es de LittleMissGhostess, de SteamGridDB. Muestra una imagen del juego, que pertenece a Sony Interactive Entertainment. RPCS3 lo hace su propio equipo y no forma parte de este programa. Todas las licencias: `bin\\licenses\\READ-ME-FIRST.txt`.',
    '**Have fun.** And if you find a mistake, in the game or in this guide, tell the people on the page where you got it.':
        '**Que te diviertas.** Y si encuentras un error, en el juego o en esta guía, dilo en la página donde lo descargaste.',
    'on your PC: installation and first start, step by step':
        'en tu PC: instalación y primer inicio, paso a paso',
    'Version {version}. A fan project: it has nothing to do with Sony and is not approved by it. You need your own copy of the game. "Twisted Metal" and "PlayStation" are trademarks of Sony Interactive Entertainment.':
        'Versión {version}. Un proyecto de aficionados: no tiene nada que ver con Sony ni está aprobado por Sony. Necesitas tu propia copia del juego. «Twisted Metal» y «PlayStation» son marcas de Sony Interactive Entertainment.',
}

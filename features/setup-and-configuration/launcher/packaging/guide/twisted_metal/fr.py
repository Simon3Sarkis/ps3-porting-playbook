# The guide in French: every piece of text of en.py and its translation (make_guide.py says how)
NAME = 'Twisted Metal'
LANGUAGE = 'French'
TITLE = 'Twisted Metal sur votre PC : installation et premier démarrage'
HEAD = 'Installation et premier démarrage'
SKETCH = 'un dessin, pas une photo'
MENU = dict(save='ENREGISTRER', defaults='RÉTABLIR PAR DÉFAUT', downloads='FICHIERS D\'UPSCALING', download='TÉLÉCHARGER', accept='ACCEPTER ET TÉLÉCHARGER', restart='REDÉMARRER', remove='SUPPRIMER', apply='APPLIQUER', beta='bêta', report='CRÉER UN RAPPORT')
TEXTS = {
    'HDR, and the colours':
        'Le HDR et les couleurs',
    'Sun, fire, sparks and lamps brighter than white. You need a display with HDR, and HDR has to be switched on **in Windows first**: Settings, System, Display, HDR.':
        "Soleil, feu, étincelles et lampes plus lumineux que le blanc. Il faut un écran HDR, et le HDR doit **d'abord être activé dans Windows** : Paramètres, Système, Affichage, HDR.",
    '**Brightest light:** raise it until the square in the middle can just no longer be seen.':
        "**Lumière maximale :** augmentez jusqu'à ce que le carré du milieu ne se voie tout juste plus.",
    '**Scene:** as bright as you like to look at. The menus and signs below it should not dazzle.':
        "**Scène :** la luminosité qui vous plaît. Les menus et l'affichage, en dessous, ne doivent pas éblouir.",
    '**Light above white,** three looks. Faithful: close to the console. Medium: fire glows, sparks and lamps shine. Strong: as much light as the display has.':
        "**Au-delà du blanc,** trois rendus. Fidèle : proche de la console. Moyen : le feu rougeoie, étincelles et lampes brillent. Fort : toute la lumière de l'écran.",
    '**Where it is:** PC SETTINGS, DISPLAY. Switch **HDR** on, then open **HDR CALIBRATION** below it. In the pause menu of a match the game stands beside the window. At the end press {menu:apply}.':
        "**Où le trouver :** PARAMÈTRES PC, AFFICHAGE. Activez **HDR**, puis ouvrez **ÉTALONNAGE HDR** juste en dessous. Dans le menu pause d'un match, le jeu se voit à côté de la fenêtre. À la fin, appuyez sur {menu:apply}.",
    '**The page COLOUR** works without HDR too: exposure, contrast, highlights, shadows, saturation, temperature, gamma and black level. You see each change at once.':
        '**La page COULEUR** marche aussi sans HDR : exposition, contraste, hautes lumières, ombres, saturation, température, gamma et niveau du noir. Chaque changement se voit aussitôt.',
    '**The row HDR is grey?** Then HDR is switched off in Windows, or the display has none. The line at the bottom says which.':
        "**La ligne HDR est grise ?** Le HDR est désactivé dans Windows, ou l'écran n'en a pas. La ligne du bas dit lequel des deux.",
    'The photo mode':
        'Le mode photo',
    'The match stands still, and a free camera flies over the whole map. Afterwards the game goes on exactly where it stood, and your settings stay as they are.':
        "Le match est figé, et une caméra libre survole toute la carte. Ensuite, le jeu reprend exactement où il s'était arrêté, et vos réglages ne changent pas.",
    'Four pages: camera, colours, what is in the scene, and the frame.':
        'Quatre pages : la caméra, les couleurs, ce que montre la scène, et le cadre.',
    'The keys, or the buttons of your controller.':
        'Les touches, ou les boutons de votre manette.',
    '**Open it** in a match: [[F3]], or the pause menu, tab **PHOTO MODE**. In the pause menu Select or the touchpad does it too.':
        "**L'ouvrir** pendant un match : [[F3]], ou l'onglet **MODE PHOTO** du menu pause. Dans le menu pause, Select ou le pavé tactile l'ouvre aussi.",
    '**Your pictures** are in your Windows folder Pictures, in the folder `Twisted Metal`. They can be two or four times as wide and as high as the screen. The panel, the lines and the signs of the game are not in them.':
        "**Vos photos** sont dans le dossier Images de Windows, dossier `Twisted Metal`. Elles peuvent être deux ou quatre fois plus larges et plus hautes que l'écran. Le panneau, les lignes et l'affichage du jeu n'y figurent pas.",
    'It does not work in split screen or while a film is shown.':
        'Il ne marche ni en écran partagé, ni pendant une vidéo.',
    'Skipping, and the trophies':
        'Passer les vidéos, et les trophées',
    'Skip a logo at the start':
        'Passer un logo au démarrage',
    'Press any button.':
        "Appuyez sur n'importe quel bouton.",
    'Skip a film':
        'Passer une vidéo',
    'Hold any button for one second. A sign in the picture shows how far it is.':
        "Maintenez n'importe quel bouton pendant une seconde. Un signe à l'image montre où cela en est.",
    'No logos and no film at the start':
        'Ni logos ni vidéo au démarrage',
    'PC SETTINGS, SYSTEM, **SKIP INTRO**: the game starts in the main menu.':
        "PARAMÈTRES PC, SYSTÈME, **PASSER L'INTRODUCTION** : le jeu démarre dans le menu principal.",
    'Where are the trophies?':
        'Où sont les trophées ?',
    'PC SETTINGS, **TROPHIES** shows all 40, what they ask for, and when you earned them. If you bring a saved game over from RPCS3, its trophies come along.':
        "PARAMÈTRES PC, **TROPHÉES** montre les 40, ce qu'ils demandent et quand vous les avez gagnés. Si vous reprenez une sauvegarde de RPCS3, ses trophées viennent avec.",
    'Can I earn all of them?':
        'Peut-on tous les gagner ?',
    "27 of the 40. Twelve need games over the network, and Sony's servers for them are gone. The platinum needs all the others, so it cannot be earned either.":
        "27 sur 40. Douze demandent des parties en réseau, et les serveurs de Sony n'existent plus. Le platine demande tous les autres : lui non plus ne peut pas être gagné.",
    '**DualSense:** ADAPTIVE TRIGGERS lets you feel weapons, gas and brake in the triggers, together with the vibration. **Xbox One and newer:** TRIGGER VIBRATION lets the triggers shake along. Both are off until you switch them on.':
        '**DualSense :** GÂCHETTES ADAPTATIVES fait sentir armes, gaz et frein dans les gâchettes, avec les vibrations. **Xbox One et plus récentes :** VIBRATION DES GÂCHETTES les fait vibrer aussi. Les deux sont désactivées au départ.',
    'DLSS PRESET':
        'PRÉRÉGLAGE DLSS',
    "on the page GRAPHICS chooses which of NVIDIA's models makes the picture. Default is NVIDIA's own choice. If the NVIDIA App forces a preset, that one counts, and the menu says so.":
        "à la page GRAPHISMES choisit quel modèle de NVIDIA fait l'image. Par défaut, c'est le choix de NVIDIA. Si la NVIDIA App impose un préréglage, c'est lui qui compte, et le menu le dit.",
    '**APPLY** appears as soon as something is changed: at the end of the page, and with its button in the last line.':
        '**APPLIQUER** apparaît dès que quelque chose a changé : à la fin de la page, et avec sa touche à la dernière ligne.',
    'Only when you press a button that says so: "Get what is missing", or a download in the menu of the game. It sends nothing about you. With DLSS installed, NVIDIA\'s own software may fetch newer DLSS files by itself.':
        "Seulement quand vous appuyez sur un bouton qui le dit : « Get what is missing », ou un téléchargement dans le menu du jeu. Il n'envoie rien sur vous. Avec DLSS, les logiciels de NVIDIA peuvent en chercher eux-mêmes une version plus récente.",
    'This port is free software under the GPL, version 3. The icon is by LittleMissGhostess, from SteamGridDB. It shows artwork of the game, which belongs to Sony Interactive Entertainment. RPCS3 is made by its own team and is not part of this program. All licences: `bin\\licenses\\READ-ME-FIRST.txt`.':
        "Ce portage est libre (GPL 3). L'icône est de LittleMissGhostess, sur SteamGridDB. Elle montre une image du jeu, qui appartient à Sony Interactive Entertainment. RPCS3 est fait par sa propre équipe et ne fait pas partie de ce programme. Toutes les licences : `bin\\licenses\\READ-ME-FIRST.txt`.",
    'Delete the folder of the game and the shortcuts. Your saved games are in it (`data\\user`): copy that folder first if you want to keep them. There is nothing else: no entries in Windows, no services.':
        "Supprimez le dossier du jeu et les raccourcis. Vos sauvegardes sont dedans (`data\\user`) : copiez d'abord ce dossier si vous voulez les garder. Il n'y a rien d'autre : ni entrées dans Windows, ni services.",
    '**Three things are only in the game:** the downloads for upscaling, changing the buttons of the controller, and setting up a controller that the game does not know.':
        "**Trois choses ne se font que dans le jeu :** les téléchargements pour l'upscaling, le changement des boutons de la manette, et le réglage d'une manette que le jeu ne connaît pas.",
    'This one, `Twisted Metal.exe`. The one with **Configuration** in its name is for the settings, later.':
        'Celui-ci, `Twisted Metal.exe`. Celui qui a **Configuration** dans son nom sert aux réglages, plus tard.',
    'Upscaling: what you can download':
        "L'upscaling : ce que vous pouvez télécharger",
    'Reports are welcome, above all from Radeon and Intel cards.':
        'Les rapports sont bienvenus, surtout des cartes Radeon et Intel.',
    "In the game FSR 3 was tried on an NVIDIA card; its upscaling step alone was also tried on the Steam Deck's AMD chip. Nobody has tried it on a desktop Radeon or an Intel card yet. If you have a Radeon, please try FSR 4 too: nobody has. Then PC SETTINGS, SYSTEM, {menu:report}, whether it went well or not. The report is a file on your PC; nothing is sent by itself.":
        "Dans le jeu, FSR 3 a été essayé sur une carte NVIDIA ; son étape d'upscaling seule l'a aussi été sur la puce AMD du Steam Deck. Personne ne l'a encore essayé sur une Radeon de bureau ni sur une carte Intel. Si vous avez une Radeon, essayez aussi FSR 4 : personne ne l'a fait. Puis PARAMÈTRES PC, SYSTÈME, {menu:report}, que cela ait marché ou non. Le rapport est un fichier sur votre PC ; rien n'est envoyé tout seul.",
    "If you install DLSS, NVIDIA's own software (driver, NVIDIA App) may still bring newer DLSS files by itself: its licence allows that, and the game neither asks for it nor can prevent it.":
        "Si vous installez DLSS, les logiciels de NVIDIA (pilote, NVIDIA App) peuvent encore apporter d'eux-mêmes des fichiers DLSS plus récents : sa licence le permet, et le jeu ne le demande pas et ne peut pas l'empêcher.",
    'In the main menu or in the pause menu choose **OPTIONS**, then **PC SETTINGS**. What you change is seen at once, but it is only kept when you say so.':
        'Dans le menu principal ou le menu pause, choisissez **OPTIONS**, puis **PARAMÈTRES PC**. Vos changements se voient tout de suite, mais ils ne sont gardés que si vous le dites.',
    '**No picture, or a wrong one, after you changed a setting?** Close the game, start **Twisted Metal Configuration**, choose **{menu:defaults}** and **{menu:save}**. Your saved games and downloaded upscalers stay.':
        "**Pas d'image, ou une image fausse, après un changement de réglage ?** Fermez le jeu, lancez **Twisted Metal Configuration**, choisissez **{menu:defaults}**, puis **{menu:save}**. Vos sauvegardes et les upscalers téléchargés restent.",
    'Settings without the game':
        'Les réglages sans le jeu',
    '**Twisted Metal Configuration** has the same PC settings, in a window of its own. It helps when a setting has made the picture wrong.':
        "**Twisted Metal Configuration** contient les mêmes paramètres PC, dans sa propre fenêtre. Il aide quand un réglage a rendu l'image fausse.",
    '**Where it is:** in the Start menu, or beside `Twisted Metal.exe` in the folder of the game.':
        '**Où le trouver :** dans le menu Démarrer, ou à côté de `Twisted Metal.exe` dans le dossier du jeu.',
    '**{menu:save}** keeps what you have changed.':
        '**{menu:save}** garde vos changements.',
    '**{menu:defaults}** puts everything back to what suits your PC, keys and buttons too. It asks first, and nothing is written before you save. Your saved games stay.':
        "**{menu:defaults}** remet tout ce qui convient à votre PC, les touches et les boutons aussi. Il demande d'abord, et rien n'est écrit avant d'enregistrer. Vos sauvegardes restent.",
    '**Close the game first.** While it runs, nothing is saved from here.':
        "**Fermez d'abord le jeu.** Tant qu'il tourne, rien n'est enregistré d'ici.",
    'Every graphics card. It is built in and works at once.':
        'Toutes les cartes graphiques. Il est déjà intégré.',
    'GeForce RTX cards. Download: 63 MB.':
        'Cartes GeForce RTX. À télécharger : 63 Mo.',
    'Radeon RX 6000 and newer. Download: 36 MB.':
        'Radeon RX 6000 et plus récentes. À télécharger : 36 Mo.',
    'Most cards, best on Intel Arc. Download: 78 MB.':
        'La plupart des cartes, idéal sur Intel Arc. À télécharger : 78 Mo.',
    "Take only what you want, on the page GRAPHICS under {menu:downloads}. {menu:download} shows you the licence of the maker first. {menu:accept} gets the files from the maker's page on GitHub; you can play on meanwhile. Then press {menu:restart}, choose it under UPSCALING and press {menu:apply}. {menu:remove} takes the files away again.":
        "Ne prenez que ce que vous voulez, sur la page GRAPHISMES sous {menu:downloads}. {menu:download} vous montre d'abord la licence du fabricant. {menu:accept} va chercher les fichiers sur la page du fabricant sur GitHub ; vous pouvez continuer à jouer. Appuyez ensuite sur {menu:restart}, choisissez-le sous UPSCALING et appuyez sur {menu:apply}. {menu:remove} enlève les fichiers.",
    'FSR 4 ({menu:beta})':
        'FSR 4 ({menu:beta})',
    'DLSS, FSR 4 and XeSS are not in the download of this game.':
        'DLSS, FSR 4 et XeSS ne sont pas dans le téléchargement de ce jeu.',
    'A processor with AVX2 (Intel from 2013, AMD from 2015), 8 GB of memory, a graphics card with Vulkan 1.3, and free space: 16 GB if your copy of the game is an .iso, 2 to 4 GB if it is a folder.':
        "Un processeur avec AVX2 (Intel dès 2013, AMD dès 2015), 8 Go de mémoire, une carte graphique avec Vulkan 1.3 et de l'espace libre : 16 Go si votre copie du jeu est un .iso, 2 à 4 Go si c'est un dossier.",
    'Choose **Extract All...**':
        'Choisissez **Extraire tout...** (Extract All)',
    'On Windows 11 the first menu looks a little different, but **Extract All** is in it too.':
        "Sous Windows 11, le premier menu est un peu différent, mais **Extraire tout** s'y trouve aussi.",
    'Your Windows may hide the endings of the names, such as .zip and .exe. The files are the same.':
        'Votre Windows cache peut-être la fin des noms, comme .zip et .exe. Les fichiers sont les mêmes.',
    '... and choose where':
        '... et choisir où',
    'Windows asks for a folder. You can leave it as it is.':
        'Windows demande un dossier. Vous pouvez laisser ce qui est écrit.',
    'Where the new folder will be. Any place will do.':
        "L'endroit du nouveau dossier. N'importe lequel convient.",
    'Press **Extract**.':
        'Appuyez sur **Extraire** (Extract).',
    'A new folder appears. In it is the program, together with its files. **Leave them together.**':
        'Un nouveau dossier apparaît. Il contient le programme et ses fichiers. **Laissez-les ensemble.**',
    'Windows makes a folder inside a folder. That is fine.':
        "Windows crée un dossier dans un dossier. C'est normal.",
    'The unpacked download.':
        'Le téléchargement décompressé.',
    'Update 1.06: a folder with the five .pkg files.':
        'Mise à jour 1.06 : un dossier avec les cinq fichiers .pkg.',
    'The PS3 system software.':
        'Le logiciel système de la PS3.',
    'RPCS3, as it was downloaded.':
        'RPCS3, tel que téléchargé.',
    'Your copy of the game.':
        'Votre copie du jeu.',
    'The same with folders:':
        'La même chose avec des dossiers :',
    'your game is a folder, the one that has PS3_GAME in it. RPCS3 is a folder too, the one with rpcs3.exe.':
        'votre jeu est un dossier, celui qui contient PS3_GAME. RPCS3 est aussi un dossier, celui de rpcs3.exe.',
    '**You use RPCS3 already?** If the system software and the update are installed in it, they are found there. Nothing in your RPCS3 is changed.':
        "**Vous utilisez déjà RPCS3 ?** Si le logiciel système et la mise à jour y sont installés, ils sont trouvés là. Rien n'est modifié dans votre RPCS3.",
    'The program. It has the icon with the flames.':
        'Le programme. Son icône montre des flammes.',
    'Windows may show a blue window like this one. Click':
        'Windows peut afficher une fenêtre bleue comme celle-ci. Cliquez sur',
    ', then':
        ', puis sur',
    'Why?':
        'Pourquoi ?',
    'Windows knows programs by a paid signature or by how many people have used them. This is a free fan project: it has no signature, and it is new. So Windows cannot say whether it is good or bad.':
        "Windows reconnaît un programme à sa signature payante ou au nombre de ses utilisateurs. Ce projet de fans est gratuit : il n'a pas de signature, et il est nouveau. Windows ne peut donc pas dire s'il est bon ou mauvais.",
    "Only go on when you have this download from the project's own page.":
        'Ne continuez que si ce téléchargement vient de la page du projet.',
    'If somebody sent it to you or you found it elsewhere, do not run it. The program needs no administrator rights.':
        "Si quelqu'un vous l'a envoyé ou si vous l'avez trouvé ailleurs, ne le lancez pas. Le programme n'a pas besoin des droits d'administrateur.",
    'More pictures a second: upscaling':
        "Plus d'images par seconde : l'upscaling",
    'PC SETTINGS, GRAPHICS, **UPSCALING**: the scene is drawn smaller and made large again out of several pictures. That gives more pictures a second and smooth edges. Off is the original.':
        "PARAMÈTRES PC, GRAPHISMES, **UPSCALING** : la scène est calculée plus petite, puis agrandie à partir de plusieurs images. Cela donne plus d'images par seconde et des contours lisses. L'original est « Non ».",
    'FSR 3':
        'FSR 3',
    'DLSS':
        'DLSS',
    'FSR 4':
        'FSR 4',
    'XeSS':
        'XeSS',
    'UPSCALING QUALITY':
        "QUALITÉ D'UPSCALING",
    'says how much smaller the scene is drawn: Native AA (DLSS: DLAA) not at all, only the edges get smoother; then Quality, Balanced, Performance and Ultra Performance, each faster and less fine than the one before. XeSS has two more steps. The size stands beside each step.':
        'dit à quelle taille la scène est calculée : AA natif (DLSS : DLAA) garde la taille normale, seuls les contours sont lissés ; puis Qualité, Équilibré, Performances et Ultra performances, chacun plus rapide et moins fin que le précédent. XeSS a deux niveaux de plus. La taille est écrite à côté.',
    'While upscaling is on,':
        "Tant que l'upscaling est activé,",
    'Internal resolution':
        'Résolution interne',
    'and':
        'et',
    'Anti-aliasing':
        'Anticrénelage',
    'are grey: it does both. It needs "Effects on the graphics card" to be on.':
        'sont gris : il fait les deux. Il faut que « Effets par carte graphique » soit activé.',
    'Needs 15.9 GB, 5.0 GB free on C:':
        'Needs 15.9 GB, 5.0 GB free on C:',
    'The main menu. **OPTIONS** leads to the settings of the game and to **PC SETTINGS**.':
        'Le menu principal. **OPTIONS** mène aux réglages du jeu et aux **PARAMÈTRES PC**.',
    'What you need':
        "Ce qu'il vous faut",
    'Four things and one that is optional. The setup recognises all of them by itself, whatever their names are.':
        'Quatre choses, plus une facultative. Le programme les reconnaît toutes lui-même, quel que soit leur nom.',
    'needed':
        'nécessaire',
    'This download':
        'Ce téléchargement',
    'The zip file with the program in it. No game is inside: the PC version is made on your PC, from your copy.':
        'Le fichier zip avec le programme. Il ne contient pas le jeu : la version PC est fabriquée sur votre PC, à partir de votre copie.',
    'Your own copy of the game':
        'Votre propre copie du jeu',
    'Twisted Metal (2012) for PlayStation 3, the disc for the USA with the number BCUS98106. Decrypted: an':
        'Twisted Metal (2012) pour PlayStation 3, le disque américain portant le numéro BCUS98106. Déchiffré : un fichier',
    '.iso':
        '.iso',
    'file, or a':
        ', ou un',
    'folder':
        'dossier',
    'with PS3_GAME in it. This guide does not say where to download games.':
        'contenant PS3_GAME. Ce guide ne dit pas où télécharger des jeux.',
    'RPCS3':
        'RPCS3',
    'A free program from':
        'Un programme gratuit, sur',
    'rpcs3.net':
        'rpcs3.net',
    ". The game's program on your disc is encrypted; RPCS3 decrypts it on your PC, once. The file as you download it (.7z) is enough. You do not have to open it.":
        ". Le programme du jeu est chiffré sur votre disque ; RPCS3 le déchiffre sur votre PC, une seule fois. Le fichier tel que vous le téléchargez (.7z) suffit. Vous n'avez pas à l'ouvrir.",
    'PS3 system software':
        'Logiciel système de la PS3',
    'A free file from Sony: on':
        'Un fichier gratuit de Sony : sur',
    'playstation.com':
        'playstation.com',
    ', look for "PS3 system software update". It is called':
        ", cherchez « logiciel système PS3 ». Il s'appelle",
    'PS3UPDAT.PUP':
        'PS3UPDAT.PUP',
    '. If your RPCS3 has it installed already, you do not need the file.':
        ". S'il est déjà installé dans votre RPCS3, ce fichier est inutile.",
    'optional':
        'facultatif',
    'Update 1.06':
        'Mise à jour 1.06',
    "Sony's last update of the game: five files that end in .pkg, or installed in your RPCS3. Recommended, but the game works without it, and you can add it later.":
        "La dernière mise à jour du jeu par Sony : cinq fichiers .pkg, ou installée dans votre RPCS3. Recommandée, mais le jeu fonctionne sans elle, et vous pouvez l'ajouter plus tard.",
    'your PC':
        'votre PC',
    'Windows 10 or 11, 64 bit':
        'Windows 10 ou 11, 64 bits',
    'A processor with AVX2 (Intel from 2013, AMD from 2015), 8 GB of memory, a graphics card with Vulkan 1.3, and 17 GB of free space (4 GB if your copy of the game is a folder).':
        "Un processeur avec AVX2 (Intel dès 2013, AMD dès 2015), 8 Go de mémoire, une carte graphique avec Vulkan 1.3 et 17 Go d'espace libre (4 Go si votre copie du jeu est un dossier).",
    'You do not have RPCS3, the system software or the update?':
        "Vous n'avez pas RPCS3, le logiciel système ou la mise à jour ?",
    'The setup can get these three for you':
        'Le programme peut aller les chercher pour vous',
    ', from their makers, when you press a button. See the page "Something is missing". Only the game you must have yourself.':
        ', chez leurs auteurs, quand vous appuyez sur un bouton. Voir la page « Il manque quelque chose ». Seul le jeu doit venir de vous.',
    'Unpack the download':
        'Décompresser le téléchargement',
    'Windows shows you what is inside a zip file without unpacking it. The program does not work from there, so unpack it first.':
        "Windows montre le contenu d'un fichier zip sans le décompresser. Le programme ne fonctionne pas depuis là : décompressez-le d'abord.",
    'C: &rsaquo; Games &rsaquo; My game':
        'C: &rsaquo; Games &rsaquo; My game',
    'TwistedMetal-1.0.0-windows-x64.zip':
        'TwistedMetal-1.0.0-windows-x64.zip',
    'Open':
        'Ouvrir',
    'Extract All...':
        'Extraire tout...',
    'Copy':
        'Copier',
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
        'Cliquez sur le fichier zip avec le bouton **droit** de la souris.',
    'Choose **Extract All**, then Extract.':
        'Choisissez **Extraire tout**, puis Extraire.',
    'A new folder appears. In it is the program, together with its files. Leave them together.':
        'Un nouveau dossier apparaît. Il contient le programme et ses fichiers. Laissez-les ensemble.',
    '"Extract All" makes a folder inside a folder. That is fine.':
        "« Extraire tout » crée un dossier dans un dossier. C'est normal.",
    'Put everything into one folder':
        'Tout mettre dans un seul dossier',
    'Any folder will do. The order and the names do not matter, and folders inside it are fine too.':
        "N'importe quel dossier convient. L'ordre et les noms n'ont pas d'importance, et les sous-dossiers sont permis.",
    '&nbsp;the unpacked download':
        '&nbsp;le téléchargement décompressé',
    'Twisted Metal (USA).iso':
        'Twisted Metal (USA).iso',
    '&nbsp;your copy of the game':
        '&nbsp;votre copie du jeu',
    'rpcs3-v0.0.44-win64.7z':
        'rpcs3-v0.0.44-win64.7z',
    '&nbsp;as it was downloaded':
        '&nbsp;tel que téléchargé',
    '&nbsp;the PS3 system software':
        '&nbsp;le logiciel système de la PS3',
    'Update':
        'Update',
    '&nbsp;with the five .pkg files':
        '&nbsp;avec les cinq fichiers .pkg',
    '**Your game is a folder?** Then put the whole folder here instead of the .iso, the one that has `PS3_GAME` in it.':
        '**Votre jeu est un dossier ?** Mettez alors ici, à la place du .iso, le dossier entier qui contient `PS3_GAME`.',
    '**You use RPCS3 already?** Then you can put its folder here, the one with `rpcs3.exe`. If the system software and the update are installed in it, they are found there. Nothing in your RPCS3 is changed.':
        "**Vous utilisez déjà RPCS3 ?** Vous pouvez mettre son dossier ici, celui de `rpcs3.exe`. Si le logiciel système et la mise à jour y sont installés, ils sont trouvés là. Rien n'est modifié dans votre RPCS3.",
    '**Something is missing?** Go on anyway. The next steps show what can be done.':
        '**Il manque quelque chose ?** Continuez quand même. La suite montre quoi faire.',
    'the same with folders':
        'la même chose avec des dossiers',
    'Twisted Metal':
        'Twisted Metal',
    '&nbsp;with PS3_GAME in it':
        '&nbsp;avec PS3_GAME dedans',
    '&nbsp;with rpcs3.exe':
        '&nbsp;avec rpcs3.exe',
    'Start the program':
        'Lancer le programme',
    'Open the unpacked folder and double click `Twisted Metal.exe`.':
        'Ouvrez le dossier décompressé et double-cliquez sur `Twisted Metal.exe`.',
    'Windows protected your PC':
        'Windows a protégé votre ordinateur',
    'Microsoft Defender SmartScreen prevented an unrecognized app from starting. Running this app might put your PC at risk.':
        "Microsoft Defender SmartScreen a empêché le démarrage d'une application non reconnue. L'exécution de cette application peut mettre votre ordinateur en danger.",
    'More info':
        'Informations complémentaires',
    'Run anyway':
        'Exécuter quand même',
    "Don't run":
        'Ne pas exécuter',
    'Windows may show a blue window like this. Click **More info**.':
        'Windows peut afficher une fenêtre bleue comme celle-ci. Cliquez sur **Informations complémentaires**.',
    'Then click **Run anyway**.':
        'Cliquez ensuite sur **Exécuter quand même**.',
    '**Why this window?** Windows knows programs by a paid signature or by how many people have used them. This is a free fan project: it has no signature, and it is new. So Windows cannot say whether it is good or bad.':
        "**Pourquoi cette fenêtre ?** Windows reconnaît un programme à sa signature payante ou au nombre de ses utilisateurs. Ce projet de fans est gratuit : il n'a pas de signature, et il est nouveau. Windows ne peut donc pas dire s'il est bon ou mauvais.",
    "**What is right to do?** Only go on when you have this download from the project's own page. If somebody sent it to you or you found it elsewhere, do not run it.":
        "**Que faire ?** Ne continuez que si ce téléchargement vient de la page du projet. Si quelqu'un vous l'a envoyé ou si vous l'avez trouvé ailleurs, ne le lancez pas.",
    'The program needs no administrator rights. If Windows asks for them, something is not as it should be.':
        "Le programme n'a pas besoin des droits d'administrateur. Si Windows les demande, quelque chose n'est pas normal.",
    'Look at the list':
        'Regarder la liste',
    'The program looks through the folder by itself, for some seconds. Then it shows what it has found.':
        "Le programme parcourt lui-même le dossier pendant quelques secondes, puis il montre ce qu'il a trouvé. Sa fenêtre est en anglais.",
    'The folder that was looked through.':
        'Le dossier parcouru.',
    '**Green:** found, and right. The line below says what it is and where.':
        "**Vert :** trouvé et correct. La ligne en dessous dit ce que c'est et où.",
    '**Optional.** Without the update there is a grey sign here instead. That is no problem.':
        "**Facultatif (optional).** Sans la mise à jour, il y a ici un signe gris. Ce n'est pas un problème.",
    '**Change...** if you want another file than the one that was found. Hardly ever needed.':
        '**Change...** pour prendre un autre fichier que celui qui a été trouvé. Rarement utile.',
    '**Options...** if the game is to go to another place, or without shortcuts.':
        '**Options...** pour installer le jeu ailleurs, ou sans raccourcis.',
    'All needed lines are green? Press **INSTALL**.':
        'Toutes les lignes nécessaires sont vertes ? Appuyez sur **INSTALL**.',
    'You have put something into the folder just now? Press **Look again**. Your things are in another place? **Other folder...**, or drop the folder on the window.':
        "Vous venez d'ajouter un fichier ? Appuyez sur **Look again** (chercher encore). Vos fichiers sont ailleurs ? **Other folder...** (autre dossier), ou déposez le dossier sur la fenêtre.",
    'Something is missing':
        'Il manque quelque chose',
    'A red sign: this is needed and was not found. The line says what it is and where it comes from.':
        "Un signe rouge : c'est nécessaire et n'a pas été trouvé. La ligne dit ce que c'est et d'où cela vient.",
    '**Red:** needed, and not here.':
        '**Rouge :** nécessaire, et absent.',
    '**Grey:** optional. The game works without it.':
        '**Gris :** facultatif. Le jeu fonctionne sans.',
    '**Get what is missing** downloads it for you. It only starts when you press it.':
        '**Get what is missing** (obtenir ce qui manque) le télécharge pour vous, et seulement quand vous appuyez.',
    'What it gets, how large it is and from whom: RPCS3 from its makers, the rest from Sony.':
        "Ce qui est téléchargé, la taille et l'origine : RPCS3 chez ses auteurs, le reste chez Sony.",
    'You do not want the update? Switch it **off** here.':
        'Vous ne voulez pas la mise à jour ? Mettez ce bouton sur **Off**.',
    'When everything is there, the red signs turn green, and [[INSTALL]] can be pressed.':
        'Quand tout est là, les signes rouges deviennent verts et vous pouvez appuyer sur [[INSTALL]].',
    '**No internet on this PC?** Then get the files on another one, put them into the folder as they are and press **Look again**. The setup itself needs no internet.':
        "**Pas d'internet sur ce PC ?** Téléchargez les fichiers sur un autre, mettez-les tels quels dans le dossier et appuyez sur **Look again**. L'installation elle-même n'a pas besoin d'internet.",
    'Press INSTALL':
        'Appuyer sur INSTALL',
    "Now the PC version is made from your copy: files are copied, the game's program is translated and compiled for your PC.":
        'La version PC est maintenant fabriquée à partir de votre copie : les fichiers sont copiés, le programme du jeu est traduit et compilé pour votre PC.',
    'What is being done just now.':
        'Ce qui se fait en ce moment.',
    'How far it is, and how long it still takes.':
        "Où en est l'installation, et combien de temps il reste.",
    '**Cancel** stops it. Nothing is lost: next time it goes on from there.':
        "**Cancel** l'arrête. Rien n'est perdu : la prochaine fois, elle reprend là.",
    '**How long?** Usually 5 to 15 minutes, on an old PC up to half an hour. The PC is busy meanwhile.':
        "**Combien de temps ?** En général 5 à 15 minutes, jusqu'à une demi-heure sur un vieux PC. Le PC est occupé pendant ce temps.",
    '**Your own files are not changed**, neither the game nor RPCS3.':
        '**Vos propres fichiers ne sont pas modifiés**, ni le jeu ni RPCS3.',
    "If your virus scanner asks about a new file `tmx_code.dll`: that is the game's program, made on your PC a moment ago.":
        "Si votre antivirus s'interroge sur un nouveau fichier `tmx_code.dll` : c'est le programme du jeu, fabriqué à l'instant sur votre PC.",
    '**Keep your .iso or your game folder.** Repair needs it, and a game that was a folder is played from there. (Or switch that off under Options before you install.) What you have only downloaded for this may go: the .7z of RPCS3, PS3UPDAT.PUP and the .pkg files. **Never delete an RPCS3 folder that you use:** the saved games of all your games are in it.':
        "**Gardez votre .iso ou le dossier de votre jeu.** Repair en a besoin, et un jeu qui était un dossier est joué depuis là. (Cela se change sous Options avant l'installation.) Ce que vous n'avez téléchargé que pour cela peut partir : le .7z de RPCS3, PS3UPDAT.PUP et les fichiers .pkg. **Ne supprimez jamais un dossier RPCS3 que vous utilisez :** il contient les sauvegardes de tous vos jeux.",
    'Play':
        'Jouer',
    'When the installation is done, the game starts by itself. Next time, use the shortcut on the desktop or in the Start menu.':
        "Quand l'installation est finie, le jeu démarre tout seul. La prochaine fois, utilisez le raccourci sur le bureau ou dans le menu Démarrer.",
    'The first start chooses settings that suit your PC and your display. After an update of this program or a new graphics driver, the graphics are prepared once: about half a minute, on small PCs one to two minutes. With **Esc** you play at once, and the rest is made while you play.':
        'Le premier démarrage choisit des réglages adaptés à votre PC et à votre écran. Après une mise à jour de ce programme ou un nouveau pilote graphique, les graphismes sont préparés une fois : environ une demi-minute, une à deux minutes sur un petit PC. Avec **Échap**, vous jouez tout de suite et le reste se fait pendant que vous jouez.',
    'Controller':
        'Manette',
    'Plug it in or connect it by Bluetooth, at any time. The button pictures in the game follow it.':
        'Branchez-la ou connectez-la en Bluetooth, à tout moment. Les images des touches dans le jeu la suivent.',
    'Mouse':
        'Souris',
    'Move it and the pointer appears. Use the controller and the pointer goes away.':
        'Bougez-la et le pointeur apparaît. Utilisez la manette et il disparaît.',
    'Shows how many pictures a second your PC makes.':
        "Montre combien d'images par seconde votre PC affiche.",
    'Whole screen or window.':
        'Plein écran ou fenêtre.',
    'Alt':
        'Alt',
    'Enter':
        'Entrée',
    'does the same.':
        'fait la même chose.',
    'Ends the game. In a match it asks first.':
        "Quitte le jeu. En plein match, il demande d'abord.",
    'The settings, and APPLY':
        'Les paramètres, et APPLIQUER',
    'Left and right change a setting.':
        'Gauche et droite changent un réglage.',
    '**APPLY** appears as soon as something is changed. Choose it, or press the button that is shown in the last line.':
        '**APPLIQUER** apparaît dès que quelque chose a changé. Choisissez-le, ou appuyez sur la touche montrée à la dernière ligne.',
    '{pic:game_question.png}':
        '{pic:game_question.png}',
    'The game asks:':
        'Le jeu demande :',
    'Do you want to save the changes?':
        'Voulez-vous enregistrer les changements ?',
    'YES':
        'OUI',
    'keeps them.':
        'les garde.',
    'NO':
        'NON',
    'puts everything back as it was.':
        'remet tout comme avant.',
    'If you leave the page without APPLY, it asks the same.':
        'Si vous quittez la page sans APPLIQUER, il pose la même question.',
    'Controllers, keyboard and mouse':
        'Manettes, clavier et souris',
    'Controllers of PlayStation, Xbox and Nintendo and many others work by themselves. Everything else is under PC SETTINGS, CONTROLS.':
        "Les manettes PlayStation, Xbox, Nintendo et beaucoup d'autres fonctionnent toutes seules. Le reste se trouve sous PARAMÈTRES PC, COMMANDES.",
    '**Button pictures:** by themselves those of the controller you use. Here you can choose others.':
        "**Images des touches :** d'elles-mêmes, celles de la manette utilisée. Ici vous pouvez en choisir d'autres.",
    '**Vibration:** how strong.':
        '**Vibrations :** leur force.',
    '**Stick deadzone:** for a worn stick that steers although nobody touches it.':
        "**Zone morte des sticks :** pour un stick usé qui braque sans qu'on y touche.",
    'Further down on the same page: every button of the controller and every key can be changed, and a controller that the game does not know can be **set up**: it asks for one button after the other.':
        "Plus bas sur la même page : chaque bouton de la manette et chaque touche peuvent être changés, et une manette inconnue du jeu peut être **configurée** : il demande un bouton après l'autre.",
    'What you used last leads. A controller that is lost pauses the game.':
        'Ce que vous avez utilisé en dernier mène. Si la manette se déconnecte, le jeu se met en pause.',
    'Preparing the shaders again':
        'Refaire les shaders',
    'Shaders are small programs for your graphics card. They are prepared when the game is installed. If the picture has faults or stutters, for example after a change of the graphics card, have them made again.':
        "Les shaders sont de petits programmes pour votre carte graphique. Ils sont préparés à l'installation. Si l'image a des défauts ou saccade, par exemple après un changement de carte graphique, faites-les refaire.",
    'PC SETTINGS, SYSTEM, **PREPARE SHADERS AGAIN**.':
        'PARAMÈTRES PC, SYSTÈME, **REFAIRE LES SHADERS**.',
    'The game closes for it, shows how far it is, and starts again. Your saved games and settings stay.':
        'Le jeu se ferme pour cela, montre où il en est, puis redémarre. Vos sauvegardes et vos réglages restent.',
    'On the same page: **GAME VERSION** adds the update later, and **SETUP AGAIN** opens the window of the setup.':
        "Sur la même page : **VERSION DU JEU** ajoute la mise à jour plus tard, et **RELANCER L'INSTALLATION** rouvre la fenêtre d'installation.",
    'A new version of this program':
        'Une nouvelle version de ce programme',
    'Download it, unpack it, start it. It finds the installed version by itself. Your copy of the game, and an RPCS3 that you have chosen, should still be where they were.':
        'Téléchargez-la, décompressez-la, lancez-la. Elle trouve elle-même la version installée. Votre copie du jeu, et un RPCS3 que vous avez choisi, doivent être restés à leur place.',
    'It says which version is installed and which one it will be.':
        'Ici se lit la version installée et celle qui la remplace.',
    'Press **UPDATE**. Only what is new is made again.':
        'Appuyez sur **UPDATE**. Seul ce qui est nouveau est refait.',
    'Your saved games and settings stay as they are.':
        'Vos sauvegardes et vos réglages restent comme ils sont.',
    '**Close the game** before you do this.':
        '**Fermez le jeu** avant de le faire.',
    '**The update of the game itself** (1.06) is something else. You can add it at any time in the game: PC SETTINGS, SYSTEM, GAME VERSION.':
        "**La mise à jour du jeu lui-même** (1.06) est autre chose. Vous pouvez l'ajouter à tout moment dans le jeu : PARAMÈTRES PC, SYSTÈME, VERSION DU JEU.",
    'If you like to do it yourself: RPCS3':
        'Si vous préférez le faire vous-même : RPCS3',
    'You do not need this page: the setup does it by itself. It is for those who use RPCS3 anyway and want to have the system software and the update in it.':
        "Cette page n'est pas nécessaire : le programme fait tout cela lui-même. Elle est pour ceux qui utilisent RPCS3 de toute façon et veulent y avoir le logiciel système et la mise à jour.",
    'Unpack RPCS3 and start `rpcs3.exe`. Open the menu **File**.':
        'Décompressez RPCS3 et lancez `rpcs3.exe`. Ouvrez le menu **File** (Fichier).',
    'The system software: **Install Firmware**, then the file `PS3UPDAT.PUP`. It takes a minute or two.':
        'Le logiciel système : **Install Firmware**, puis le fichier `PS3UPDAT.PUP`. Cela prend une minute ou deux.',
    'The update (optional): **Install Packages/Raps/Edats**, then the five .pkg files, all at once.':
        'La mise à jour (facultative) : **Install Packages/Raps/Edats**, puis les cinq fichiers .pkg, tous à la fois.',
    'Then put the folder of RPCS3 into your one folder, or leave it where it is and choose it in the setup with **Change...** in the line RPCS3. The setup shows "Already installed in your RPCS3".':
        'Mettez ensuite le dossier de RPCS3 dans votre dossier unique, ou laissez-le où il est et choisissez-le avec **Change...** à la ligne RPCS3. La fenêtre affiche alors « Already installed in your RPCS3 ».',
    'When something fails':
        'Quand quelque chose ne va pas',
    'The window says what is wrong. Here is what the messages mean and what helps.':
        'La fenêtre dit ce qui ne va pas, en anglais. Voici ce que les messages veulent dire et ce qui aide.',
    'The line with the red sign has the message.':
        'Le message se trouve à la ligne du signe rouge.',
    '**This disc image is encrypted** You have a copy of the right disc, but nobody can read what is inside. The program that made the copy can usually save it decrypted too. This program cannot do that for you: it has no keys.':
        "**This disc image is encrypted : l'image du disque est chiffrée.** Vous avez une copie du bon disque, mais personne ne peut en lire le contenu. Le programme qui a fait la copie peut en général aussi l'enregistrer déchiffrée. Ce programme-ci ne peut pas le faire : il n'a pas de clés.",
    'Nothing in your files was changed. Put the right copy into the folder and press **Look again**.':
        "Rien n'a été modifié dans vos fichiers. Mettez la bonne copie dans le dossier et appuyez sur **Look again**.",
    'What the messages mean':
        'Ce que veulent dire les messages',
    'Twisted Metal was not found here.':
        'Twisted Metal was not found here.',
    'Is your copy in this folder? A game in a zip, rar or 7z file has to be unpacked first. Then press **Look again**.':
        "Le jeu n'a pas été trouvé. Votre copie est-elle dans ce dossier ? Un jeu dans un fichier zip, rar ou 7z doit d'abord être décompressé. Puis **Look again**.",
    'This is another edition of Twisted Metal: BCES...':
        'This is another edition of Twisted Metal: BCES...',
    'Only the disc for the USA works, BCUS98106. Discs of other regions and the download version have another program inside.':
        "C'est une autre édition. Seul le disque américain convient, BCUS98106. Les disques d'autres régions et la version téléchargeable contiennent un autre programme.",
    'The disc image ends too early: it is not complete.':
        'The disc image ends too early: it is not complete.',
    'The file was not copied or downloaded to its end. Copy your disc again.':
        "L'image du disque est incomplète. Refaites la copie de votre disque.",
    '... is missing: the copy is damaged or not complete.':
        '... is missing: the copy is damaged or not complete.',
    'A file of the game is not there. Copy the disc again.':
        'Il manque un fichier du jeu. Refaites la copie du disque.',
    'RPCS3 was not found. / PS3UPDAT.PUP was not found.':
        'RPCS3 was not found. / PS3UPDAT.PUP was not found.',
    'Press **Get what is missing**, or put the file into the folder and press **Look again**.':
        'Pas trouvé. Appuyez sur **Get what is missing**, ou mettez le fichier dans le dossier et appuyez sur **Look again**.',
    '... is not complete: 15 MB of 35 MB are there.':
        '... is not complete: 15 MB of 35 MB are there.',
    'A download that broke off. Delete the file and get it again.':
        'Un téléchargement interrompu. Supprimez le fichier et téléchargez-le encore une fois.',
    'The update is not complete: 1.04 is missing.':
        'The update is not complete: 1.04 is missing.',
    'All five packages belong together: 1.01, 1.02, 1.04, 1.05 and 1.06. You can also go on without the update.':
        'La mise à jour est incomplète. Les cinq fichiers vont ensemble : 1.01, 1.02, 1.04, 1.05 et 1.06. Vous pouvez aussi continuer sans elle.',
    '... is not on this PC, only in the cloud.':
        '... is not on this PC, only in the cloud.',
    'Your folder is in OneDrive. Click on the file with the right mouse button: **Always keep on this device**. Or use a folder outside of OneDrive, like C:\\Games.':
        'Votre dossier est dans OneDrive. Clic droit sur le fichier : **Toujours conserver sur cet appareil**. Ou prenez un dossier hors de OneDrive, comme C:\\Games.',
    'Needs 17 GB, 5 GB free on C:':
        'Needs 17 GB, 5 GB free on C:',
    '**Options...**, **Change...**, and choose a folder on a drive with more room.':
        'Pas assez de place. **Options...**, **Change...**, et choisissez un dossier sur un disque plus libre.',
    'The program lies here alone, without the files that belong to it.':
        'The program lies here alone, without the files that belong to it.',
    'It was started from inside the zip file. Go back to step 1.':
        "Le programme a été lancé depuis le fichier zip. Retournez à l'étape 1.",
    '... could not be downloaded.':
        '... could not be downloaded.',
    'The line says why. Press the button again: it goes on where it was. Or get the file yourself.':
        'Téléchargement impossible ; la ligne dit pourquoi. Appuyez encore une fois : il reprend où il en était. Ou téléchargez le fichier vous-même.',
    "This PC's processor is too old":
        "This PC's processor is too old",
    'The game needs AVX2: Intel from 2013, AMD from 2015. There is no way around that.':
        "Processeur trop ancien. Le jeu a besoin d'AVX2 : Intel dès 2013, AMD dès 2015. Il n'y a pas d'autre moyen.",
    'The compiled game code cannot be loaded.':
        'The compiled game code cannot be loaded.',
    'Your virus scanner has probably taken `tmx_code.dll` away. Allow the folder of the game there and start again.':
        'Votre antivirus a sans doute retiré `tmx_code.dll`. Autorisez-y le dossier du jeu et relancez.',
    'When the game does not start or stops':
        "Quand le jeu ne démarre pas ou s'arrête",
    'The game looks at its files and tells you what is wrong. **Repair** makes damaged files new, from your own copy.':
        'Le jeu contrôle ses fichiers et dit ce qui ne va pas. **Repair** (réparer) refait les fichiers abîmés à partir de votre copie.',
    '**Repair** looks at every file. That takes some minutes; saved games and settings stay.':
        '**Repair** regarde chaque fichier. Cela prend quelques minutes ; sauvegardes et réglages restent.',
    '**Choose the files again** opens the setup, if your copy lies somewhere else now.':
        "**Choose the files again** rouvre l'installation, si votre copie se trouve ailleurs maintenant.",
    '**"The game had to stop"** and the files are all right? Start it once more. If it happens again, install the newest driver of your graphics card.':
        "**« The game had to stop »** (le jeu a dû s'arrêter) alors que les fichiers sont bons ? Relancez-le. Si cela recommence, installez le pilote le plus récent de votre carte graphique.",
    '**You want to tell somebody about a fault?** In the game: PC SETTINGS, SYSTEM, **SAVE A REPORT**. It writes one file, without your name and your folders, and sends nothing. Never pass on anything from the folder `data` itself: it contains the game.':
        "**Vous voulez signaler un défaut ?** Dans le jeu : PARAMÈTRES PC, SYSTÈME, **CRÉER UN RAPPORT**. Il écrit un seul fichier, sans votre nom ni vos dossiers, et n'envoie rien. Ne donnez jamais rien du dossier `data` lui-même : il contient le jeu.",
    'I have saved games in RPCS3.':
        "J'ai des sauvegardes dans RPCS3.",
    'At its first start the game asks whether you want to go on with one of them. It is copied; nothing in RPCS3 is changed. Later: PC SETTINGS, SYSTEM, SAVED GAMES FROM RPCS3.':
        "Au premier démarrage, le jeu demande si vous voulez continuer avec l'une d'elles. Elle est copiée ; rien n'est modifié dans RPCS3. Plus tard : PARAMÈTRES PC, SYSTÈME, SAUVEGARDES DE RPCS3.",
    'Good to know':
        'Bon à savoir',
    'Where is the game?':
        'Où est le jeu ?',
    'Normally in `%LOCALAPPDATA%\\Programs\\Twisted Metal`. Type that into the address line of a folder. The window of the setup shows the place.':
        "Dans `%LOCALAPPDATA%\\Programs\\Twisted Metal`. Tapez cela dans la barre d'adresse d'un dossier. La fenêtre d'installation montre l'endroit.",
    'Where are my saved games?':
        'Où sont mes sauvegardes ?',
    'In `data\\user` there. That is the folder to keep when you move to another PC.':
        "Là-bas dans `data\\user`. C'est le dossier à garder si vous changez de PC.",
    'How do I remove it?':
        'Comment le désinstaller ?',
    'Does it use the internet?':
        'Utilise-t-il internet ?',
    'Only when you press a button that says so: "Get what is missing", or a download in the menu of the game. It sends nothing about you.':
        "Seulement quand vous appuyez sur un bouton qui le dit : « Get what is missing », ou un téléchargement dans le menu du jeu. Il n'envoie rien sur vous.",
    'Can I give it to a friend?':
        'Puis-je le donner à un ami ?',
    'The download, yes. The installed game, no: it is made from your copy. Your friend needs a copy too.':
        'Le téléchargement, oui. Le jeu installé, non : il est fait à partir de votre copie. Votre ami a besoin de la sienne.',
    'Steam Deck':
        'Steam Deck',
    'A version for the Steam Deck comes as an add-on. It is made on your PC from the same copy and then copied to the Deck. It brings its own short guide.':
        'Une version pour le Steam Deck existe comme complément. Elle est fabriquée sur votre PC à partir de la même copie, puis copiée sur le Deck. Elle a son propre petit guide.',
    'RecompLauncher':
        'RecompLauncher',
    'If you use it: it can install and start this game too.':
        "Si vous l'utilisez : il peut aussi installer et lancer ce jeu.",
    'Who made what?':
        'Qui a fait quoi ?',
    'The icon is by LittleMissGhostess, from SteamGridDB. It shows artwork of the game, which belongs to Sony Interactive Entertainment. RPCS3 is made by its own team and is not part of this program. All licences: `bin\\licenses\\READ-ME-FIRST.txt`.':
        "L'icône est de LittleMissGhostess, sur SteamGridDB. Elle montre une image du jeu, qui appartient à Sony Interactive Entertainment. RPCS3 est fait par sa propre équipe et ne fait pas partie de ce programme. Toutes les licences : `bin\\licenses\\READ-ME-FIRST.txt`.",
    '**Have fun.** And if you find a mistake, in the game or in this guide, tell the people on the page where you got it.':
        "**Amusez-vous bien.** Et si vous trouvez une erreur, dans le jeu ou dans ce guide, dites-le sur la page où vous l'avez téléchargé.",
    'on your PC: installation and first start, step by step':
        'sur votre PC : installation et premier démarrage, pas à pas',
    'Version {version}. A fan project: it has nothing to do with Sony and is not approved by it. You need your own copy of the game. "Twisted Metal" and "PlayStation" are trademarks of Sony Interactive Entertainment.':
        'Version {version}. Un projet de fans, sans lien avec Sony et non approuvé par Sony. Il vous faut votre propre copie du jeu. « Twisted Metal » et « PlayStation » sont des marques de Sony Interactive Entertainment.',
}

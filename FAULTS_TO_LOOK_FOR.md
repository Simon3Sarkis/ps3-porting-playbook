# Faults that players found and our tests did not

Every one of these got past our automatic tests and was found by a person playing. Go through the list before every test version, and add your own.

| Look for | Why it slips through |
|---|---|
| Console button signs although a keyboard or another maker's controller is used | tests read the game's state, not its pictures |
| The mouse pointer lights a menu line it isn't on | pointer and "next line" steps were mixed |
| A pointer, colour or window that belongs to another game | screenshots don't show the pointer |
| No way to the desktop in the game's menu | a console game has none |
| A settings row that is locked by mistake or does nothing | the test saw the text, not whether it works |
| The frame rate falls after standing still or pausing for some seconds | the processor's sleeping cores; short runs never stand still |
| Hitches when something is seen, or an upscaler is used, for the first time | the test PC has every shader already |
| Opening a menu or journal the second time shows leftovers | tests open it once |
| Films with an echo, or too loud beside the game | two channel pairs, one of them late; nobody listened |
| Background or figure missing in the main menu, only a plain colour | "a picture came" counted as right |
| Water made of squares, triangles or boxes; waves that break off | value formats of small textures, border colours of textures |
| A coloured border around films | the border colour the game asks for |
| A figure changes colour for one moment | one frame in thousands |
| The player stands for seconds although a direction is held | tests press short and often |
| Too slow in one spot, looking in one direction | averages hide it; measure where the player complains |
| Another PC program's window or a message box pops up during tests | tests must be hidden and never open a box |
| People download the list of checksums and take it for the game | the maker knows which file is which |
| Another edition of the game is only "not found" | tests use the right copy or none |
| A deleted download is later reported as a missing file of the game | the test's folder holds nothing but the game |
| The game can be installed inside the player's own copy | nobody who built it would choose that folder |
| Keys and mouse buttons that stay down or do nothing now and then | buttons pressed by a test come in behind the part that loses them (1 of 200 between `GetRawInputBuffer` and `PeekMessage`) |
| The game stands still when a film ends and the next level begins | tests jump straight into a level |
| Fog, stairs or particles that move by pictures instead of time | the game's clock is right, so the test is satisfied |
| Settings changed in the pause menu of a level do nothing until it is loaded again | the test changes them before the level |
| The field of view leaves the weapon behind | the picture is wider, and that is all the test asks |
| Stereo for everybody although the game mixes 5.1 or 7.1 itself | the test has no loudspeakers |
| First settings that don't suit built-in graphics | the maker's PC is a strong one |
| The frame rate falls only with an upscaler on, in fights with many figures | every speed test ran without an upscaler. The port's own search for what moved compared each figure with every other one |
| Uneven pictures with vertical sync on, although the PC has time left | the tests ran without vertical sync, and the average looks perfect. Look at the slowest 1 %, with vertical sync on and off |
| Jumps are higher, or thrown things roll further, above 30 FPS | nobody measured them. Compare height, distance and time in the air at 30, 60, 120 and 240 with the console |
| An empty box or message of the port itself | the game sends a message without words with its automatic saves; the test only reads messages that have words |
| The setup waits for minutes, or seems to freeze, with an encrypted or damaged copy of the game | the test copy is always a good one. Try an encrypted one, one with a file missing and one cut short |
| The setup cannot install into the folder that was chosen: a colon or another forbidden sign out of the game's title | the test types the folder in, the player presses BROWSE |
| The Linux setup says that a part of itself is missing | some programs for archives cut long paths: no path in a package over 100 letters. The setup has to say it in plain words |
| The same disc from another region is refused although its programs are the same | the maker has only one region |
| A black picture at the start with a performance overlay switched on | the test PC has no overlay running |
| A package that holds the program of the version before | a failed build leaves the old file in place. The packing script looks for the version number inside every program |
| Something of the original game is taken for a fault, or a promise is made to cure it | look first at what the console game does at that very place, for example whether health comes back in the first mission |
| Dark fields with straight edges in the shadows, on AMD cards and the Steam Deck only | those cards keep a 24-bit depth in 32-bit floats, so the distance a shadow lookup compares is no longer held to 0..1. Switch that kind of depth on for an NVIDIA card in a test, and the fault shows there too |
| The player is thrown far away when running against walls or ledges, far above 30 FPS | the game pushes the player out of a wall and divides that push by the length of the picture, so it becomes speed. Log the farthest step of the player in one picture, at 30 and without a limit |
| The picture is far too bright as soon as a colour setting, HDR or the photo mode is on | tests ran with standard settings. Compare the average brightness with each of them on and off |
| An automatic test says "played, right", but it only saw a film or a menu | it looked for a stop and an empty picture. Look at the pictures yourself, and count the draws |

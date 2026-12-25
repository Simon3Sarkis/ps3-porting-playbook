# Controllers

Plug it in or pair it with Windows; nothing has to be chosen. Any controller can be plugged in and out at any time. Up to four people play at one PC.

**How far this is tested.** No real controller was at hand when this list was made (24 December 2026). So nothing below is marked "real".

- **pretended**: a made-up controller inside our own test program, with the numbers of the real one. From there on everything is the same as with a real one: who it is, every button, sticks, triggers, what goes back to it. What Windows, a cable or the radio do is not in it.
- **list**: only known from SDL 3.5.0 (the library that talks to the controllers) and from SDL_GameControllerDB of 17 December 2026 (874 entries for Windows).
- **real**: played with. Please tell us about yours.

## Families

| Controller | Connected by | Pictures in the game | Vibration | More | Tested |
|---|---|---|---|---|---|
| Xbox 360 | cable; wireless with Microsoft's receiver | Xbox | yes | | pretended |
| Xbox One, Elite, Series | cable, Microsoft's dongle, Bluetooth | Xbox | yes | the small motors in the triggers: only if Windows passes them on (1) | pretended |
| DualShock 3 | cable or Bluetooth, **needs a driver** (2) | PlayStation | yes | how hard a button is pressed; motion | pretended |
| DualShock 4, also with Sony's USB adapter | cable, Bluetooth | PlayStation | yes | light, motion, touch pad as Select | pretended |
| DualSense, DualSense Edge | cable, Bluetooth | PlayStation | yes | light, motion, adaptive triggers (an option, together with the vibration) | pretended |
| Switch Pro, Switch 2 Pro | cable, Bluetooth (Switch 2 Pro: cable) | Nintendo | yes | motion | pretended |
| Joy-Cons, both together | Bluetooth | Nintendo | yes | motion | pretended |
| One Joy-Con alone | Bluetooth | Nintendo | yes | has too few buttons for driving | list |
| 8BitDo, X mode (Xbox) | cable, dongle | Xbox | yes | | pretended |
| 8BitDo, D mode (Android/DirectInput) | cable, Bluetooth | Xbox | with newer 8BitDo models | | pretended |
| 8BitDo, S mode (Switch) | cable, Bluetooth | Nintendo | yes | motion | pretended |
| 8BitDo, A mode (Mac, as a DualShock 4) | cable, Bluetooth | PlayStation | yes | | pretended |
| Steam Controller, Steam Deck | best through Steam (3) | Xbox | yes | | pretended |
| Any controller through Steam Input | Steam | Xbox | yes | | pretended |
| Logitech F310, F510, F710: X switch | cable, dongle | Xbox | yes (F310 has none) | | pretended |
| Logitech F310, F510, F710: D switch | cable, dongle | Xbox | no | | pretended |
| Razer, PDP, PowerA, Hori, GameSir and others for Xbox | cable, dongle | Xbox | yes | | pretended (one or two of each maker) |
| The same makers for PlayStation or Switch | cable | as the console | mostly | | pretended (Razer Raiju, Hori) |
| Arcade sticks (Hori, Qanba, Razer, Mayflash, Brook ...) | cable | as the console | no | the stick is the direction pad | list |
| Others that are on the list (874 entries) | cable, Bluetooth | Xbox | mostly no | | list; 27 entries of six makers driven button by button |
| Not on the list, but a usual pad with 4 axes, 10 buttons and a direction pad | | Xbox | no | the usual order of buttons is taken | pretended |
| Everything else | | | | **OPTIONS, PC SETTINGS, CONTROLS, SET UP A CONTROLLER** (below) | pretended |

(1) Programs that use Microsoft's XInput, ours too, cannot reach these motors. The option "Vibrate with the game" then does nothing on them.
(2) Windows has no driver for it. Sony's own (it came with PlayStation Now) or DsHidMini. Which of them is installed is found by itself. DsHidMini can also show it as an Xbox controller; then the pictures are Xbox ones until PlayStation is chosen under BUTTON PICTURES.
(3) Started from Steam, Steam Input shows an Xbox controller to the game. Without Steam a Steam Controller acts as a mouse and keyboard.

## What is taken care of

- **One controller seen twice.** Programs like DS4Windows or reWASD show the real controller and a made-up Xbox one. When both press and let go of the same buttons within a few thousandths of a second, seven presses or so in a row without any that only one of them has, the made-up one is left out. Until then it counts as a second player. With the first thing that only one of them does they are two again. In doubt they are two players: two people never lose a controller to this. Two Xbox controllers, and two whose players are both in the game, are never taken for one.
- **The controller goes** (cable, battery): the game pauses and says so. The same one, any other one or a key goes on, also one that is plugged in already. In split screen the game does not stop; the empty place goes to the first controller without a player that is used, or to the lost one when it comes back.
- **The one used last leads.** The pictures of the buttons follow it. The mouse pointer comes with the mouse and stays until a controller is used.
- **Drift.** A stick has to be pushed more than half way to count as "used". STICK DEADZONE helps worn sticks in play.

## Changing buttons, and controllers that nobody knows

- **CONTROLS, CONTROLLER BUTTONS**: every button can be put on another one; the two change places. Paddles and the share button can be chosen too.
- **CONTROLS, SET UP A CONTROLLER**: press any button on it, then what the page asks for, one after the other. What it does not have is left out by waiting 8 seconds or with the right arrow key. The result is kept in `user/controllers.txt`, in the form of SDL_GameControllerDB, and wins over the list.

## Sources

- SDL 3.5.0, zlib licence.
- gamecontrollerdb.txt from github.com/mdqinc/SDL_GameControllerDB, commit 3fcd764d7663159540146fc2840e044938581c1e of 17 December 2026, 619,151 bytes, sha1 df709c5b5a108c247f102dd892748720be94334f, zlib licence.

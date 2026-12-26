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

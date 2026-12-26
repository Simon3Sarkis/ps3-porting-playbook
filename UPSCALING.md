# Upscaling: FSR, DLSS and XeSS in a PS3 port

How we put four upscalers into a renderer of our own, what a game has to give them, and what the makers' licences allow. The makers' side is in the toolkit (`kit/runtime/src/upscale*`, `kit/runtime/src/connect`); the passes that feed it are a pattern to follow in `kit/runtime/parts/effects`. It is from the Twisted Metal port, where DLSS, XeSS and FSR 3 have been played on an RTX 4090. **FSR 4 has never run on a fitting card here.** There is no frame generation, and **no FSR 1**: it only sharpens one picture, so we use the newest FSR 3 and FSR 4 instead.

An upscaler draws the 3D scene smaller, shifts it a little in each frame, and makes the large picture out of this frame and what it remembers of the ones before.

## What it needs from your game

| Input | Where we got it |
|---|---|
| The scene's colour, linear, **before** glow, film curve and signs | between the game's effect passes. This is why the effects have to run on the graphics card first ([PLAYBOOK.md, step 10](PLAYBOOK.md#10-effects-on-the-card-high-resolution-wide-pictures)) |
| Depth | the scene's own |
| Motion of every pixel | the game had it for its motion blur: depth, an object number per pixel, and one matrix per object that says where it was in the last frame. Without such a thing you have to keep last frame's matrices yourself |
| A mask: where the past counts less | the density of smoke and fire, at most 0.9 |
| The shift of this frame (jitter) | our own row of places (Halton 2, 3), at least 8, more for larger steps |

## The order inside a frame

| At the scene's small size | The upscaler | At full size |
|---|---|---|
| ambient occlusion, light, smoke | colour + depth + motion + mask | depth of field, motion blur, exposure, glow, film curve, **then menus and signs** |

## The steps
1. **Move the effects to the card.** Without that, the game's SPU programs work on a picture of the console's size and there is nothing to gain.
2. **Shift every draw into the scene** by changing the viewport's offset. No shader changes, and the game never sees it. Full-screen triangles are shifted too. Shadow maps, menus and signs are not.
3. **Texture sharpness:** bias = log2(scene size / full size) - 1. XeSS wants it without the -1.
4. **Work out the motion** in pixels of the small scene, from here to where it was, without the shift. Don't take the game's blur vectors as they are: blur strength and limits are baked into them.
5. **Forget the past** at the first frame, after a frame made another way, when size, step or maker change, and when the camera jumps. We say "jump" when less than a third of the view was in the last frame.
6. **Split screen:** one upscaler for each view.
7. **Put each maker behind the same small door** (`upscale_inner.h`). When one fails, FSR 3 takes over from the next frame on, and log and menu say what **really** runs.
8. While an upscaler is on, internal resolution and other edge smoothing are grey in the menu: it does both.

**Sizes:** use the maker's own names and factors, counted from the output resolution. AMD cuts off half pixels, NVIDIA rounds, Intel takes the next larger one. Ask their functions, don't guess.

**What went wrong**
- The scene did not fill its image to the last pixel (938.67 of 939 lines). The makers take the whole image for the scene, so everything was off by a tenth of a pixel.
- Changing the quality while playing could have taken images away that the card still used. Wait for the card first.
- Smoke laid over the picture *after* the upscaler made edges crawl in front of fire.

## When the game has no motion of its own

An older game often has no motion blur, so nothing in it says where a pixel was in the last frame. You can find it out in the renderer (`kit/runtime/src/moves.h`, `moves.cpp`, `up_scene.inc`):

1. **The still world** follows from the depth and the two cameras, this frame's and the last one's. That is most of the picture.
2. **What moves by itself:** for every draw that writes depth, note the constants its position depends on. The vertex program itself tells you which ones (`vertex_place`). Compare them with the same draw of the last frame.
3. **Draw only those that changed once more**, with both sets of constants, into a small picture of motion. Test for equal depth, or cards with holes (leaves, fences) smear.
4. **Find out where the game keeps its camera matrix** and where the matrices of its things begin (`move_mark`). Bones that a program counts out need the whole block, not single constants.
5. A constant that was never noted is "not known", never zero. Zero makes one wrong triangle across the whole screen.

**Make the pipelines for this beside the game.** Made on the drawing thread, they cost us about ten hitches of up to 136 ms in the first minutes; beside it, one of 38 ms.

Smoke and glass still have no motion of their own here. Ours expects a scene of 1280x720 with two samples a pixel; another form of scene needs its own step.

## What we ship, and what the player fetches

Read in full on 25 December 2026: FSR SDK 2.4.0, DLSS 310.9.16, XeSS 3.0.2. **We are not lawyers. Read the licences yourself before you publish.**

| | Runs on | In our source and program | Fetched by the player, from the maker |
|---|---|---|---|
| **FSR 3** (3.1.6) | every card, and the Steam Deck from source | AMD's sources, MIT licence | nothing |
| **FSR 4** (4.1.2) | newer Radeon cards | AMD's MIT headers | 2 signed files, 36 MB |
| **XeSS** (3.0.2) | cards with Shader Model 6.4 | our own file; **not** Intel's headers | 1 file, 78 MB |
| **DLSS** (310.9.16) | GeForce RTX | **nothing of NVIDIA's**, not even headers | its files, 63 MB |

- **The player's click comes first.** The game shows the maker's licence, the player accepts it or not, and only then are the files fetched from the maker's own address. Each is checked by length and SHA-256. They can be removed in the same menu. **An AI assistant must never accept such a licence for you.**
- **DLSS without NVIDIA's files in the download:** the player's PC makes a 45 KB connector from our small source (`runtime/src/connect`, free for everybody) and the files NVIDIA just delivered, with the compiler that the port's setup brings along anyway.
- **To build XeSS in,** put Intel's `xess.h` and `xess_vk.h` from Intel's page into `third_party/xess`. Without them the program simply doesn't offer it.
- **The GPL needs an extra sentence.** GPL code can't be passed on together with closed libraries unless the holder of the rights allows it. Our code carries that permission: [`kit/LICENSE-ADDITIONAL-PERMISSION.txt`](kit/LICENSE-ADDITIONAL-PERMISSION.txt). If you use GPL code of others, theirs has to allow it too.
- **Names:** plain words only, no logos. NVIDIA wants to approve the use of its marks.

## Tests
`tests/upscale/run.py` checks sizes, shift and texture bias against the makers' own functions, and the download with a pretended server. It needs no graphics card, but the port's tree around it. What no script can judge is the picture: look at thin wires, smoke in front of edges, fast turns, and the first second after a cut.

**Say honestly what was tried.** An upscaler that nobody could test on a fitting card is offered as "Beta".

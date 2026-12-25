# Parts of other projects

The toolkit's own code (`kit/` and `features/`) is under the GPL-3.0 (`LICENSE`), with an additional permission for use with NVIDIA DLSS, Intel XeSS and AMD FSR (`LICENSE-ADDITIONAL-PERMISSION.txt`). These parts come from others and keep their licences:

| Part | Where | Licence and its text |
|---|---|---|
| ReXGlue SDK (setup window, pause menu, overlay; changed), with portions of the Xenia project | `launcher/shared`, `launcher/tests/pause`; and in `../features/setup-and-configuration`: `launcher/shared`, `launcher/src/launcher_dialog.*`, `launcher/tests/pause` | BSD 3-Clause, `launcher/shared/LICENSE` |
| Dear ImGui | `launcher/third_party/imgui` | MIT, `launcher/third_party/imgui/LICENSE.txt` |
| SDL 3 (headers and a built library) and SDL_GameControllerDB | `launcher/third_party/sdl3`; a newer controller list in `../features/port-versions-of-toolkit-files` | zlib, `launcher/third_party/sdl3/LICENSE.txt`, `launcher/packaging/licenses` |
| Vulkan headers | `third_party/vulkan`, `third_party/vk_video` | Apache 2.0 or MIT, in the heads of the files |
| Anton (font) | `launcher/fonts` | SIL Open Font License 1.1, `launcher/fonts/Anton-OFL.txt` |
| Inter (font) | `launcher/shared/ui/fonts_inter.cpp`, also in `../features/setup-and-configuration` | SIL Open Font License 1.1, in the head of the file |
| Table of SPU opcodes for a test, from the Linux kernel (`arch/powerpc/xmon/spu-insns.h`, Copyright 2006 Free Software Foundation) | `tests/spu/opcodes.py` | GPL-2.0-or-later |
| AMD FSR 3 (sources and shaders made from them) | `../features/upscaling/third_party/fsr3` | MIT, `LICENSE.txt` there |

`../features/upscaling/runtime/src/connect` (the small connector for DLSS) is ours and free for everybody (0BSD).
**Nothing of NVIDIA's or Intel's is in this repository**, not even headers. The player fetches their files from them and accepts their licence. See `../UPSCALING.md`.

`launcher/packaging/LICENCES.txt` lists what a finished package of a port would contain in addition (LLVM, Python, shaderc).

/**
 * @file        ui/overlay/fps_overlay.h
 *
 * @brief       The performance overlay: frame rate (Basic); frame time and its graph, CPU, GPU, RAM, VRAM,
 *              temperatures and power (Advanced), in the game's style (perf_overlay.h).
 *              Changed for the Twisted Metal PC port: a class without the SDK's dialog, presenter and cvars.
 *
 * @copyright   Copyright (c) 2026 Tom Clay. All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the shared folder for full license text.
 */
#pragma once
#include <cstdint>
#include <memory>
#include <rex/ui/overlay/perf_overlay.h>
struct ImDrawList;
struct ImFont;
namespace rex::ui {
class ImmediateDrawer;
struct FrameStats {
  uint64_t frame_count = 0;       // pictures of the game shown so far
  double fps = 0.0, frame_time_ms = 0.0;
  double refresh_hz = 60.0;       // of the display
  perf_overlay::Rect picture;     // where the game's picture is in the window; empty: everywhere
};
class PerfOverlay {               // reads the values on a thread of its own while it exists
 public:
  PerfOverlay();
  ~PerfOverlay();
  // One frame. corner: tried first, -1 = the theme's.
  void Draw(ImDrawList* list, const FrameStats& stats, ImmediateDrawer* immediate, ImFont* plain, float width, float height, bool advanced, int corner = -1);
 private:
  struct State;
  std::unique_ptr<State> state_;
};
}  // namespace rex::ui

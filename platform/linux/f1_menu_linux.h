/*
 * Linux F1 menu glue shared by the two present paths: the SDL_Renderer window
 * (f1_menu_sdl.cpp) and the D3D11 window presenter on DXVK (f1_menu_gpu.cpp,
 * the Windows renderer presenting to the SDL window itself). Same menu, same
 * controller rules (src/ui/f1_menu_ui.cpp).
 */
#pragma once
#include <stdint.h>
#include <mutex>

struct F1MenuPlatform;
struct SDL_Window;

// ImGui is fed events on the window thread and, in the GPU path, drawn on the
// renderer's submit thread: both hold this lock.
std::recursive_mutex &f1_linux_mutex();
F1MenuPlatform &f1_linux_platform();
// The GPU path took over drawing: the window, render scale available.
void f1_linux_gpu_ready(SDL_Window *window);
// Once per drawn frame: pads into the menu, and the menu's pad ownership.
void f1_linux_pad_tick(uint64_t now_ms);
// f1_menu_gpu.cpp (only in a build with the D3D11 renderer).
void f1_menu_gpu_install(void);

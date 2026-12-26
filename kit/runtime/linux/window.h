// Inside the Linux layer: what vulkan.cpp needs of window.cpp
#pragma once
#include <windows.h>
#include <sys/wait.h>
struct xcb_connection_t; xcb_connection_t* tmx_window_connection(); uint32_t tmx_window_id(HWND);
inline wchar_t up_letter(wchar_t c) { CharUpperBuffW(&c, 1); return c; }

#pragma once
#include <windows.h>

namespace studio_ui {

// Canvas controls use one thumb geometry for both drawing and dragging.
// The underlying Win32 scroll range remains available for keyboard and accessibility.
constexpr UINT canvasScrollMessage = WM_APP + 615;

void styleCanvasScroll(HWND h);

} // namespace studio_ui

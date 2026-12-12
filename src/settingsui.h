// SLC Engine - the theme designer, shown in the launcher's SETTINGS page and in the editor's settings window
#pragma once
#include "ui.h"

namespace settingsui {

// Draws the theme choice and the custom theme editor inside the rectangle (scrolls inside it).
// Changes apply at once and are saved.
void drawTheme(UI& ui, float x, float y, float w, float h, float& scroll);

} // namespace settingsui

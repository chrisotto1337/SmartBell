#pragma once
/*
 * Device screens, drawn with LVGL. The UI only shows sb_core_view() and calls
 * sb_core_snooze() / sb_core_dismiss(). Skins (milestone 3) will restyle it.
 */
#include "sb_core.h"

/** Builds all screens. Call once after LVGL and the display are set up. */
void sb_ui_init(void);

/** Updates the screens from the view. Cheap when nothing changed. */
void sb_ui_render(const sb_view_t *view);

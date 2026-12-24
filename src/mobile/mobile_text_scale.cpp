/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file mobile_text_scale.cpp Text size setting of the mobile-ui fork.
 *
 * Graphics packs with larger interface sprites make the icons grow while the text stays the size
 * that "Interface size" gives it. The text size setting multiplies the size of the resizable fonts,
 * so the interface can be made smaller while the text stays readable. The traditional sprite font
 * has a fixed size and is not affected.
 */

#include "../stdafx.h"
#include "mobile_text_scale.h"
#include "../fontcache.h"
#include "../settings_type.h"
#include "../strings_func.h"
#include "../viewport_func.h"
#include "../widget_type.h"
#include "../window_func.h"

#include "../safeguards.h"

/**
 * Apply the text size setting to a font size.
 * @param size Font size before scaling by the interface size.
 * @return The font size multiplied by the text size setting, rounded.
 */
uint MobileScaleFontSize(uint size)
{
	return (size * _settings_client.gui.text_scale + 50) / 100;
}

/** Reload the fonts and lay out all windows again after the text size setting changed. Same steps as toggling the sprite font in Game Options. */
void MobileTextScaleChanged()
{
	FontCache::LoadFontCaches(FONTSIZES_ALL);
	FontCache::ClearFontCaches(FONTSIZES_ALL);
	CheckForMissingGlyphs();
	SetupWidgetDimensions();
	UpdateAllVirtCoords();
	ReInitAllWindows(true);
}

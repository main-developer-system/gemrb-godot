// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB's Font.cpp draws glyphs into its own sprite sheets pixel by pixel; that waits for the
// text stage (10), where Godot draws GemRB's BAM fonts. Until then the two calls the ported GUI
// makes report themselves and do nothing: Print draws no text, StringSize measures nothing.
#include "Font.h"

#include "script/ScriptUnported.h"

namespace ie {

size_t Font::Print(const Region&, const String&, ieByte, const PrintColors&, Point*) const
{
	ReportUnported("Font::Print");
	return 0;
}

Size Font::StringSize(const String&, StringSizeMetrics*) const
{
	ReportUnported("Font::StringSize");
	return Size();
}

} // namespace ie

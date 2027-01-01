// SciTE - Scintilla based Text Editor
// Toolbar.cxx - the tool bar of the Haiku version: buttons and icons as on GTK.
// The License.txt file describes the conditions under which this software may be distributed.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>

#include <Bitmap.h>
#include <Font.h>
#include <Message.h>

#include "SciTE.h"
#include "Toolbar.h"
#include "pixmapsGNOME.h"

namespace {

// A bitmap from XPM data with "#rrggbb" or "None" colours, enlarged by a whole factor.
std::unique_ptr<BBitmap> BitmapFromXPM(const char *const *xpm, int scale) {
	int width = 0;
	int height = 0;
	int colours = 0;
	int chars = 0;
	if (sscanf(xpm[0], "%d %d %d %d", &width, &height, &colours, &chars) != 4)
		return {};

	std::map<std::string, uint32> palette;
	for (int i = 0; i < colours; i++) {
		const char *line = xpm[1 + i];
		const char *hash = strchr(line + chars, '#');
		unsigned int rgb = 0;
		// B_RGBA32 is 0xAARRGGBB in a little endian word; None stays transparent.
		const bool opaque = hash && sscanf(hash + 1, "%6x", &rgb) == 1;
		palette[std::string(line, chars)] = opaque ? (0xff000000 | rgb) : 0x00ffffff;
	}

	std::unique_ptr<BBitmap> bitmap = std::make_unique<BBitmap>(
		BRect(0, 0, width * scale - 1, height * scale - 1), B_RGBA32);
	for (int y = 0; y < height * scale; y++) {
		const char *row = xpm[1 + colours + y / scale];
		uint32 *pixels = reinterpret_cast<uint32 *>(
			static_cast<char *>(bitmap->Bits()) + y * bitmap->BytesPerRow());
		for (int x = 0; x < width * scale; x++)
			pixels[x] = palette[std::string(row + (x / scale) * chars, chars)];
	}
	return bitmap;
}

struct Button {
	int command;	// 0 for a separator
	const char *label;
	const char *const *pixmap;
};

const Button buttons[] = {
	{IDM_NEW, "New", filenew_xpm},
	{IDM_OPEN, "Open", fileopen_xpm},
	{IDM_SAVE, "Save", filesave_xpm},
	{IDM_CLOSE, "Close", close_xpm},
	{},
	{IDM_UNDO, "Undo", undo_xpm},
	{IDM_REDO, "Redo", redo_xpm},
	{},
	{IDM_CUT, "Cut", editcut_xpm},
	{IDM_COPY, "Copy", editcopy_xpm},
	{IDM_PASTE, "Paste", editpaste_xpm},
	{},
	{IDM_FINDINFILES, "Find in Files", findinfiles_xpm},
	{IDM_FIND, "Find", search_xpm},
	{IDM_FINDNEXT, "Find Next", findnext_xpm},
	{IDM_REPLACE, "Replace", replace_xpm},
	{},
	{IDM_COMPILE, "Compile", compile_xpm},
	{IDM_BUILD, "Build", build_xpm},
	{IDM_STOPEXECUTE, "Stop", stop_xpm},
	{},
	{IDM_PREVFILE, "Previous", prev_xpm},
	{IDM_NEXTFILE, "Next Buffer", next_xpm},
};

}

BToolBar *CreateToolBar(BHandler *target, const std::function<std::string(const char *)> &translate) {
	BToolBar *toolBar = new BToolBar(B_HORIZONTAL);
	// The icons are 20 pixels: enlarge them on screens with large fonts.
	const int scale = std::max(1, static_cast<int>(be_plain_font->Size() / 12.0f));
	for (const Button &button : buttons) {
		if (!button.command) {
			toolBar->AddSeparator();
			continue;
		}
		const std::unique_ptr<BBitmap> icon = BitmapFromXPM(button.pixmap, scale);
		// The button keeps its own copy of the icon.
		toolBar->AddAction(new BMessage(msgTool + button.command), target, icon.get(),
			translate(button.label).c_str());
	}
	toolBar->AddGlue();
	return toolBar;
}

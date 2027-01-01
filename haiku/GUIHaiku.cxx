// SciTE - Scintilla based Text Editor
// GUIHaiku.cxx - platform GUI facilities for Haiku (GUI.h)
// WindowID is always a BView *.
// The License.txt file describes the conditions under which this software may be distributed.

#include <cstdio>
#include <string>
#include <string_view>
#include <chrono>

#include <OS.h>
#include <View.h>
#include <Window.h>
#include <Messenger.h>
#include <PopUpMenu.h>
#include <UnicodeChar.h>

#include <ScintillaView.h>

#include "GUI.h"

namespace GUI {

gui_string StringFromUTF8(const char *s) {
	return s ? gui_string(s) : gui_string();
}

gui_string StringFromUTF8(const std::string &s) {
	return s;
}

gui_string StringFromUTF8(std::string_view sv) {
	return gui_string(sv);
}

std::string UTF8FromString(gui_string_view sv) {
	return std::string(sv);
}

gui_string StringFromInteger(long i) {
	return std::to_string(i);
}

gui_string StringFromLongLong(long long i) {
	return std::to_string(i);
}

gui_string HexStringFromInteger(long i) {
	char number[32];
	snprintf(number, sizeof(number), "%0lx", i);
	return gui_string(number);
}

std::string LowerCaseUTF8(std::string_view sv) {
	const std::string source(sv);
	std::string result;
	const char *p = source.c_str();
	const char *end = p + source.length();
	while (p < end) {
		if (*p == '\0') {
			result += *p++;
			continue;
		}
		const uint32 ch = BUnicodeChar::FromUTF8(&p);
		char buffer[8] = "";
		char *out = buffer;
		BUnicodeChar::ToUTF8(BUnicodeChar::ToLower(ch), &out);
		result.append(buffer, out - buffer);
	}
	return result;
}

static BView *PView(WindowID wid) noexcept {
	return static_cast<BView *>(wid);
}

void Window::Destroy() {
	// Views are owned by their window.
	wid = nullptr;
}

bool Window::HasFocus() const noexcept {
	if (!wid || !PView(wid)->Window())
		return false;
	for (BView *v = PView(wid)->Window()->CurrentFocus(); v; v = v->Parent()) {
		if (v == PView(wid))
			return true;
	}
	return false;
}

Rectangle Window::GetPosition() {
	if (!wid)
		return Rectangle(0, 0, 1000, 1000);
	const BRect r = PView(wid)->Frame();
	return Rectangle(static_cast<int>(r.left), static_cast<int>(r.top),
		static_cast<int>(r.right) + 1, static_cast<int>(r.bottom) + 1);
}

void Window::SetPosition(Rectangle rc) {
	if (wid) {
		PView(wid)->MoveTo(rc.left, rc.top);
		PView(wid)->ResizeTo(rc.Width() - 1, rc.Height() - 1);
	}
}

Rectangle Window::GetClientPosition() {
	const Rectangle rc = GetPosition();
	return Rectangle(0, 0, rc.Width(), rc.Height());
}

void Window::Show(bool show) {
	if (!wid)
		return;
	BView *view = PView(wid);
	// Show/Hide calls nest in the Be API, so balance them.
	if (show) {
		while (view->IsHidden(view))
			view->Show();
	} else if (!view->IsHidden(view)) {
		view->Hide();
	}
}

void Window::InvalidateAll() {
	if (wid)
		PView(wid)->Invalidate();
}

void Window::SetTitle(const gui_char *s) {
	if (wid && PView(wid)->Window())
		PView(wid)->Window()->SetTitle(s);
}

void Window::SetRedraw(bool) {
}

void Menu::CreatePopUp() {
	Destroy();
	BPopUpMenu *popup = new BPopUpMenu("popup", false, false);
	popup->SetAsyncAutoDestruct(true);
	mid = popup;
}

void Menu::Destroy() noexcept {
	// A shown popup deletes itself.
	mid = nullptr;
}

void Menu::Show(Point pt, Window &w) {
	BPopUpMenu *popup = static_cast<BPopUpMenu *>(mid);
	if (popup && w.GetID()) {
		popup->SetTargetForItems(BMessenger(PView(w.GetID())->Window()));
		popup->Go(BPoint(pt.x, pt.y), true, true, true);
	}
}

static BScintillaView *PScintilla(WindowID wid) noexcept {
	return static_cast<BScintillaView *>(PView(wid));
}

intptr_t ScintillaPrimitive::Send(unsigned int msg, uintptr_t wParam, intptr_t lParam) {
	return PScintilla(GetID())->SendMessage(msg, wParam, lParam);
}

// Stands in for Scintilla's direct function which BScintillaView does not provide.
intptr_t HaikuDirectFunction(intptr_t ptr, unsigned int msg, uintptr_t wParam, intptr_t lParam, int *status) {
	BScintillaView *view = PScintilla(reinterpret_cast<void *>(ptr));
	const intptr_t result = view->SendMessage(msg, wParam, lParam);
	if (status)
		*status = static_cast<int>(view->SendMessage(SCI_GETSTATUS));
	return result;
}

bool IsDBCSLeadByte(int codePage, char ch) {
	const unsigned char uch = static_cast<unsigned char>(ch);
	switch (codePage) {
	case 932:
		return ((uch >= 0x81) && (uch <= 0x9F)) || ((uch >= 0xE0) && (uch <= 0xEF));
	case 936:
	case 950:
		return (uch >= 0x81) && (uch <= 0xFE);
	}
	return false;
}

void SleepMilliseconds(int sleepTime) {
	snooze(sleepTime * 1000LL);
}

}

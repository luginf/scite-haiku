// SciTE - Scintilla based Text Editor
// SciTEHaiku.cxx - main code for the Haiku version of the editor, using the
// native Be API.  Modelled on gtk/SciTEGTK.cxx.
// The License.txt file describes the conditions under which this software may be distributed.

#include <cstdlib>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <ctime>
#include <cerrno>
#include <csignal>
#include <clocale>

#include <tuple>
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <set>
#include <optional>
#include <initializer_list>
#include <algorithm>
#include <memory>
#include <chrono>
#include <atomic>
#include <mutex>
#include <thread>
#include <functional>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <Alert.h>
#include <Application.h>
#include <Beep.h>
#include <Clipboard.h>
#include <Entry.h>
#include <FilePanel.h>
#include <Menu.h>
#include <MenuBar.h>
#include <MenuItem.h>
#include <MessageRunner.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <PrintJob.h>
#include <Roster.h>
#include <Screen.h>
#include <StringView.h>
#include <View.h>
#include <Window.h>
#include <Button.h>
#include <LayoutBuilder.h>

#include "ILexer.h"
#include "ILoader.h"

#include "ScintillaTypes.h"
#include "ScintillaStructures.h"
#include "ScintillaMessages.h"
#include "ScintillaCall.h"

#include "Scintilla.h"
#include "ScintillaView.h"

#include "Lexilla.h"
#include "LexillaAccess.h"

#include "GUI.h"
#include "ScintillaWindow.h"
#include "StringList.h"
#include "StringHelpers.h"
#include "FilePath.h"
#include "StyleDefinition.h"
#include "PropSetFile.h"

#include "Extender.h"

#include "SciTE.h"
#include "JobQueue.h"
#include "Cookie.h"
#include "Worker.h"
#include "Utf8_16.h"
#include "FileWorker.h"
#include "MatchMarker.h"
#include "Searcher.h"
#include "SciTEBase.h"
#include "SciTEKeys.h"

#include "MultiplexExtension.h"
#ifndef NO_LUA
#include "LuaExtension.h"
#endif

#include "Dialogs.h"
#include "Toolbar.h"

const GUI::gui_char appName[] = "SciTE";

namespace {

const char *const appSignature = "application/x-vnd.scintilla-SciTE";

const uint32 msgInit = 'init';
const uint32 msgCommand = 'cmnd';
const uint32 msgTimer = 'tick';
const uint32 msgIdle = 'idle';
const uint32 msgWork = 'work';
const uint32 msgOutput = 'outp';
const uint32 msgExit = 'exit';
const uint32 msgTabClose = 'tbcl';

// Same values as X11 keysyms so that Lua OnKey handlers written for the
// GTK version keep working.
enum {
	keyHome = 0xff50, keyLeft = 0xff51, keyUp = 0xff52, keyRight = 0xff53,
	keyDown = 0xff54, keyPageUp = 0xff55, keyPageDown = 0xff56, keyEnd = 0xff57,
	keyInsert = 0xff63, keyDelete = 0xffff, keyEnter = 0xff0d, keyTab = 0xff09,
	keyEscape = 0xff1b, keyF1 = 0xffbe, keyMenu = 0xff67, keyBackspace = 0xff08,
};

enum { modShift = 1, modCtrl = 4, modAlt = 8 };

enum FormKind { formFind = 1, formReplace, formFindInFiles, formIncremental, formFilter };

// Menu labels follow Windows conventions: "&" marks a mnemonic, "&&" is "&".
std::string CleanLabel(const char *s) {
	std::string result;
	for (; *s; s++) {
		if (*s == '&') {
			if (s[1] != '&')
				continue;
			s++;
		}
		result += *s;
	}
	return result;
}

std::string ExecutablePath() {
	int32 cookie = 0;
	image_info info;
	while (get_next_image_info(B_CURRENT_TEAM, &cookie, &info) == B_OK) {
		if (info.type == B_APP_IMAGE)
			return info.name;
	}
	return "";
}

}

long SciTEKeys::ParseKeyCode(std::string_view mnemonic) {
	int modsInKey = 0;
	int keyval = -1;

	if (!mnemonic.empty()) {
		std::string sKey(mnemonic);

		if (RemoveStringOnce(sKey, "Ctrl+"))
			modsInKey |= modCtrl;
		if (RemoveStringOnce(sKey, "Shift+"))
			modsInKey |= modShift;
		if (RemoveStringOnce(sKey, "Alt+"))
			modsInKey |= modAlt;

		if (sKey.length() == 1) {
			if (modsInKey & modCtrl && !(modsInKey & modShift))
				LowerCaseAZ(sKey);
			keyval = static_cast<unsigned char>(sKey[0]);
		} else if (sKey.length() > 1) {
			if ((sKey[0] == 'F') && (IsADigit(sKey[1]))) {
				const int fkeyNum = atoi(sKey.c_str() + 1);
				if (fkeyNum >= 1 && fkeyNum <= 12)
					keyval = fkeyNum - 1 + keyF1;
			} else {
				static const struct {
					const char *name;
					int key;
				} names[] = {
					{"Left", keyLeft}, {"Right", keyRight}, {"Up", keyUp}, {"Down", keyDown},
					{"Insert", keyInsert}, {"End", keyEnd}, {"Home", keyHome}, {"Enter", keyEnter},
					{"Space", ' '}, {"Tab", keyTab}, {"KeypadPlus", '+'}, {"KeypadMinus", '-'},
					{"KeypadMultiply", '*'}, {"KeypadDivide", '/'}, {"Escape", keyEscape},
					{"Delete", keyDelete}, {"PageUp", keyPageUp}, {"PageDown", keyPageDown},
					{"Slash", '/'}, {"Question", '?'}, {"Equal", '='}, {"Menu", keyMenu},
				};
				for (const auto &name : names) {
					if (sKey == name.name)
						keyval = name.key;
				}
			}
		}
	}

	return (keyval > 0) ? (keyval | (modsInKey << 16)) : 0;
}

bool SciTEKeys::MatchKeyCode(long parsedKeyCode, int keyval, int modifiers) noexcept {
	return parsedKeyCode && !(0xFFFF0000 & (keyval | modifiers)) && (parsedKeyCode == (keyval | (modifiers << 16)));
}

class SciTEHaiku;

// An editor or output pane.
class SciView : public BScintillaView {
public:
	SciView(const char *name, SciTEHaiku *app_) :
		BScintillaView(name, 0, true, true, B_NO_BORDER), app(app_) {
	}
	void NotificationReceived(SCNotification *notification) override;
	void ContextMenu(BPoint point) override;
private:
	SciTEHaiku *app;
};

class RootView : public BView {
public:
	RootView(BRect frame, SciTEHaiku *app_) :
		BView(frame, "root", B_FOLLOW_ALL, B_FRAME_EVENTS), app(app_) {
		SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	}
	void FrameResized(float width, float height) override;
private:
	SciTEHaiku *app;
};

class SplitBar : public BView {
public:
	SplitBar(SciTEHaiku *app_) :
		BView(BRect(0, 0, 10, 10), "split", B_FOLLOW_NONE, B_WILL_DRAW), app(app_) {
		SetViewUIColor(B_PANEL_BACKGROUND_COLOR, B_DARKEN_1_TINT);
	}
	void MouseDown(BPoint where) override;
	void MouseMoved(BPoint where, uint32 transit, const BMessage *drag) override;
	void MouseUp(BPoint where) override;
private:
	SciTEHaiku *app;
	bool dragging = false;
};

class TabBar : public BView {
public:
	TabBar(SciTEHaiku *app_) :
		BView(BRect(0, 0, 100, 24), "tabs", B_FOLLOW_NONE, B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE), app(app_) {
		SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	}
	void Draw(BRect update) override;
	void MouseDown(BPoint where) override;
	std::vector<std::string> titles;
	int selected = 0;
private:
	float TabWidth(size_t i) const;
	float offset = 0;
	SciTEHaiku *app;
};

// A page being printed: BPrintJob records what Draw() paints.
class PageView : public BView {
public:
	explicit PageView(BRect frame) : BView(frame, "page", B_FOLLOW_NONE, B_WILL_DRAW) {
	}
	void Draw(BRect) override {
		if (paint)
			paint();
	}
	std::function<void()> paint;
};

class MainWindow : public BWindow {
public:
	MainWindow(BRect frame, SciTEHaiku *app_);
	void DispatchMessage(BMessage *message, BHandler *handler) override;
	void MessageReceived(BMessage *message) override;
	bool QuitRequested() override;
	void WindowActivated(bool active) override;
private:
	SciTEHaiku *app;
};

class SciTEHaiku : public SciTEBase {
	friend class SciView;
	friend class RootView;
	friend class SplitBar;
	friend class TabBar;
	friend class MainWindow;

	struct MenuEntry {
		BMenu *menu;
		BMenuItem *item;
		int id;
		bool visible;
		long key;	// Accelerator of a tool command
	};
	std::vector<MenuEntry> menuEntries;

	MainWindow *window = nullptr;
	RootView *root = nullptr;
	BMenuBar *menuBar = nullptr;
	BToolBar *toolBar = nullptr;
	std::unique_ptr<BMessage> printSettings;
	TabBar *tabBar = nullptr;
	BView *content = nullptr;
	SplitBar *splitBar = nullptr;
	BStringView *statusBar = nullptr;
	SciView *viewEditor = nullptr;
	SciView *viewOutput = nullptr;
	BMenu *toolsMenu = nullptr;

	bool ready = false;
	bool mayClose = false;
	int menuSource = 0;
	BRect frameBeforeFullScreen;

	std::unique_ptr<BMessageRunner> timer;

	// Sub process
	std::string sciteExecutable;
	size_t icmd = 0;
	SA::Position originalEnd = 0;
	pid_t pidShell = 0;
	bool triedKill = false;
	std::string lastOutput;
	int lastFlags = 0;
	GUI::ElapsedTime commandTime;

	BMessenger dlgFind;
	BMessenger dlgReplace;
	BMessenger dlgFindInFiles;
	BMessenger dlgIncremental;
	BMessenger dlgFilter;

protected:
	void TabInsert(int index, const GUI::gui_char *title) override;
	void TabSelect(int index) override;
	void RemoveAllTabs() override;
	void WarnUser(int) override;
	void GetWindowPosition(int *left, int *top, int *width, int *height, int *maximize) override;
	bool OpenDialog(const FilePath &directory, const GUI::gui_string &filesFilter) override;
	bool SaveAsDialog() override;
	void SaveACopy() override;
	void SaveAsHTML() override;
	void SaveAsRTF() override;
	void SaveAsPDF() override;
	void SaveAsTEX() override;
	void SaveAsXML() override;
	void LoadSessionDialog() override;
	void SaveSessionDialog() override;
	FilePath GetDefaultDirectory() override;
	FilePath GetSciteDefaultHome() override;
	FilePath GetSciteUserHome() override;
	void CopyPath() override;
	void Find() override;
	MessageBoxChoice WindowMessageBox(GUI::Window &w, const GUI::gui_string &msg, MessageBoxStyle style = mbsIconWarning) override;
	void FindMessageBox(const std::string &msg, const std::string *findItem = nullptr) override;
	void FindIncrement() override;
	void Filter() override;
	bool FilterShowing() noexcept override;
	void FindInFiles() override;
	void Replace() override;
	void DestroyFindReplace() noexcept override;
	void GoLineDialog() override;
	void AbbrevDialog() override;
	void TabSizeDialog() override;
	bool ParametersOpen() override;
	void ParamGrab() override;
	bool ParametersDialog(bool modal) override;
	void FindReplace(bool replace) override;
	void Execute() override;
	void StopExecute() override;
	void SetFileProperties(PropSetFile &ps) override;
	void AboutDialog() override;
	void QuitProgram() override;
	void SetStatusBarText(const char *s) override;
	void Notify(SCNotification *notification) override;
	void ShowToolBar() override;
	void Print(bool showDialog) override;
	void PrintSetup() override;
	void ShowTabBar() override;
	void ShowStatusBar() override;
	void ActivateWindow(const char *timestamp) override;
	void SizeContentWindows() override;
	void SizeSubWindows() override;
	void SetMenuItem(int menuNumber, int position, int itemID,
			 const GUI::gui_char *text, const GUI::gui_char *mnemonic = nullptr) override;
	void DestroyMenuItem(int menuNumber, int itemID) noexcept override;
	void CheckAMenuItem(int wIDCheckItem, bool val) override;
	void EnableAMenuItem(int wIDCheckItem, bool val) override;
	void CheckMenus() override;
	void AddToPopUp(const char *label, int cmd = 0, bool enabled = true) override;
	void ReadPropertiesInitial() override;
	void ReadProperties() override;
	void TimerStart(int mask) override;
	void TimerEnd(int mask) noexcept override;
	void SetIdler(bool on) override;
	void PostOnMainThread(int cmd, Worker *pWorker) override;

private:
	// Menus
	std::string Translate(const char *label);
	BMenu *AddSubMenu(BMenu *parent, const char *label);
	void AddItem(BMenu *menu, const char *label, int cmd, const char *accelerator = nullptr, bool visible = true);
	void AddSeparator(BMenu *menu, int id = 0, bool visible = true);
	void Attach(MenuEntry &entry);
	MenuEntry *FindEntry(int id);
	void CreateMenu();

	void Command(int cmdID);
	bool Key(BMessage *message);
	void Message(BMessage *message);
	void FormReply(BMessage *message);
	void Layout();
	void MoveSplit(BPoint screenWhere);
	void ShowContextMenu(SciView *view, BPoint screenWhere);
	void OpenRefs(BMessage *message);

	bool RunSavePanel(const FilePath &path, std::string &chosen);
	void SaveAsXXX(const char *ext, const std::function<void(const FilePath &)> &save);

	void ContinueExecute(const char *data, ssize_t length);
	void CommandExited(int status);
	void ResetExecution();
	void ExecuteNext();

	void ShowForm(BMessenger &messenger, const FormSpec &spec, int kind);
	void CloseForm(BMessenger &messenger);

public:
	explicit SciTEHaiku(Extension *ext);
	SciTEHaiku(const SciTEHaiku &) = delete;
	SciTEHaiku &operator=(const SciTEHaiku &) = delete;

	void Grep(const std::vector<GUI::gui_string> &args);
	void CreateUI();
	void Start(const std::vector<GUI::gui_string> &args);
	BWindow *Window() const noexcept {
		return window;
	}
};

// ---------------------------------------------------------------- Views

void SciView::NotificationReceived(SCNotification *notification) {
	if (app->ready)
		app->Notify(notification);
}

void SciView::ContextMenu(BPoint point) {
	app->ShowContextMenu(this, point);
}

void RootView::FrameResized(float, float) {
	app->Layout();
}

void SplitBar::MouseDown(BPoint) {
	dragging = true;
	SetMouseEventMask(B_POINTER_EVENTS, B_LOCK_WINDOW_FOCUS);
}

void SplitBar::MouseMoved(BPoint where, uint32, const BMessage *) {
	if (dragging)
		app->MoveSplit(ConvertToScreen(where));
}

void SplitBar::MouseUp(BPoint) {
	dragging = false;
	if (app->heightOutput > 0)
		app->previousHeightOutput = app->heightOutput;
}

float TabBar::TabWidth(size_t i) const {
	return StringWidth(titles[i].c_str()) + 34;
}

void TabBar::Draw(BRect) {
	const rgb_color panel = ui_color(B_PANEL_BACKGROUND_COLOR);
	const rgb_color text = ui_color(B_PANEL_TEXT_COLOR);
	font_height fh;
	GetFontHeight(&fh);
	const float height = Bounds().Height();
	const float baseline = (height + fh.ascent - fh.descent) / 2;
	float before = 0;
	for (int i = 0; i < selected && i < static_cast<int>(titles.size()); i++)
		before += TabWidth(i);
	const float selectedWidth = selected < static_cast<int>(titles.size()) ? TabWidth(selected) : 0;
	offset = std::max(0.0f, before + selectedWidth - Bounds().Width());
	float x = -offset;
	for (size_t i = 0; i < titles.size(); i++) {
		const float w = TabWidth(i);
		const BRect r(x, 1, x + w - 2, height);
		const rgb_color back = (static_cast<int>(i) == selected) ?
			tint_color(panel, B_LIGHTEN_2_TINT) : tint_color(panel, B_DARKEN_1_TINT);
		SetHighColor(back);
		SetLowColor(back);
		FillRect(r);
		if (static_cast<int>(i) == selected) {
			SetHighColor(ui_color(B_WINDOW_TAB_COLOR));
			FillRect(BRect(r.left, r.top, r.right, r.top + 2));
		}
		SetHighColor(text);
		DrawString(titles[i].c_str(), BPoint(x + 8, baseline));
		// Close cross
		const float cx = x + w - 16;
		const float cy = height / 2;
		SetHighColor(tint_color(text, B_LIGHTEN_1_TINT));
		StrokeLine(BPoint(cx, cy - 3), BPoint(cx + 6, cy + 3));
		StrokeLine(BPoint(cx, cy + 3), BPoint(cx + 6, cy - 3));
		x += w;
	}
}

void TabBar::MouseDown(BPoint where) {
	const BMessage *current = Window()->CurrentMessage();
	const int32 buttons = current ? current->GetInt32("buttons", 0) : 0;
	float x = -offset;
	for (size_t i = 0; i < titles.size(); i++) {
		const float w = TabWidth(i);
		if (where.x >= x && where.x < x + w) {
			const bool close = (buttons & B_TERTIARY_MOUSE_BUTTON) || (where.x > x + w - 20);
			BMessage message(close ? msgTabClose : msgCommand);
			message.AddInt32(close ? "tab" : "id", static_cast<int>(close ? i : IDM_BUFFER + i));
			Window()->PostMessage(&message);
			return;
		}
		x += w;
	}
}

// ---------------------------------------------------------------- Window

MainWindow::MainWindow(BRect frame, SciTEHaiku *app_) :
	BWindow(frame, appName, B_DOCUMENT_WINDOW, B_ASYNCHRONOUS_CONTROLS), app(app_) {
	SetSizeLimits(300, 100000, 200, 100000);
}

void MainWindow::DispatchMessage(BMessage *message, BHandler *handler) {
	switch (message->what) {
	case B_KEY_DOWN:
	case B_UNMAPPED_KEY_DOWN:
		if (app->Key(message))
			return;
		break;
	case B_KEY_UP:
	case B_UNMAPPED_KEY_UP:
	case B_MODIFIERS_CHANGED:
		// Releasing the command key ends Ctrl+Tab cycling.
		if (!(modifiers() & (B_COMMAND_KEY | B_CONTROL_KEY)))
			app->EndStackedTabbing();
		break;
	default:
		// Files dropped from Tracker are opened, not pasted.
		if (message->WasDropped() && message->HasRef("refs")) {
			app->OpenRefs(message);
			return;
		}
	}
	BWindow::DispatchMessage(message, handler);
}

void MainWindow::MessageReceived(BMessage *message) {
	app->Message(message);
	BWindow::MessageReceived(message);
}

bool MainWindow::QuitRequested() {
	if (!app->mayClose)
		app->QuitProgram();
	return app->mayClose;
}

void MainWindow::WindowActivated(bool active) {
	BWindow::WindowActivated(active);
	if (app->ready && app->dialogsOnScreen == 0)
		app->Activate(active);
}

// ---------------------------------------------------------------- Application

SciTEHaiku::SciTEHaiku(Extension *ext) : SciTEBase(ext) {
	sciteExecutable = ExecutablePath();

	PropSetFile::SetCaseSensitiveFilenames(true);
	// The Unix settings of the property files apply, then PLAT_HAIKU overrides.
	propsPlatform.Set("PLAT_GTK", "1");
	propsPlatform.Set("PLAT_UNIX", "1");
	propsPlatform.Set("PLAT_HAIKU", "1");

	ReadEnvironment();

	pathAbbreviations = GetAbbrevPropertiesFileName();

	ReadGlobalPropFile();
	ReadAbbrevPropFile();
}

void SciTEHaiku::Grep(const std::vector<GUI::gui_string> &args) {
	ProcessCommandLine(args, 0);
}

void SciTEHaiku::WarnUser(int) {
	beep();
}

FilePath SciTEHaiku::GetSciteDefaultHome() {
	const char *where = getenv("SciTE_HOME");
	if (where)
		return FilePath(where);
	// The global property files are installed next to the program.
	return FilePath(ExecutablePath()).Directory();
}

FilePath SciTEHaiku::GetDefaultDirectory() {
	return GetSciteDefaultHome();
}

FilePath SciTEHaiku::GetSciteUserHome() {
	const char *where = getenv("SciTE_USERHOME");
	if (!where)
		where = getenv("SciTE_HOME");
	if (where)
		return FilePath(where);
	const char *home = getenv("HOME");
	std::string settings = std::string(home ? home : "/boot/home") + "/config/settings/SciTE";
	mkdir(settings.c_str(), 0755);
	return FilePath(settings);
}

// ---------------------------------------------------------------- Menus

std::string SciTEHaiku::Translate(const char *label) {
	return CleanLabel(localiser.Text(label).c_str());
}

void SciTEHaiku::Attach(MenuEntry &entry) {
	// The position is the number of visible entries before this one in the menu.
	int32 index = 0;
	for (const MenuEntry &other : menuEntries) {
		if (&other == &entry)
			break;
		if (other.menu == entry.menu && other.visible)
			index++;
	}
	entry.menu->AddItem(entry.item, std::min(index, entry.menu->CountItems()));
	if (window)
		entry.item->SetTarget(window);
}

BMenu *SciTEHaiku::AddSubMenu(BMenu *parent, const char *label) {
	BMenu *menu = new BMenu(Translate(label).c_str());
	BMenuItem *item = new BMenuItem(menu);
	menuEntries.push_back({parent, item, 0, true, 0});
	parent->AddItem(item);
	return menu;
}

void SciTEHaiku::AddItem(BMenu *menu, const char *label, int cmd, const char *accelerator, bool visible) {
	BMessage *message = new BMessage(msgCommand);
	message->AddInt32("id", cmd);
	char shortcut = 0;
	uint32 mods = 0;
	std::string text = label[0] ? Translate(label) : std::string("-");
	if (accelerator) {
		std::string key = accelerator;
		if (RemoveStringOnce(key, "Shift+"))
			mods |= B_SHIFT_KEY;
		const bool ctrl = RemoveStringOnce(key, "Ctrl+");
		if (ctrl && key.length() == 1) {
			shortcut = key[0];
		} else {
			// BMenuItem only draws command key shortcuts: show the others in the label.
			text += "   (";
			text += accelerator;
			text += ")";
			mods = 0;
		}
	}
	BMenuItem *item = new BMenuItem(text.c_str(), message, shortcut, mods);
	menuEntries.push_back({menu, item, cmd, visible, 0});
	if (visible)
		menu->AddItem(item);
}

void SciTEHaiku::AddSeparator(BMenu *menu, int id, bool visible) {
	BMenuItem *item = new BSeparatorItem();
	menuEntries.push_back({menu, item, id, visible, 0});
	if (visible)
		menu->AddItem(item);
}

SciTEHaiku::MenuEntry *SciTEHaiku::FindEntry(int id) {
	if (id) {
		for (MenuEntry &entry : menuEntries) {
			if (entry.id == id)
				return &entry;
		}
	}
	return nullptr;
}

void SciTEHaiku::CreateMenu() {
	auto top = [this](const char *label) {
		BMenu *menu = new BMenu(Translate(label).c_str());
		menuBar->AddItem(menu);
		return menu;
	};

	BMenu *file = top("File");
	AddItem(file, "New", IDM_NEW, "Ctrl+N");
	AddItem(file, "Open...", IDM_OPEN, "Ctrl+O");
	AddItem(file, "Open Selected Filename", IDM_OPENSELECTED, "Shift+Ctrl+O");
	AddItem(file, "Revert", IDM_REVERT, "Ctrl+R");
	AddItem(file, "Close", IDM_CLOSE, "Ctrl+W");
	AddItem(file, "Save", IDM_SAVE, "Ctrl+S");
	AddItem(file, "Save As...", IDM_SAVEAS, "Shift+Ctrl+S");
	AddItem(file, "Save a Copy...", IDM_SAVEACOPY, "Shift+Ctrl+P");
	AddItem(file, "Copy Path", IDM_COPYPATH);
	BMenu *encoding = AddSubMenu(file, "Encoding");
	AddItem(encoding, "Code Page Property", IDM_ENCODING_DEFAULT);
	AddItem(encoding, "UTF-16 Big Endian", IDM_ENCODING_UCS2BE);
	AddItem(encoding, "UTF-16 Little Endian", IDM_ENCODING_UCS2LE);
	AddItem(encoding, "UTF-8 with BOM", IDM_ENCODING_UTF8);
	AddItem(encoding, "UTF-8", IDM_ENCODING_UCOOKIE);
	BMenu *exportMenu = AddSubMenu(file, "Export");
	AddItem(exportMenu, "As HTML...", IDM_SAVEASHTML);
	AddItem(exportMenu, "As RTF...", IDM_SAVEASRTF);
	AddItem(exportMenu, "As PDF...", IDM_SAVEASPDF);
	AddItem(exportMenu, "As LaTeX...", IDM_SAVEASTEX);
	AddItem(exportMenu, "As XML...", IDM_SAVEASXML);
	AddSeparator(file);
	AddItem(file, "Page Setup...", IDM_PRINTSETUP);
	AddItem(file, "Print...", IDM_PRINT, "Ctrl+P");
	AddSeparator(file);
	AddItem(file, "Load Session...", IDM_LOADSESSION);
	AddItem(file, "Save Session...", IDM_SAVESESSION);
	AddSeparator(file, IDM_MRU_SEP, false);
	for (int i = 0; i < fileStackMax; i++)
		AddItem(file, "", fileStackCmdID + i, nullptr, false);
	AddSeparator(file);
	AddItem(file, "Exit", IDM_QUIT, "Ctrl+Q");

	BMenu *edit = top("Edit");
	AddItem(edit, "Undo", IDM_UNDO, "Ctrl+Z");
	AddItem(edit, "Redo", IDM_REDO, "Ctrl+Y");
	AddSeparator(edit);
	AddItem(edit, "Cut", IDM_CUT, "Ctrl+X");
	AddItem(edit, "Copy", IDM_COPY, "Ctrl+C");
	AddItem(edit, "Paste", IDM_PASTE, "Ctrl+V");
	AddItem(edit, "Duplicate", IDM_DUPLICATE, "Ctrl+D");
	AddItem(edit, "Delete", IDM_CLEAR);
	AddItem(edit, "Select All", IDM_SELECTALL, "Ctrl+A");
	AddSeparator(edit);
	AddItem(edit, "Match Brace", IDM_MATCHBRACE, "Ctrl+E");
	AddItem(edit, "Select to Brace", IDM_SELECTTOBRACE, "Shift+Ctrl+E");
	AddItem(edit, "Show Calltip", IDM_SHOWCALLTIP, "Shift+Ctrl+Space");
	AddItem(edit, "Complete Symbol", IDM_COMPLETE, "Ctrl+I");
	AddItem(edit, "Complete Word", IDM_COMPLETEWORD, "Ctrl+Enter");
	AddItem(edit, "Expand Abbreviation", IDM_ABBREV, "Ctrl+B");
	AddItem(edit, "Insert Abbreviation", IDM_INS_ABBREV, "Shift+Ctrl+R");
	AddItem(edit, "Block Comment or Uncomment", IDM_BLOCK_COMMENT, "Control+Q");
	AddItem(edit, "Box Comment", IDM_BOX_COMMENT, "Shift+Ctrl+B");
	AddItem(edit, "Stream Comment", IDM_STREAM_COMMENT, "Shift+Ctrl+Q");
	AddItem(edit, "Make Selection Uppercase", IDM_UPRCASE, "Ctrl+Alt+U");
	AddItem(edit, "Make Selection Lowercase", IDM_LWRCASE, "Ctrl+U");
	AddItem(edit, "Reverse Selected Lines", IDM_LINEREVERSE);
	BMenu *paragraph = AddSubMenu(edit, "Paragraph");
	AddItem(paragraph, "Join", IDM_JOIN);
	AddItem(paragraph, "Split", IDM_SPLIT);

	BMenu *search = top("Search");
	AddItem(search, "Find...", IDM_FIND, "Ctrl+F");
	AddItem(search, "Find Next", IDM_FINDNEXT, "F3");
	AddItem(search, "Find Previous", IDM_FINDNEXTBACK, "Shift+F3");
	AddItem(search, "Find in Files...", IDM_FINDINFILES, "Shift+Ctrl+F");
	AddItem(search, "Replace...", IDM_REPLACE, "Ctrl+H");
	AddItem(search, "Incremental Search", IDM_INCSEARCH, "Ctrl+Alt+I");
	AddItem(search, "Filter", IDM_FILTER, "Ctrl+Alt+F");
	AddItem(search, "Selection Add Next", IDM_SELECTIONADDNEXT, "Shift+Ctrl+D");
	AddItem(search, "Selection Add Each", IDM_SELECTIONADDEACH);
	AddSeparator(search);
	AddItem(search, "Go To...", IDM_GOTO, "Ctrl+G");
	AddItem(search, "Next Bookmark", IDM_BOOKMARK_NEXT, "F2");
	AddItem(search, "Previous Bookmark", IDM_BOOKMARK_PREV, "Shift+F2");
	AddItem(search, "Toggle Bookmark", IDM_BOOKMARK_TOGGLE, "Ctrl+F2");
	AddItem(search, "Clear All Bookmarks", IDM_BOOKMARK_CLEARALL);
	AddItem(search, "Select All Bookmarks", IDM_BOOKMARK_SELECT_ALL);

	BMenu *view = top("View");
	AddItem(view, "Toggle current fold", IDM_EXPAND);
	AddItem(view, "Toggle all folds", IDM_TOGGLE_FOLDALL);
	AddSeparator(view);
	AddItem(view, "Full Screen", IDM_FULLSCREEN, "F11");
	AddItem(view, "Tool Bar", IDM_VIEWTOOLBAR);
	AddItem(view, "Tab Bar", IDM_VIEWTABBAR);
	AddItem(view, "Status Bar", IDM_VIEWSTATUSBAR);
	AddSeparator(view);
	AddItem(view, "Whitespace", IDM_VIEWSPACE, "Shift+Ctrl+A");
	AddItem(view, "End of Line", IDM_VIEWEOL, "Shift+Ctrl+N");
	AddItem(view, "Indentation Guides", IDM_VIEWGUIDES);
	AddItem(view, "Line Numbers", IDM_LINENUMBERMARGIN);
	AddItem(view, "Margin", IDM_SELMARGIN);
	AddItem(view, "Fold Margin", IDM_FOLDMARGIN);
	AddItem(view, "Output", IDM_TOGGLEOUTPUT, "F8");
	AddItem(view, "Parameters", IDM_TOGGLEPARAMETERS);

	toolsMenu = top("Tools");
	AddItem(toolsMenu, "Compile", IDM_COMPILE, "Ctrl+F7");
	AddItem(toolsMenu, "Build", IDM_BUILD, "F7");
	AddItem(toolsMenu, "Clean", IDM_CLEAN, "Shift+F7");
	AddItem(toolsMenu, "Go", IDM_GO, "F5");
	for (int i = 0; i < toolMax; i++)
		AddItem(toolsMenu, "", IDM_TOOLS + i, nullptr, false);
	AddItem(toolsMenu, "Stop Executing", IDM_STOPEXECUTE, "Ctrl+.");
	AddSeparator(toolsMenu);
	AddItem(toolsMenu, "Next Message", IDM_NEXTMSG, "F4");
	AddItem(toolsMenu, "Previous Message", IDM_PREVMSG, "Shift+F4");
	AddItem(toolsMenu, "Clear Output", IDM_CLEAROUTPUT, "Shift+F5");
	AddItem(toolsMenu, "Switch Pane", IDM_SWITCHPANE, "Ctrl+F6");

	BMenu *options = top("Options");
	AddItem(options, "Vertical Split", IDM_SPLITVERTICAL);
	AddItem(options, "Wrap", IDM_WRAP);
	AddItem(options, "Wrap Output", IDM_WRAPOUTPUT);
	AddItem(options, "Read-Only", IDM_READONLY);
	AddSeparator(options);
	BMenu *eol = AddSubMenu(options, "Line End Characters");
	AddItem(eol, "CR + LF", IDM_EOL_CRLF);
	AddItem(eol, "CR", IDM_EOL_CR);
	AddItem(eol, "LF", IDM_EOL_LF);
	AddItem(options, "Convert Line End Characters", IDM_EOL_CONVERT);
	AddSeparator(options);
	AddItem(options, "Change Indentation Settings", IDM_TABSIZE, "Shift+Ctrl+I");
	AddItem(options, "Use Monospaced Font", IDM_MONOFONT, "Ctrl+F11");
	AddSeparator(options);
	AddItem(options, "Open Local Options File", IDM_OPENLOCALPROPERTIES);
	AddItem(options, "Open Directory Options File", IDM_OPENDIRECTORYPROPERTIES);
	AddItem(options, "Open User Options File", IDM_OPENUSERPROPERTIES);
	AddItem(options, "Open Global Options File", IDM_OPENGLOBALPROPERTIES);
	AddItem(options, "Open Abbreviations File", IDM_OPENABBREVPROPERTIES);
	AddItem(options, "Open Lua Startup Script", IDM_OPENLUAEXTERNALFILE);
	AddSeparator(options);
	BMenu *editProperties = AddSubMenu(options, "Edit Properties");
	for (int i = 0; i < importMax; i++)
		AddItem(editProperties, "", importCmdID + i, nullptr, false);

	BMenu *languageList = top("Language");
	for (int i = 0; i < 100; i++)
		AddItem(languageList, "", languageCmdID + i, nullptr, false);

	BMenu *buffersList = top("Buffers");
	AddItem(buffersList, "Previous", IDM_PREVFILE, "Shift+F6");
	AddItem(buffersList, "Next", IDM_NEXTFILE, "F6");
	AddItem(buffersList, "Close All", IDM_CLOSEALL);
	AddItem(buffersList, "Save All", IDM_SAVEALL);
	AddSeparator(buffersList);
	for (int i = 0; i < bufferMax; i++)
		AddItem(buffersList, "", bufferCmdID + i, nullptr, false);

	BMenu *help = top("Help");
	AddItem(help, "Help", IDM_HELP, "F1");
	AddItem(help, "SciTE Help", IDM_HELP_SCITE);
	AddItem(help, "About SciTE", IDM_ABOUT);
}

void SciTEHaiku::SetMenuItem(int, int, int itemID, const char *text, const char *mnemonic) {
	MenuEntry *entry = FindEntry(itemID);
	if (!entry)
		return;
	if (text && *text) {
		std::string label = CleanLabel(text);
		entry->key = 0;
		if (mnemonic && *mnemonic) {
			entry->key = SciTEKeys::ParseKeyCode(mnemonic);
			label += "   (";
			label += mnemonic;
			label += ")";
		}
		entry->item->SetLabel(label.c_str());
	}
	if (!entry->visible) {
		entry->visible = true;
		Attach(*entry);
	}
}

void SciTEHaiku::DestroyMenuItem(int, int itemID) noexcept {
	MenuEntry *entry = FindEntry(itemID);
	if (entry && entry->visible) {
		entry->menu->RemoveItem(entry->item);
		entry->visible = false;
		entry->key = 0;
	}
}

void SciTEHaiku::CheckAMenuItem(int wIDCheckItem, bool val) {
	if (MenuEntry *entry = FindEntry(wIDCheckItem))
		entry->item->SetMarked(val);
}

void SciTEHaiku::EnableAMenuItem(int wIDCheckItem, bool val) {
	if (MenuEntry *entry = FindEntry(wIDCheckItem))
		entry->item->SetEnabled(val);
}

void SciTEHaiku::CheckMenus() {
	SciTEBase::CheckMenus();

	CheckAMenuItem(IDM_EOL_CRLF, wEditor.EOLMode() == SA::EndOfLine::CrLf);
	CheckAMenuItem(IDM_EOL_CR, wEditor.EOLMode() == SA::EndOfLine::Cr);
	CheckAMenuItem(IDM_EOL_LF, wEditor.EOLMode() == SA::EndOfLine::Lf);

	CheckAMenuItem(IDM_ENCODING_DEFAULT, CurrentBuffer()->unicodeMode == UniMode::uni8Bit);
	CheckAMenuItem(IDM_ENCODING_UCS2BE, CurrentBuffer()->unicodeMode == UniMode::uni16BE);
	CheckAMenuItem(IDM_ENCODING_UCS2LE, CurrentBuffer()->unicodeMode == UniMode::uni16LE);
	CheckAMenuItem(IDM_ENCODING_UTF8, CurrentBuffer()->unicodeMode == UniMode::utf8);
	CheckAMenuItem(IDM_ENCODING_UCOOKIE, CurrentBuffer()->unicodeMode == UniMode::cookie);

	CheckAMenuItem(IDM_VIEWSTATUSBAR, sbVisible);
	CheckAMenuItem(IDM_VIEWTABBAR, tabVisible);

	EnableAMenuItem(IDM_FINDINFILES, !jobQueue.IsExecuting());

	toolBar->SetActionEnabled(msgTool + IDM_FINDINFILES, !jobQueue.IsExecuting());
	toolBar->SetActionEnabled(msgTool + IDM_COMPILE, !jobQueue.IsExecuting());
	toolBar->SetActionEnabled(msgTool + IDM_BUILD, !jobQueue.IsExecuting());
	toolBar->SetActionEnabled(msgTool + IDM_STOPEXECUTE, jobQueue.IsExecuting());
}

void SciTEHaiku::AddToPopUp(const char *label, int cmd, bool enabled) {
	BPopUpMenu *menu = static_cast<BPopUpMenu *>(popup.GetID());
	if (!label[0]) {
		menu->AddSeparatorItem();
		return;
	}
	BMessage *message = new BMessage(msgCommand);
	message->AddInt32("id", cmd);
	message->AddInt32("source", menuSource);
	BMenuItem *item = new BMenuItem(Translate(label).c_str(), message);
	item->SetEnabled(!cmd || enabled);
	menu->AddItem(item);
}

void SciTEHaiku::ShowContextMenu(SciView *view, BPoint screenWhere) {
	menuSource = (view == viewEditor) ? IDM_SRCWIN : IDM_RUNWIN;
	GUI::ScintillaWindow &source = (view == viewEditor) ? wEditor : wOutput;
	view->MakeFocus(true);
	SetPaneFocus(view == viewEditor);
	const BPoint local = view->ConvertFromScreen(screenWhere);
	ContextMenu(source, GUI::Point(static_cast<int>(screenWhere.x), static_cast<int>(screenWhere.y)),
		GUI::Point(static_cast<int>(local.x), static_cast<int>(local.y)), wSciTE);
	menuSource = 0;
}

// ---------------------------------------------------------------- User interface

void SciTEHaiku::CreateUI() {
	CreateBuffers();

	const int useDefault = 0x10000000;
	int left = props.GetInt("position.left", useDefault);
	int top = props.GetInt("position.top", useDefault);
	int width = props.GetInt("position.width", useDefault);
	int height = props.GetInt("position.height", useDefault);
	if (props.GetInt("save.position")) {
		left = propsSession.GetInt("position.left", useDefault);
		top = propsSession.GetInt("position.top", useDefault);
		width = propsSession.GetInt("position.width", useDefault);
		height = propsSession.GetInt("position.height", useDefault);
	}
	const BRect screen = BScreen().Frame();
	if (width == useDefault || width <= 0)
		width = std::min(900, static_cast<int>(screen.Width()) - 100);
	if (height == useDefault || height <= 0)
		height = std::min(700, static_cast<int>(screen.Height()) - 100);
	if (left == useDefault)
		left = (static_cast<int>(screen.Width()) - width) / 2;
	if (top == useDefault)
		top = (static_cast<int>(screen.Height()) - height) / 2;

	window = new MainWindow(BRect(left, top, left + width, top + height), this);
	root = new RootView(window->Bounds(), this);
	window->AddChild(root);

	menuBar = new BMenuBar(BRect(0, 0, width, 20), "menubar");
	CreateMenu();
	root->AddChild(menuBar);
	for (const MenuEntry &entry : menuEntries)
		entry.item->SetTarget(window);

	toolBar = CreateToolBar(window, [this](const char *label) { return Translate(label); });
	toolBar->Hide();
	root->AddChild(toolBar);
	tabBar = new TabBar(this);
	root->AddChild(tabBar);
	content = new BView(BRect(0, 0, width, height), "content", B_FOLLOW_NONE, 0);
	content->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	root->AddChild(content);
	statusBar = new BStringView(BRect(0, 0, width, 16), "status", "", B_FOLLOW_NONE);
	root->AddChild(statusBar);

	viewEditor = new SciView("editor", this);
	viewOutput = new SciView("output", this);
	splitBar = new SplitBar(this);
	content->AddChild(viewEditor);
	content->AddChild(splitBar);
	content->AddChild(viewOutput);

	wSciTE = static_cast<BView *>(root);
	wContent = content;
	wTabBar = static_cast<BView *>(tabBar);
	wStatusBar = static_cast<BView *>(statusBar);
	wEditor.SetScintilla(static_cast<BView *>(viewEditor));
	wOutput.SetScintilla(static_cast<BView *>(viewOutput));
	wEditor.SetIdentifier(IDM_SRCWIN);
	wOutput.SetIdentifier(IDM_RUNWIN);
	wEditor.UsePopUp(SA::PopUp::Never);
	wOutput.UsePopUp(SA::PopUp::Never);

	tbVisible = false;
	tabVisible = false;
	sbVisible = false;
	heightBar = 6;
	splitVertical = props.GetInt("split.vertical", 0);
	wOutput.SetMarginWidthN(1, 0);

	ready = true;
	ReadPropertiesInitial();
	Layout();
	UIAvailable();
}

void SciTEHaiku::Start(const std::vector<GUI::gui_string> &args) {
	if (props.GetInt("save.session") || props.GetInt("save.position") || props.GetInt("save.recent")) {
		LoadSessionFile("");
	}
	ProcessCommandLine(args, 1);
	CheckMenus();
	SizeSubWindows();
	viewEditor->MakeFocus(true);
}

// Place the menu bar, tab bar, content and status bar inside the window.
void SciTEHaiku::Layout() {
	if (!statusBar)
		return;
	const float width = root->Bounds().Width();
	const float height = root->Bounds().Height();

	float menuWidth = 0;
	float menuHeight = 0;
	menuBar->GetPreferredSize(&menuWidth, &menuHeight);
	menuBar->MoveTo(0, 0);
	menuBar->ResizeTo(width, menuHeight);
	float y = menuHeight + 1;

	if (!toolBar->IsHidden(toolBar)) {
		const float toolHeight = ceilf(toolBar->MinSize().height);
		toolBar->MoveTo(0, y);
		toolBar->ResizeTo(width, toolHeight);
		y += toolHeight + 1;
	}

	if (!tabBar->IsHidden(tabBar)) {
		font_height fh;
		tabBar->GetFontHeight(&fh);
		const float tabHeight = ceilf(fh.ascent + fh.descent) + 10;
		tabBar->MoveTo(0, y);
		tabBar->ResizeTo(width, tabHeight);
		y += tabHeight + 1;
	}

	float bottom = height;
	if (!statusBar->IsHidden(statusBar)) {
		float w = 0;
		float statusHeight = 0;
		statusBar->GetPreferredSize(&w, &statusHeight);
		statusBar->MoveTo(6, height - statusHeight);
		// Leave room for the resize corner.
		statusBar->ResizeTo(width - 24, statusHeight);
		bottom = height - statusHeight - 1;
	}

	content->MoveTo(0, y);
	content->ResizeTo(width, std::max(0.0f, bottom - y));
	SizeContentWindows();
}

void SciTEHaiku::SizeContentWindows() {
	const int width = static_cast<int>(content->Bounds().Width()) + 1;
	const int height = static_cast<int>(content->Bounds().Height()) + 1;
	const int total = splitVertical ? width : height;
	const int maximum = std::max(0, total - heightBar);
	heightOutput = std::clamp(heightOutput, 0, maximum);

	GUI::Window wBar;
	wBar = static_cast<BView *>(splitBar);
	GUI::Window wEdit;
	wEdit = static_cast<BView *>(viewEditor);
	GUI::Window wOut;
	wOut = static_cast<BView *>(viewOutput);

	const bool showOutput = heightOutput > 0;
	// The split bar stays when the output pane is closed, to drag it open.
	const int sizeEditor = std::max(0, total - heightOutput - heightBar);
	const bool showEditor = sizeEditor > 0;
	if (splitVertical) {
		wEdit.SetPosition(GUI::Rectangle(0, 0, std::max(1, sizeEditor), height));
		wBar.SetPosition(GUI::Rectangle(sizeEditor, 0, sizeEditor + heightBar, height));
		wOut.SetPosition(GUI::Rectangle(sizeEditor + heightBar, 0, sizeEditor + heightBar + std::max(1, heightOutput), height));
	} else {
		wEdit.SetPosition(GUI::Rectangle(0, 0, width, std::max(1, sizeEditor)));
		wBar.SetPosition(GUI::Rectangle(0, sizeEditor, width, sizeEditor + heightBar));
		wOut.SetPosition(GUI::Rectangle(0, sizeEditor + heightBar, width, sizeEditor + heightBar + std::max(1, heightOutput)));
	}
	wEdit.Show(showEditor);
	wOut.Show(showOutput);

	// Make sure the focus is somewhere visible.
	if (!showEditor && showOutput)
		viewOutput->MakeFocus(true);
	else if (!showOutput && wOut.HasFocus())
		viewEditor->MakeFocus(true);
}

void SciTEHaiku::SizeSubWindows() {
	Layout();
}

void SciTEHaiku::MoveSplit(BPoint screenWhere) {
	const BPoint where = content->ConvertFromScreen(screenWhere);
	const int total = static_cast<int>(splitVertical ? content->Bounds().Width() : content->Bounds().Height()) + 1;
	int size = total - static_cast<int>(splitVertical ? where.x : where.y) - heightBar / 2;
	if (size < 20)
		size = 0;
	else if (size > total - 20)
		size = total;
	heightOutput = size;
	SizeContentWindows();
}

void SciTEHaiku::ShowToolBar() {
	if (tbVisible == toolBar->IsHidden(toolBar)) {
		if (tbVisible)
			toolBar->Show();
		else
			toolBar->Hide();
	}
	Layout();
}

void SciTEHaiku::ShowTabBar() {
	wTabBar.Show(tabVisible && (!tabHideOne || buffers.length > 1) && buffers.size() > 1);
	Layout();
}

void SciTEHaiku::ShowStatusBar() {
	wStatusBar.Show(sbVisible);
	Layout();
}

void SciTEHaiku::SetStatusBarText(const char *s) {
	statusBar->SetText(s);
}

void SciTEHaiku::TabInsert(int index, const GUI::gui_char *title) {
	const std::string label = CleanLabel(title);
	tabBar->titles.insert(tabBar->titles.begin() + std::min<size_t>(index, tabBar->titles.size()), label);
	tabBar->Invalidate();
}

void SciTEHaiku::TabSelect(int index) {
	tabBar->selected = index;
	tabBar->Invalidate();
}

void SciTEHaiku::RemoveAllTabs() {
	tabBar->titles.clear();
	tabBar->Invalidate();
}

void SciTEHaiku::GetWindowPosition(int *left, int *top, int *width, int *height, int *maximize) {
	const BRect frame = window->Frame();
	*left = static_cast<int>(frame.left);
	*top = static_cast<int>(frame.top);
	*width = static_cast<int>(frame.Width());
	*height = static_cast<int>(frame.Height());
	*maximize = 0;
}

void SciTEHaiku::ActivateWindow(const char *) {
	window->Activate();
}

void SciTEHaiku::ReadPropertiesInitial() {
	SciTEBase::ReadPropertiesInitial();
	ShowToolBar();
	ShowTabBar();
	ShowStatusBar();
}

void SciTEHaiku::ReadProperties() {
	SciTEBase::ReadProperties();
	CheckMenus();
	// Needed here to handle tabbar.hide.one properly.
	ShowTabBar();
}

void SciTEHaiku::Notify(SCNotification *notification) {
	if (notification->nmhdr.idFrom == IDM_SRCWIN) {
		if (static_cast<SA::Notification>(notification->nmhdr.code) == SA::Notification::URIDropped)
			return;
	}
	SciTEBase::Notify(notification);
}

// ---------------------------------------------------------------- Commands and keys

void SciTEHaiku::Command(int cmdID) {
	switch (cmdID) {

	case IDM_FULLSCREEN:
		fullScreen = !fullScreen;
		if (fullScreen) {
			frameBeforeFullScreen = window->Frame();
			const BRect screen = BScreen(window).Frame();
			window->SetLook(B_NO_BORDER_WINDOW_LOOK);
			window->MoveTo(screen.LeftTop());
			window->ResizeTo(screen.Width(), screen.Height());
		} else {
			window->SetLook(B_DOCUMENT_WINDOW_LOOK);
			window->MoveTo(frameBeforeFullScreen.LeftTop());
			window->ResizeTo(frameBeforeFullScreen.Width(), frameBeforeFullScreen.Height());
		}
		CheckMenus();
		break;

	default:
		SciTEBase::MenuCommand(cmdID, menuSource);
		menuSource = 0;
	}
	// Changes to the document produce SCN_UPDATEUI which updates the status
	// bar but not too frequently.
	if (!mayClose)
		UpdateStatusBar(true);
}

bool SciTEHaiku::Key(BMessage *message) {
	if (!ready)
		return false;
	const int32 mods = message->GetInt32("modifiers", 0);
	const int32 rawChar = message->GetInt32("raw_char", 0);
	const int32 code = message->GetInt32("key", 0);
	const char *bytes = message->GetString("bytes", "");

	int keyval = 0;
	if (bytes[0] == B_FUNCTION_KEY) {
		if (code >= B_F1_KEY && code <= B_F12_KEY)
			keyval = keyF1 + (code - B_F1_KEY);
	} else {
		switch (rawChar) {
		case B_HOME: keyval = keyHome; break;
		case B_END: keyval = keyEnd; break;
		case B_PAGE_UP: keyval = keyPageUp; break;
		case B_PAGE_DOWN: keyval = keyPageDown; break;
		case B_LEFT_ARROW: keyval = keyLeft; break;
		case B_RIGHT_ARROW: keyval = keyRight; break;
		case B_UP_ARROW: keyval = keyUp; break;
		case B_DOWN_ARROW: keyval = keyDown; break;
		case B_INSERT: keyval = keyInsert; break;
		case B_DELETE: keyval = keyDelete; break;
		case B_ENTER: keyval = keyEnter; break;
		case B_TAB: keyval = keyTab; break;
		case B_ESCAPE: keyval = keyEscape; break;
		case B_BACKSPACE: keyval = keyBackspace; break;
		default:
			keyval = rawChar;
		}
	}
	if (!keyval)
		return false;

	const bool shift = mods & B_SHIFT_KEY;
	// Command is the usual Haiku shortcut key; Control works too.
	const bool ctrl = mods & (B_COMMAND_KEY | B_CONTROL_KEY);
	if (keyval >= 'a' && keyval <= 'z' && shift)
		keyval -= 'a' - 'A';

	const int cmodifiers = (shift ? SCMOD_SHIFT : 0) | (ctrl ? SCMOD_CTRL : 0);
	if (extender && extender->OnKey(keyval, cmodifiers))
		return true;

	const int modifiersCtrl = (shift ? modShift : 0) | (ctrl ? modCtrl : 0);
	// With the command key alone, also try the "Alt+" shortcuts of SciTE.
	const int modifiersAlt = (shift ? modShift : 0) | ((mods & B_COMMAND_KEY) ? modAlt : 0);
	const bool ctrlAlt = (mods & B_COMMAND_KEY) && (mods & B_CONTROL_KEY);
	const int modifiersCtrlAlt = modifiersCtrl | modAlt;
	auto matches = [&](long parsed) {
		// Command with Control stands for "Ctrl+Alt+".
		if (ctrlAlt)
			return SciTEKeys::MatchKeyCode(parsed, keyval, modifiersCtrlAlt);
		return SciTEKeys::MatchKeyCode(parsed, keyval, modifiersCtrl) ||
			((mods & B_COMMAND_KEY) && SciTEKeys::MatchKeyCode(parsed, keyval, modifiersAlt));
	};

	// Command+Q quits, as everywhere on Haiku (Control+Q comments).
	if ((mods & B_COMMAND_KEY) && !shift && keyval == 'q') {
		Command(IDM_QUIT);
		return true;
	}

	// User defined keys come first so they can override the menus.
	for (const ShortcutItem &scut : shortCutItemList) {
		if (matches(SciTEKeys::ParseKeyCode(scut.menuKey.c_str()))) {
			const int commandNum = SciTEBase::GetMenuCommandAsInt(scut.menuCommand);
			if (commandNum != -1) {
				if (commandNum < 2000)
					Command(commandNum);
				else
					PaneFocused().Call(static_cast<SA::Message>(commandNum));
				return true;
			}
		}
	}

	// Tools menu
	for (int toolItem = 0; toolItem < toolMax; ++toolItem) {
		const MenuEntry *entry = FindEntry(IDM_TOOLS + toolItem);
		if (entry && entry->visible && entry->key && matches(entry->key)) {
			Command(IDM_TOOLS + toolItem);
			return true;
		}
	}

	// Language menu
	for (size_t j = 0; j < languageMenu.size(); j++) {
		if (matches(SciTEKeys::ParseKeyCode(languageMenu[j].menuKey.c_str()))) {
			Command(IDM_LANGUAGE + static_cast<int>(j));
			return true;
		}
	}

	static const struct {
		const char *key;
		int cmd;
	} shortcuts[] = {
		{"Ctrl+n", IDM_NEW}, {"Ctrl+o", IDM_OPEN}, {"Ctrl+Shift+O", IDM_OPENSELECTED},
		{"Ctrl+r", IDM_REVERT}, {"Ctrl+w", IDM_CLOSE}, {"Ctrl+F4", IDM_CLOSE},
		{"Ctrl+s", IDM_SAVE}, {"Ctrl+Shift+S", IDM_SAVEAS}, {"Ctrl+Shift+P", IDM_SAVEACOPY},
		{"Ctrl+p", IDM_PRINT},
		{"Ctrl+q", IDM_BLOCK_COMMENT},
		{"Ctrl+z", IDM_UNDO}, {"Ctrl+y", IDM_REDO}, {"Ctrl+x", IDM_CUT}, {"Ctrl+c", IDM_COPY},
		{"Ctrl+v", IDM_PASTE}, {"Ctrl+d", IDM_DUPLICATE}, {"Ctrl+a", IDM_SELECTALL},
		{"Ctrl+e", IDM_MATCHBRACE}, {"Ctrl+Shift+E", IDM_SELECTTOBRACE},
		{"Ctrl+Shift+Space", IDM_SHOWCALLTIP}, {"Ctrl+i", IDM_COMPLETE},
		{"Ctrl+Enter", IDM_COMPLETEWORD}, {"Ctrl+b", IDM_ABBREV}, {"Ctrl+Shift+R", IDM_INS_ABBREV},
		{"Ctrl+Shift+B", IDM_BOX_COMMENT}, {"Ctrl+Shift+Q", IDM_STREAM_COMMENT},
		{"Ctrl+Alt+U", IDM_UPRCASE}, {"Ctrl+u", IDM_LWRCASE},
		{"Ctrl+f", IDM_FIND}, {"F3", IDM_FINDNEXT}, {"Shift+F3", IDM_FINDNEXTBACK},
		{"Ctrl+F3", IDM_FINDNEXTSEL}, {"Ctrl+Shift+F3", IDM_FINDNEXTBACKSEL},
		{"Ctrl+Shift+F", IDM_FINDINFILES}, {"Ctrl+h", IDM_REPLACE}, {"Ctrl+Alt+i", IDM_INCSEARCH},
		{"Ctrl+Alt+f", IDM_FILTER}, {"Ctrl+Shift+D", IDM_SELECTIONADDNEXT}, {"Ctrl+g", IDM_GOTO},
		{"F2", IDM_BOOKMARK_NEXT}, {"Shift+F2", IDM_BOOKMARK_PREV}, {"Ctrl+F2", IDM_BOOKMARK_TOGGLE},
		{"F11", IDM_FULLSCREEN}, {"Ctrl+Shift+A", IDM_VIEWSPACE}, {"Ctrl+Shift+N", IDM_VIEWEOL},
		{"F8", IDM_TOGGLEOUTPUT}, {"Ctrl+F7", IDM_COMPILE}, {"F7", IDM_BUILD}, {"Shift+F7", IDM_CLEAN},
		{"F5", IDM_GO}, {"Ctrl+.", IDM_STOPEXECUTE}, {"F4", IDM_NEXTMSG}, {"Shift+F4", IDM_PREVMSG},
		{"Shift+F5", IDM_CLEAROUTPUT}, {"Ctrl+F6", IDM_SWITCHPANE},
		{"Ctrl+Shift+I", IDM_TABSIZE}, {"Ctrl+F11", IDM_MONOFONT},
		{"F6", IDM_NEXTFILE}, {"Shift+F6", IDM_PREVFILE}, {"F1", IDM_HELP},
		{"Ctrl+Tab", IDM_NEXTFILESTACK}, {"Ctrl+Shift+Tab", IDM_PREVFILESTACK},
		{"Ctrl+j", IDM_PREVMATCHPPC}, {"Ctrl+Shift+J", IDM_SELECTTOPREVMATCHPPC},
		{"Ctrl+k", IDM_NEXTMATCHPPC}, {"Ctrl+Shift+K", IDM_SELECTTONEXTMATCHPPC},
		{"Ctrl+KeypadMultiply", IDM_EXPAND},
		{"Alt+F2", IDM_BOOKMARK_NEXT_SELECT}, {"Alt+Shift+F2", IDM_BOOKMARK_PREV_SELECT},
		{"Alt+1", IDM_BUFFER + 0}, {"Alt+2", IDM_BUFFER + 1}, {"Alt+3", IDM_BUFFER + 2},
		{"Alt+4", IDM_BUFFER + 3}, {"Alt+5", IDM_BUFFER + 4}, {"Alt+6", IDM_BUFFER + 5},
		{"Alt+7", IDM_BUFFER + 6}, {"Alt+8", IDM_BUFFER + 7}, {"Alt+9", IDM_BUFFER + 8},
		{"Alt+0", IDM_BUFFER + 9},
	};
	for (const auto &shortcut : shortcuts) {
		if (matches(SciTEKeys::ParseKeyCode(shortcut.key))) {
			Command(shortcut.cmd);
			return true;
		}
	}
	return false;
}

void SciTEHaiku::OpenRefs(BMessage *message) {
	entry_ref ref;
	for (int32 i = 0; message->FindRef("refs", i, &ref) == B_OK; i++) {
		BEntry entry(&ref, true);
		BPath path;
		if (entry.GetPath(&path) == B_OK)
			Open(FilePath(path.Path()));
	}
	window->Activate();
}

void SciTEHaiku::Message(BMessage *message) {
	if ((message->what & 0xffff0000) == msgTool) {
		Command(message->what - msgTool);
		return;
	}
	switch (message->what) {
	case msgCommand:
		menuSource = message->GetInt32("source", 0);
		Command(message->GetInt32("id", 0));
		break;
	case B_REFS_RECEIVED:
	case B_SIMPLE_DATA:
		OpenRefs(message);
		break;
	case msgTabClose:
		CloseTab(message->GetInt32("tab", 0));
		break;
	case msgTimer:
		if (timerMask && dialogsOnScreen == 0)
			OnTimer();
		break;
	case msgIdle:
		if (needIdle) {
			OnIdle();
			if (needIdle)
				window->PostMessage(msgIdle);
		}
		break;
	case msgWork: {
			void *worker = nullptr;
			message->FindPointer("worker", &worker);
			WorkerCommand(message->GetInt32("cmd", 0), static_cast<Worker *>(worker));
			// Quitting waits for background saves to finish.
			if (quitting && !buffers.SavingInBackground()) {
				mayClose = true;
				be_app->PostMessage(B_QUIT_REQUESTED);
			}
		}
		break;
	case msgOutput: {
			const void *data = nullptr;
			ssize_t length = 0;
			if (message->FindData("data", B_RAW_TYPE, &data, &length) == B_OK)
				ContinueExecute(static_cast<const char *>(data), length);
		}
		break;
	case msgExit:
		CommandExited(message->GetInt32("status", 0));
		break;
	case msgForm:
	case msgFormChanged:
		FormReply(message);
		break;
	}
}

// ---------------------------------------------------------------- Timers and threads

void SciTEHaiku::TimerStart(int mask) {
	const int maskNew = timerMask | mask;
	if (timerMask != maskNew) {
		if (timerMask == 0) {
			BMessage tick(msgTimer);
			timer.reset(new BMessageRunner(BMessenger(window), &tick, 1000000));
		}
		timerMask = maskNew;
	}
}

void SciTEHaiku::TimerEnd(int mask) noexcept {
	const int maskNew = timerMask & ~mask;
	if (timerMask != maskNew) {
		if (maskNew == 0)
			timer.reset();
		timerMask = maskNew;
	}
}

void SciTEHaiku::SetIdler(bool on) {
	if (needIdle != on) {
		needIdle = on;
		if (needIdle && window)
			window->PostMessage(msgIdle);
	}
}

void SciTEHaiku::PostOnMainThread(int cmd, Worker *pWorker) {
	BMessage message(msgWork);
	message.AddInt32("cmd", cmd);
	message.AddPointer("worker", pWorker);
	BMessenger(window).SendMessage(&message);
}

// ---------------------------------------------------------------- Files

bool SciTEHaiku::OpenDialog(const FilePath &directory, const GUI::gui_string &) {
	// The panel sends B_REFS_RECEIVED to the window.
	BEntry entry(directory.IsSet() ? directory.AsInternal() : ".");
	entry_ref ref;
	const bool haveRef = entry.GetRef(&ref) == B_OK;
	static BFilePanel *panel = nullptr;
	if (!panel)
		panel = new BFilePanel(B_OPEN_PANEL, new BMessenger(window), nullptr, B_FILE_NODE, true);
	if (haveRef)
		panel->SetPanelDirectory(&ref);
	panel->Show();
	return true;
}

// Show a save panel and wait for the answer.
bool SciTEHaiku::RunSavePanel(const FilePath &path, std::string &chosen) {
	Collector *collector = new Collector();
	BMessenger target(collector);
	BFilePanel *panel = new BFilePanel(B_SAVE_PANEL, &target, nullptr, 0, false);
	const FilePath directory = path.Directory();
	BEntry entry(directory.IsSet() ? directory.AsInternal() : ".");
	entry_ref ref;
	if (entry.GetRef(&ref) == B_OK)
		panel->SetPanelDirectory(&ref);
	if (!path.IsUntitled())
		panel->SetSaveText(path.Name().AsInternal());
	dialogsOnScreen++;
	panel->Show();
	collector->Wait(window);
	dialogsOnScreen--;

	bool result = false;
	entry_ref directoryRef;
	const char *name = nullptr;
	if (collector->reply.what == B_SAVE_REQUESTED &&
			collector->reply.FindRef("directory", &directoryRef) == B_OK &&
			collector->reply.FindString("name", &name) == B_OK) {
		BPath chosenPath(&directoryRef);
		chosenPath.Append(name);
		chosen = chosenPath.Path();
		result = true;
	}
	delete panel;
	collector->Lock();
	collector->Quit();
	return result;
}

bool SciTEHaiku::SaveAsDialog() {
	std::string chosen;
	if (!RunSavePanel(filePath.IsUntitled() ? filePath : SaveName(""), chosen))
		return false;
	// Checking that no other buffer refers to the same file name
	return SaveIfNotOpen(FilePath(chosen), true);
}

void SciTEHaiku::SaveAsXXX(const char *ext, const std::function<void(const FilePath &)> &save) {
	std::string chosen;
	if (RunSavePanel(*ext ? SaveName(ext) : filePath, chosen))
		save(FilePath(chosen));
}

void SciTEHaiku::SaveACopy() {
	SaveAsXXX("", [this](const FilePath &path) { SaveBuffer(path, sfNone); });
}

void SciTEHaiku::SaveAsHTML() {
	SaveAsXXX(".html", [this](const FilePath &path) { SaveToHTML(path); });
}

void SciTEHaiku::SaveAsRTF() {
	SaveAsXXX(".rtf", [this](const FilePath &path) { SaveToRTF(path); });
}

void SciTEHaiku::SaveAsPDF() {
	SaveAsXXX(".pdf", [this](const FilePath &path) { SaveToPDF(path); });
}

void SciTEHaiku::SaveAsTEX() {
	SaveAsXXX(".tex", [this](const FilePath &path) { SaveToTEX(path); });
}

void SciTEHaiku::SaveAsXML() {
	SaveAsXXX(".xml", [this](const FilePath &path) { SaveToXML(path); });
}

void SciTEHaiku::LoadSessionDialog() {
	const FormSpec spec{"Load Session", "", {{"Session file:", UserFilePath(GUI_TEXT("")).AsInternal()}}, {}, {"Load", "Cancel"}};
	const BMessage reply = RunModalForm(spec, window);
	if (reply.GetInt32("button", -1) == 0) {
		LoadSessionFile(reply.GetString("field", ""));
		RestoreSession();
	}
}

void SciTEHaiku::SaveSessionDialog() {
	std::string chosen;
	if (RunSavePanel(filePath, chosen))
		SaveSessionFile(chosen.c_str());
}

void SciTEHaiku::CopyPath() {
	if (be_clipboard->Lock()) {
		be_clipboard->Clear();
		const char *text = filePath.AsInternal();
		be_clipboard->Data()->AddData("text/plain", B_MIME_TYPE, text, strlen(text));
		be_clipboard->Commit();
		be_clipboard->Unlock();
	}
}

void SciTEHaiku::SetFileProperties(PropSetFile &ps) {
	char timeBuffer[200];

	const time_t timeNow = time(nullptr);
	strftime(timeBuffer, sizeof(timeBuffer), "%x", localtime(&timeNow));
	ps.Set("CurrentDate", timeBuffer);
	strftime(timeBuffer, sizeof(timeBuffer), "%X", localtime(&timeNow));
	ps.Set("CurrentTime", timeBuffer);

	const time_t timeFileModified = filePath.ModifiedTime();
	strftime(timeBuffer, sizeof(timeBuffer), "%x", localtime(&timeFileModified));
	ps.Set("FileDate", timeBuffer);
	strftime(timeBuffer, sizeof(timeBuffer), "%X", localtime(&timeFileModified));
	ps.Set("FileTime", timeBuffer);

	std::string fa;
	if (access(filePath.AsInternal(), W_OK))
		fa += "R";
	if (filePath.AsInternal()[0] == '.')
		fa += "H";
	ps.Set("FileAttr", fa);
}

// ---------------------------------------------------------------- Printing

void SciTEHaiku::PrintSetup() {
	BPrintJob job("SciTE");
	if (printSettings)
		job.SetSettings(new BMessage(*printSettings));	// The job owns its copy
	dialogsOnScreen++;
	const status_t status = job.ConfigPage();
	dialogsOnScreen--;
	if (status == B_OK)
		printSettings.reset(job.Settings());
}

// Modelled on SciTEWin::Print. Units are points: Haiku lays out pages at 72 dpi.
void SciTEHaiku::Print(bool showDialog) {
	RemoveFindMarks();
	const SA::Position length = wEditor.Length();
	if (!length)
		return;

	BPrintJob job(filePath.IsUntitled() ? "SciTE" : filePath.Name().AsInternal());
	dialogsOnScreen++;
	bool configured = true;
	if (printSettings)
		job.SetSettings(new BMessage(*printSettings));
	else
		configured = job.ConfigPage() == B_OK;
	if (configured && showDialog)
		configured = job.ConfigJob() == B_OK;
	dialogsOnScreen--;
	if (!configured)
		return;	// Cancelled, or no printer
	printSettings.reset(job.Settings());

	const BRect paper = job.PaperRect();
	const BRect printable = job.PrintableRect();

	// print.margins is left, right, top, bottom in hundredths of a millimetre.
	int margins[4] = {};
	sscanf(props.GetString("print.margins").c_str(), "%d,%d,%d,%d",
		&margins[0], &margins[1], &margins[2], &margins[3]);
	auto inside = [](int hundredths, float unprintable) {
		return std::max(0.0f, hundredths * 72.0f / 2540.0f - unprintable);
	};
	const float left = inside(margins[0], printable.left - paper.left);
	const float right = printable.Width() - inside(margins[1], paper.right - printable.right);
	float top = inside(margins[2], printable.top - paper.top);
	float bottom = printable.Height() - inside(margins[3], paper.bottom - printable.bottom);

	// Fonts of the header and footer.
	struct Band {
		std::string format;
		BFont font;
		rgb_color fore;
		float ascent = 0;
		float height = 0;
	};
	auto band = [this](const char *formatKey, const char *styleKey) {
		Band b;
		b.format = props.GetString(formatKey);
		const StyleDefinition style(props.GetString(styleKey));
		b.font = *be_plain_font;
		uint16 face = 0;
		if (style.IsBold())
			face |= B_BOLD_FACE;
		if (style.italics)
			face |= B_ITALIC_FACE;
		// The face first: an unknown family (Arial) leaves the font as it is.
		if (face)
			b.font.SetFace(face);
		if (style.specified & StyleDefinition::sdFont)
			b.font.SetFamilyAndFace(style.font.c_str(), face ? face : B_REGULAR_FACE);
		b.font.SetSize((style.specified & StyleDefinition::sdSize) ? style.size : 9);
		const SA::Colour fore = style.Fore();
		b.fore = make_color(fore & 0xff, (fore >> 8) & 0xff, (fore >> 16) & 0xff);
		font_height fh;
		b.font.GetHeight(&fh);
		b.ascent = ceilf(fh.ascent);
		b.height = ceilf(fh.ascent + fh.descent + fh.leading);
		return b;
	};
	const Band header = band("print.header.format", "print.header.style");
	const Band footer = band("print.footer.format", "print.footer.style");
	if (!header.format.empty())
		top += header.height * 1.5f;
	if (!footer.format.empty())
		bottom -= footer.height * 1.5f;

	PropSetFile propsPrint;
	propsPrint.superPS = &props;
	SetFileProperties(propsPrint);

	// A window which is never shown holds the view that draws the pages.
	BWindow *sheet = new BWindow(BRect(0, 0, printable.Width(), printable.Height()), "print",
		B_NO_BORDER_WINDOW_LOOK, B_NORMAL_WINDOW_FEEL, 0);
	PageView *page = new PageView(sheet->Bounds());
	sheet->AddChild(page);

	SA::RangeToFormatFull range {};
	range.hdc = static_cast<BView *>(page);
	range.hdcTarget = static_cast<BView *>(page);
	range.rc.left = static_cast<int>(left);
	range.rc.top = static_cast<int>(top);
	range.rc.right = static_cast<int>(right);
	range.rc.bottom = static_cast<int>(bottom);
	range.rcPage.right = static_cast<int>(printable.Width());
	range.rcPage.bottom = static_cast<int>(printable.Height());
	range.chrg.cpMax = length;

	auto drawBand = [&](const Band &b, const char *formatKey, float textTop, float ruleY) {
		const std::string text = propsPrint.GetExpandedString(formatKey);
		page->SetFont(&b.font);
		page->SetHighColor(b.fore);
		page->SetLowColor(make_color(255, 255, 255));
		page->DrawString(text.c_str(), BPoint(range.rc.left + 5, textTop + b.ascent));
		page->StrokeLine(BPoint(range.rc.left, ruleY), BPoint(range.rc.right, ruleY));
	};

	const int32 firstPage = std::max<int32>(1, job.FirstPage());
	const int32 lastPage = job.LastPage();
	job.BeginJob();
	int32 spooled = 0;
	SA::Position printed = 0;
	for (int32 pageNumber = 1; printed < length && pageNumber <= lastPage && job.CanContinue(); pageNumber++) {
		range.chrg.cpMin = printed;
		// Measure first, to know where the next page starts.
		const SA::Position next = wEditor.FormatRangeFull(false, &range);
		if (next <= printed)
			break;
		if (pageNumber >= firstPage) {
			propsPrint.Set("CurrentPage", std::to_string(pageNumber));
			page->paint = [&]() {
				if (!header.format.empty()) {
					drawBand(header, "print.header.format",
						range.rc.top - header.height * 1.5f, range.rc.top - header.height / 4);
				}
				wEditor.FormatRangeFull(true, &range);
				if (!footer.format.empty()) {
					drawBand(footer, "print.footer.format",
						range.rc.bottom + footer.height / 2, range.rc.bottom + footer.height / 4);
				}
			};
			job.DrawView(page, page->Bounds(), B_ORIGIN);
			job.SpoolPage();
			spooled++;
		}
		printed = next;
	}
	wEditor.FormatRange(false, nullptr);
	if (spooled && job.CanContinue())
		job.CommitJob();
	else
		job.CancelJob();
	sheet->Lock();
	sheet->Quit();
}

// ---------------------------------------------------------------- Message boxes

SciTEBase::MessageBoxChoice SciTEHaiku::WindowMessageBox(GUI::Window &, const GUI::gui_string &msg, MessageBoxStyle style) {
	const bool yesNo = (style & 0xf) != mbsOK;
	const bool cancel = (style & 0xf) == mbsYesNoCancel;
	const std::string yes = Translate(yesNo ? "Yes" : "OK");
	const std::string no = Translate("No");
	const std::string cancelLabel = Translate("Cancel");

	// BAlert puts the first button on the left: Cancel, No, Yes.
	BAlert *alert;
	std::vector<MessageBoxChoice> choices;
	if (!yesNo) {
		alert = new BAlert(appName, msg.c_str(), yes.c_str(), nullptr, nullptr,
			B_WIDTH_AS_USUAL, B_INFO_ALERT);
		choices = {MessageBoxChoice::ok};
	} else if (cancel) {
		alert = new BAlert(appName, msg.c_str(), cancelLabel.c_str(), no.c_str(), yes.c_str(),
			B_WIDTH_AS_USUAL, B_WARNING_ALERT);
		choices = {MessageBoxChoice::cancel, MessageBoxChoice::no, MessageBoxChoice::yes};
		alert->SetShortcut(0, B_ESCAPE);
	} else {
		alert = new BAlert(appName, msg.c_str(), no.c_str(), yes.c_str(), nullptr,
			B_WIDTH_AS_USUAL, B_WARNING_ALERT);
		choices = {MessageBoxChoice::no, MessageBoxChoice::yes};
		alert->SetShortcut(0, B_ESCAPE);
	}
	dialogsOnScreen++;
	const int32 answer = alert->Go();
	dialogsOnScreen--;
	if (answer < 0 || answer >= static_cast<int32>(choices.size()))
		return MessageBoxChoice::cancel;
	return choices[answer];
}

void SciTEHaiku::FindMessageBox(const std::string &msg, const std::string *findItem) {
	const GUI::gui_string text = findItem ?
		LocaliseMessage(msg.c_str(), findItem->c_str()) : LocaliseMessage(msg.c_str());
	WindowMessageBox(wSciTE, text);
}

// The credits, shown by a Scintilla view as on the other platforms.
void SciTEHaiku::AboutDialog() {
	BWindow *about = new BWindow(BRect(0, 0, 10, 10), "About SciTE", B_TITLED_WINDOW_LOOK,
		B_MODAL_APP_WINDOW_FEEL, B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS | B_CLOSE_ON_ESCAPE);
	BScintillaView *credits = new BScintillaView("credits", 0, true, true, B_PLAIN_BORDER);
	credits->SetExplicitMinSize(BSize(520, 380));
	BButton *ok = new BButton("ok", "OK", new BMessage(B_QUIT_REQUESTED));
	BLayoutBuilder::Group<>(about, B_VERTICAL)
		.SetInsets(B_USE_WINDOW_SPACING)
		.Add(credits)
		.AddGroup(B_HORIZONTAL)
			.AddGlue()
			.Add(ok)
		.End();
	about->SetDefaultButton(ok);

	// Filled before Show(), while this thread still holds the new window.
	GUI::ScintillaWindow text;
	text.SetScintilla(static_cast<BView *>(credits));
	SetAboutMessage(text, "SciTE");
	text.SetReadOnly(true);
	about->CenterIn(window->Frame());
	about->Show();
}

void SciTEHaiku::QuitProgram() {
	if (SaveIfUnsureAll() != SaveResult::cancelled) {
		quitting = true;
		StopExecute();
		// If there are ongoing saves, wait for them to complete.
		if (!buffers.SavingInBackground()) {
			mayClose = true;
			be_app->PostMessage(B_QUIT_REQUESTED);
		}
	}
}

// ---------------------------------------------------------------- Dialogs

void SciTEHaiku::ShowForm(BMessenger &messenger, const FormSpec &spec, int kind) {
	if (messenger.IsValid()) {
		BLooper *looper = nullptr;
		messenger.Target(&looper);
		BWindow *form = dynamic_cast<BWindow *>(looper);
		if (form)
			form->Activate();
		return;
	}
	FormWindow *form = new FormWindow(spec, kind, BMessenger(window), window, false);
	messenger = BMessenger(form);
	form->Show();
}

void SciTEHaiku::CloseForm(BMessenger &messenger) {
	if (messenger.IsValid())
		messenger.SendMessage(B_QUIT_REQUESTED);
	messenger = BMessenger();
}

void SciTEHaiku::Find() {
	SelectionIntoFind();
	const FormSpec spec{"Find", "",
		{{Translate("Find what:"), findWhat}},
		{{Translate("Match whole word only"), wholeWord}, {Translate("Case sensitive"), matchCase},
		 {Translate("Regular expression"), regExp}, {Translate("Wrap around"), wrapFind},
		 {Translate("Transform backslash expressions"), unSlash}, {Translate("Reverse direction"), reverseFind}},
		{Translate("Find Next"), Translate("Mark All"), Translate("Cancel")}};
	CloseForm(dlgReplace);
	replacing = false;
	ShowForm(dlgFind, spec, formFind);
}

void SciTEHaiku::Replace() {
	SelectionIntoFind();
	FindReplace(true);
}

void SciTEHaiku::FindReplace(bool replace) {
	if (!replace) {
		Find();
		return;
	}
	const FormSpec spec{"Replace", "",
		{{Translate("Find what:"), findWhat}, {Translate("Replace with:"), replaceWhat}},
		{{Translate("Match whole word only"), wholeWord}, {Translate("Case sensitive"), matchCase},
		 {Translate("Regular expression"), regExp}, {Translate("Wrap around"), wrapFind},
		 {Translate("Transform backslash expressions"), unSlash}},
		{Translate("Find Next"), Translate("Replace"), Translate("Replace All"),
		 Translate("In Selection"), Translate("In Buffers")}};
	CloseForm(dlgFind);
	replacing = true;
	ShowForm(dlgReplace, spec, formReplace);
}

void SciTEHaiku::DestroyFindReplace() noexcept {
	CloseForm(dlgFind);
	CloseForm(dlgReplace);
}

void SciTEHaiku::FindIncrement() {
	const FormSpec spec{"Incremental Search", "",
		{{Translate("Find:"), ""}}, {}, {Translate("Find Next"), Translate("Close")}, true};
	ShowForm(dlgIncremental, spec, formIncremental);
}

void SciTEHaiku::Filter() {
	SelectionIntoFind();
	filterState = true;
	const FormSpec spec{"Filter", "",
		{{Translate("Filter:"), findWhat}},
		{{Translate("Match whole word only"), wholeWord}, {Translate("Case sensitive"), matchCase},
		 {Translate("Regular expression"), regExp}},
		{Translate("Close")}, true};
	ShowForm(dlgFilter, spec, formFilter);
	if (!findWhat.empty())
		FilterAll(true);
}

bool SciTEHaiku::FilterShowing() noexcept {
	return dlgFilter.IsValid();
}

void SciTEHaiku::FindInFiles() {
	SelectionIntoFind();
	props.Set("find.what", findWhat);

	FilePath findInDir = filePath.Directory().AbsolutePath();
	const std::string directory = props.GetString("find.in.directory");
	if (directory.length())
		findInDir = FilePath(directory.c_str());
	props.SetPath("find.directory", findInDir);

	std::string files = props.GetNewExpandString("find.files");
	const std::vector<std::string> remembered = memFiles.AsVector();
	if (!remembered.empty())
		files = remembered[0];

	const FormSpec spec{"Find in Files", "",
		{{Translate("Find what:"), findWhat}, {Translate("Files:"), files},
		 {Translate("Directory:"), findInDir.AsInternal()}},
		{{Translate("Match whole word only"), wholeWord}, {Translate("Case sensitive"), matchCase}},
		{Translate("Find"), Translate("Cancel")}};
	ShowForm(dlgFindInFiles, spec, formFindInFiles);
}

void SciTEHaiku::FormReply(BMessage *message) {
	const int kind = message->GetInt32("kind", 0);
	const int button = message->GetInt32("button", -1);
	const char *first = message->GetString("field", 0, "");
	const char *second = message->GetString("field", 1, "");
	const char *third = message->GetString("field", 2, "");
	auto check = [message](int i) { return message->GetBool("check", i, false); };

	switch (kind) {
	case formFind:
		if (button == 0 || button == 1) {
			SetFind(first);
			wholeWord = check(0);
			matchCase = check(1);
			regExp = check(2);
			wrapFind = check(3);
			unSlash = check(4);
			reverseFind = check(5);
			if (button == 1)
				MarkAll(MarkPurpose::withBookMarks);
			if (findWhat[0]) {
				const bool found = FindNext(reverseFind) >= 0;
				if (ShouldClose(found))
					CloseForm(dlgFind);
			}
		} else {
			CloseForm(dlgFind);
			UIClosed();
		}
		break;

	case formReplace:
		if (button >= 0) {
			SetFind(first);
			SetReplace(second);
			wholeWord = check(0);
			matchCase = check(1);
			regExp = check(2);
			wrapFind = check(3);
			unSlash = check(4);
			if (findWhat[0]) {
				switch (button) {
				case 0: FindNext(false); break;
				case 1: ReplaceOnce(); break;
				case 2: ReplaceAll(false); break;
				case 3: ReplaceAll(true); break;
				case 4: ReplaceInBuffers(); break;
				}
			}
		} else {
			dlgReplace = BMessenger();
			UIClosed();
		}
		break;

	case formFindInFiles:
		if (button == 0) {
			SetFind(first);
			wholeWord = check(0);
			matchCase = check(1);
			props.Set("find.directory", third);
			memDirectory.Insert(third);
			props.Set("find.files", second);
			memFiles.Insert(second);
			SetFindInFilesOptions();
			CloseForm(dlgFindInFiles);
			SelectionIntoProperties();
			std::string findCommand = props.GetNewExpandString("find.command");
			if (findCommand.empty()) {
				findCommand = "\"" + sciteExecutable + "\"";
				findCommand += " -grep ";
				findCommand += (wholeWord ? "w" : "~");
				findCommand += (matchCase ? "c" : "~");
				findCommand += props.GetInt("find.in.dot") ? "d" : "~";
				findCommand += props.GetInt("find.in.binary") ? "b" : "~";
				findCommand += " \"";
				findCommand += props.GetString("find.files");
				findCommand += "\" \"";
				findCommand += props.GetString("find.exclude");
				findCommand += "\" \"";
				findCommand += Slash(props.GetString("find.what"), true);
				findCommand += "\"";
			}
			AddCommand(findCommand, props.GetString("find.directory"), JobSubsystem::cli);
			if (jobQueue.HasCommandToRun())
				Execute();
		} else {
			CloseForm(dlgFindInFiles);
		}
		break;

	case formIncremental:
		if (message->what == msgFormChanged) {
			MoveBack();
			findWhat = first;
			wholeWord = false;
			if (FindHasText())
				FindNext(false, false);
		} else if (button == 0) {
			findWhat = first;
			if (FindHasText()) {
				FindNext(false, false);
				SetCaretAsStart();
			}
		} else {
			CloseForm(dlgIncremental);
			UIClosed();
		}
		break;

	case formFilter:
		if (message->what == msgFormChanged) {
			SetFind(first);
			wholeWord = check(0);
			matchCase = check(1);
			regExp = check(2);
			FilterAll(true);
		} else {
			CloseForm(dlgFilter);
			filterState = false;
			FilterAll(false);
			UIClosed();
		}
		break;
	}
}

void SciTEHaiku::GoLineDialog() {
	const FormSpec spec{"Go To", "",
		{{Translate("Go to line:"), std::to_string(GetCurrentLineNumber() + 1)}},
		{}, {Translate("Go To"), Translate("Cancel")}};
	const BMessage reply = RunModalForm(spec, window);
	if (reply.GetInt32("button", -1) == 0) {
		const SA::Line lineNo = atol(reply.GetString("field", ""));
		if (lineNo > 0)
			GotoLineEnsureVisible(lineNo - 1);
	}
}

void SciTEHaiku::AbbrevDialog() {
	const FormSpec spec{"Insert Abbreviation", "",
		{{Translate("Abbreviation:"), abbrevInsert}},
		{}, {Translate("Insert"), Translate("Cancel")}};
	const BMessage reply = RunModalForm(spec, window);
	if (reply.GetInt32("button", -1) == 0) {
		abbrevInsert = reply.GetString("field", "");
		PerformInsertAbbreviation();
	}
}

void SciTEHaiku::TabSizeDialog() {
	const FormSpec spec{"Indentation Settings", "",
		{{Translate("Tab Size:"), std::to_string(wEditor.TabWidth())},
		 {Translate("Indent Size:"), std::to_string(wEditor.Indent())}},
		{{Translate("Use Tabs"), wEditor.UseTabs()}},
		{Translate("OK"), Translate("Convert"), Translate("Cancel")}};
	const BMessage reply = RunModalForm(spec, window);
	const int button = reply.GetInt32("button", -1);
	if (button != 0 && button != 1)
		return;
	const int tabSize = atoi(reply.GetString("field", 0, ""));
	if (tabSize > 0)
		wEditor.SetTabWidth(tabSize);
	const int indentSize = atoi(reply.GetString("field", 1, ""));
	if (indentSize > 0)
		wEditor.SetIndent(indentSize);
	const bool useTabs = reply.GetBool("check", 0, false);
	wEditor.SetUseTabs(useTabs);
	if (button == 1)
		ConvertIndentation(tabSize, useTabs);
}

bool SciTEHaiku::ParametersOpen() {
	return false;
}

void SciTEHaiku::ParamGrab() {
}

bool SciTEHaiku::ParametersDialog(bool modal) {
	FormSpec spec{"Parameters", modal ? parameterisedCommand : std::string(), {}, {},
		{Translate(modal ? "Execute" : "Set"), Translate("Cancel")}};
	for (int param = 0; param < maxParam; param++) {
		const std::string name = std::to_string(param + 1);
		spec.fields.push_back({name + ":", props.GetString(name.c_str())});
	}
	const BMessage reply = RunModalForm(spec, window);
	if (reply.GetInt32("button", -1) != 0)
		return false;
	for (int param = 0; param < maxParam; param++) {
		props.Set(std::to_string(param + 1), reply.GetString("field", param, ""));
	}
	UpdateStatusBar(true);
	CheckMenus();
	return true;
}

// ---------------------------------------------------------------- Tools

namespace {

// Reads the output of a command and reports it to the window.
void ReadCommand(int fd, pid_t pid, BMessenger target) {
	char buffer[8192];
	int status = 0;
	bool exited = false;
	for (;;) {
		struct pollfd pfd = {fd, POLLIN, 0};
		const int ready = poll(&pfd, 1, 50);
		if (ready > 0) {
			const ssize_t count = read(fd, buffer, sizeof(buffer));
			if (count <= 0)
				break;
			BMessage message(msgOutput);
			message.AddData("data", B_RAW_TYPE, buffer, count);
			target.SendMessage(&message);
		} else if (exited) {
			// Finished, although a child process may still hold the pipe.
			break;
		} else {
			exited = waitpid(pid, &status, WNOHANG) == pid;
		}
	}
	close(fd);
	if (!exited)
		waitpid(pid, &status, 0);
	BMessage message(msgExit);
	message.AddInt32("status", status);
	target.SendMessage(&message);
}

}

void SciTEHaiku::Execute() {
	if (buffers.SavingInBackground())
		// May be saving a file used by the command so wait until all are saved.
		return;

	SciTEBase::Execute();
	if (!jobQueue.HasCommandToRun())
		return;

	commandTime.Duration(true);
	if (scrollOutput)
		wOutput.GotoPos(wOutput.TextLength());
	originalEnd = wOutput.CurrentPos();

	lastOutput.clear();
	lastFlags = jobQueue.jobQueue[icmd].flags;

	const Job &job = jobQueue.jobQueue[icmd];
	if (job.jobType != JobSubsystem::extension) {
		OutputAppendString(">");
		OutputAppendString(job.command.c_str());
		OutputAppendString("\n");
	}

	if (job.directory.IsSet())
		job.directory.SetWorkingDirectory();

	if (job.jobType == JobSubsystem::extension) {
		if (extender)
			extender->OnExecute(job.command.c_str());
		ExecuteNext();
		return;
	}

	const bool detached = job.jobType == JobSubsystem::shell;
	const std::string command = job.command;
	const std::string input = (job.flags & jobHasInput) ? job.input : std::string();
	int output[2] = {-1, -1};
	int in[2] = {-1, -1};
	if (!detached && (pipe(output) != 0 || pipe(in) != 0)) {
		OutputAppendString(">pipe failed\n");
		ResetExecution();
		return;
	}
	const pid_t pid = fork();
	if (pid == 0) {
		setpgid(0, 0);
		if (!detached) {
			dup2(in[0], 0);
			dup2(output[1], 1);
			dup2(output[1], 2);
			close(in[0]);
			close(in[1]);
			close(output[0]);
			close(output[1]);
		}
		signal(SIGPIPE, SIG_DFL);	// Ignored by SciTE, not by its tools
		execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char *>(nullptr));
		_exit(127);
	}
	if (!detached) {
		close(in[0]);
		close(output[1]);
	}
	if (pid < 0) {
		OutputAppendString(">fork failed\n");
		ResetExecution();
		return;
	}
	if (detached) {
		std::thread([pid] { waitpid(pid, nullptr, 0); }).detach();
		ExecuteNext();
		return;
	}
	// Feed the input from another thread so a large selection cannot block.
	std::thread([fd = in[1], input] {
		size_t written = 0;
		while (written < input.length()) {
			const ssize_t n = write(fd, input.c_str() + written, input.length() - written);
			if (n <= 0)
				break;
			written += n;
		}
		close(fd);
	}).detach();
	pidShell = pid;
	triedKill = false;
	std::thread(ReadCommand, output[0], pid, BMessenger(window)).detach();
}

void SciTEHaiku::ContinueExecute(const char *data, ssize_t length) {
	if (!(lastFlags & jobQuiet))
		OutputAppendString(std::string_view(data, length));
	lastOutput.append(data, length);
}

void SciTEHaiku::CommandExited(int status) {
	const int exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 0;
	std::string message = ">Exit code: " + std::to_string(exitCode);
	if (WIFSIGNALED(status))
		message += " Signal: " + std::to_string(WTERMSIG(status));
	if (jobQueue.TimeCommands())
		message += "    Time: " + StdStringFromDouble(commandTime.Duration(), 3);
	if ((lastFlags & jobRepSelYes) || ((lastFlags & jobRepSelAuto) && status == 0)) {
		const SA::Position start = wEditor.SelectionStart();
		wEditor.ReplaceSel(lastOutput.c_str());
		wEditor.SetSel(start, start + lastOutput.length());
	}
	message += "\n";
	OutputAppendString(message.c_str());
	// Move back to the start of this run so that F4 goes to its first error.
	if ((scrollOutput == 1) && returnOutputToCommand)
		wOutput.GotoPos(originalEnd);
	returnOutputToCommand = true;
	pidShell = 0;
	triedKill = false;
	if (status != 0)
		ResetExecution();
	else
		ExecuteNext();
}

void SciTEHaiku::ResetExecution() {
	icmd = 0;
	jobQueue.SetExecuting(false);
	if (needReadProperties)
		ReadProperties();
	CheckReload();
	CheckMenus();
	jobQueue.ClearJobs();
}

void SciTEHaiku::ExecuteNext() {
	icmd++;
	if (icmd < jobQueue.commandCurrent && icmd < jobQueue.commandMax)
		Execute();
	else
		ResetExecution();
}

void SciTEHaiku::StopExecute() {
	if (!triedKill && pidShell) {
		kill(-pidShell, SIGKILL);
		triedKill = true;
	}
}

// ---------------------------------------------------------------- main

namespace {

class SciTEApp : public BApplication {
public:
	SciTEApp(SciTEHaiku &scite_, const std::vector<GUI::gui_string> &args_) :
		BApplication(appSignature), scite(scite_), args(args_) {
	}
	void RefsReceived(BMessage *message) override {
		// Queued behind the initialisation message.
		BMessage forward(*message);
		scite.Window()->PostMessage(&forward);
	}
	SciTEHaiku &scite;
	std::vector<GUI::gui_string> args;
};

// Runs the second phase of start up in the window thread.
class Starter : public BMessageFilter {
public:
	Starter(SciTEHaiku &scite_, const std::vector<GUI::gui_string> &args_) :
		BMessageFilter(msgInit), scite(scite_), args(args_) {
	}
	filter_result Filter(BMessage *, BHandler **) override {
		scite.Start(args);
		return B_SKIP_MESSAGE;
	}
	SciTEHaiku &scite;
	std::vector<GUI::gui_string> args;
};

}

int main(int argc, char *argv[]) {
	signal(SIGPIPE, SIG_IGN);

#ifdef NO_EXTENSIONS
	Extension *extender = nullptr;
#else
	MultiplexExtension multiExtender;
	Extension *extender = &multiExtender;
#ifndef NO_LUA
	multiExtender.RegisterExtension(LuaExtension::Instance());
#endif
#endif

	const std::vector<GUI::gui_string> args(argv + 1, argv + argc);
	// Lexilla is the library installed next to the program.
	Lexilla::SetDefaultDirectory(FilePath(ExecutablePath()).Directory().AsInternal());

	// "Find in Files" runs the program again with -grep: no user interface,
	// ProcessCommandLine exits after the search.
	if (argc > 1 && strcmp(argv[1], "-grep") == 0) {
		SciTEHaiku grep(extender);
		grep.Grep(args);
		return 0;
	}

	SciTEApp app(*new SciTEHaiku(extender), args);
	SciTEHaiku &scite = app.scite;

	scite.Grep(args);	// Phase 0: command line switches
	scite.CreateUI();
	scite.Window()->AddCommonFilter(new Starter(scite, args));
	scite.Window()->PostMessage(msgInit);
	scite.Window()->Show();
	app.Run();
	return 0;
}

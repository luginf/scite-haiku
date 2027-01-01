// Test driver: sends commands, key strokes and dialog buttons to a running SciTE.
//   drive cmd <IDM>        menu command
//   drive type <text>      type into the focused view of the frontmost window
//   drive key <char> [mods] [keycode]
//   drive button <n>       press button n of the frontmost dialog
//   drive click <x> <y>    (not provided: use the commands above)
#include <Application.h>
#include <InterfaceDefs.h>
#include <Message.h>
#include <Messenger.h>
#include <Roster.h>
#include <PropertyInfo.h>
#include <String.h>
#include <MessengerPrivate.h>
#include <TokenSpace.h>
#include <Entry.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <WindowScreen.h>
#include <WindowInfo.h>

int main(int argc, char **argv) {
	BApplication self("application/x-vnd.scite-drive");
	if (argc > 1 && !strcmp(argv[1], "wake")) {
		// Moving the mouse dismisses the screen saver.
		set_mouse_position(700, 500);
		snooze(200000);
		set_mouse_position(720, 520);
		return 0;
	}
	status_t status = B_OK;
	BMessenger app("application/x-vnd.scintilla-SciTE", -1, &status);
	if (status != B_OK) {
		puts("SciTE is not running");
		return 1;
	}
	// Ask app_server for the windows: the application cannot answer while a
	// modal dialog is open. The main window has " SciTE" in its title.
	BMessenger window, main, dialog;
	const team_id team = app.Team();
	int32 count = 0;
	int32 *tokens = get_token_list(team, &count);
	for (int i = 0; i < count; i++) {
		client_window_info *info = (client_window_info *)get_window_info(tokens[i]);
		if (!info)
			continue;
		BMessenger::Private(window).SetTo(info->team, info->client_port, info->client_token);
		const BString title(info->name);
		const bool shown = info->show_hide_level <= 0 && info->feel < 1024;
		if (argc > 1 && !strcmp(argv[1], "list") && shown)
			printf("window: %s\n", title.String());
		if (shown && (title.FindFirst(" - SciTE") >= 0 || title.FindFirst(" * SciTE") >= 0 || title.FindFirst(" ? SciTE") >= 0))
			main = window;
		else if (shown && title != "autocomplete")	// never takes the focus
			dialog = window;
		free(info);
	}
	free(tokens);
	if (argc > 2 && !strcmp(argv[1], "open")) {
		// As Tracker does.
		BMessage message(B_REFS_RECEIVED);
		entry_ref ref;
		get_ref_for_path(argv[2], &ref);
		message.AddRef("refs", &ref);
		app.SendMessage(&message);
	}
	const BMessenger &front = dialog.IsValid() ? dialog : main;
	if (argc > 2 && !strcmp(argv[1], "cmd")) {
		BMessage message('cmnd');
		message.AddInt32("id", atoi(argv[2]));
		main.SendMessage(&message);
	} else if (argc > 2 && !strcmp(argv[1], "button")) {
		BMessage message('butn');
		message.AddInt32("button", atoi(argv[2]));
		dialog.SendMessage(&message);
	} else if (argc > 2 && (!strcmp(argv[1], "type") || !strcmp(argv[1], "key"))) {
		const bool single = !strcmp(argv[1], "key");
		const char *p = argv[2];
		do {
			int length = 1;
			while ((p[length] & 0xc0) == 0x80)
				length++;
			char bytes[8] = "";
			memcpy(bytes, p, length);
			if (bytes[0] == '|')
				bytes[0] = B_ENTER;
			BMessage message(B_KEY_DOWN);
			message.AddInt64("when", system_time());
			message.AddInt32("modifiers", single && argc > 3 ? strtol(argv[3], nullptr, 0) : 0);
			message.AddInt32("key", single && argc > 4 ? strtol(argv[4], nullptr, 0) : 0);
			message.AddInt32("raw_char", static_cast<unsigned char>(bytes[0]));
			message.AddInt8("byte", bytes[0]);
			message.AddString("bytes", bytes);
			// Deliver to the focused view, as the input server does.
			BMessenger focus(front);
			BMessenger::Private hidden(focus);
			hidden.SetTo(hidden.Team(), hidden.Port(), B_PREFERRED_TOKEN);
			focus.SendMessage(&message);
			snooze(30000);
			p += length;
		} while (!single && *p);
	}
	snooze(300000);
	return 0;
}

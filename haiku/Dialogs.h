// Small dialog windows and blocking helpers for SciTE on Haiku.

#ifndef SCITE_HAIKU_DIALOGS_H
#define SCITE_HAIKU_DIALOGS_H

#include <string>
#include <vector>

#include <Messenger.h>
#include <Message.h>
#include <Looper.h>
#include <MessageFilter.h>
#include <Window.h>

class BTextControl;
class BCheckBox;

// Message sent by a form: "kind" (int32), "button" (int32, -1 when closed),
// "field" (strings) and "check" (bools).
const uint32 msgForm = 'form';
const uint32 msgFormChanged = 'fmch';

struct FormSpec {
	std::string title;
	std::string heading;
	struct Field {
		std::string label;
		std::string value;
	};
	std::vector<Field> fields;
	struct Check {
		std::string label;
		bool value;
	};
	std::vector<Check> checks;
	std::vector<std::string> buttons;	// The first one is the default
	bool live = false;	// Send msgFormChanged while typing
};

class FormWindow : public BWindow {
public:
	FormWindow(const FormSpec &spec, int kind, const BMessenger &target, BWindow *parent, bool modal);
	void MessageReceived(BMessage *message) override;
	bool QuitRequested() override;
private:
	void Send(uint32 what, int button);
	int kind;
	BMessenger target;
	std::vector<BTextControl *> controls;
	std::vector<BCheckBox *> boxes;
};

// A looper which receives the first reply of a dialog, so the window
// thread can wait for it.
class Collector : public BLooper {
public:
	Collector();
	~Collector() override;
	void MessageReceived(BMessage *message) override;
	// Keeps redrawing "window" while waiting.
	void Wait(BWindow *window);
	BMessage reply;
private:
	sem_id sem;
	bool done = false;
};

// Show a modal form and return the reply.
BMessage RunModalForm(const FormSpec &spec, BWindow *parent);

#endif

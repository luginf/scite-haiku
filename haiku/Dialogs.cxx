// Small dialog windows and blocking helpers for SciTE on Haiku.

#include <Button.h>
#include <CheckBox.h>
#include <LayoutBuilder.h>
#include <StringView.h>
#include <TextControl.h>

#include "Dialogs.h"

namespace {
const uint32 msgButton = 'butn';
const uint32 msgModified = 'modi';
}

FormWindow::FormWindow(const FormSpec &spec, int kind_, const BMessenger &target_, BWindow *parent, bool modal) :
	BWindow(BRect(0, 0, 420, 100), spec.title.c_str(), B_TITLED_WINDOW_LOOK,
		modal ? B_MODAL_APP_WINDOW_FEEL : B_FLOATING_SUBSET_WINDOW_FEEL,
		B_NOT_ZOOMABLE | B_NOT_RESIZABLE | B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS | B_CLOSE_ON_ESCAPE),
	kind(kind_), target(target_) {
	BLayoutBuilder::Group<> layout(this, B_VERTICAL);
	layout.SetInsets(B_USE_WINDOW_INSETS);
	if (!spec.heading.empty())
		layout.Add(new BStringView("heading", spec.heading.c_str()));
	for (const FormSpec::Field &field : spec.fields) {
		BTextControl *control = new BTextControl(field.label.c_str(), field.value.c_str(), nullptr);
		control->TextView()->SetExplicitMinSize(BSize(260, B_SIZE_UNSET));
		if (spec.live)
			control->SetModificationMessage(new BMessage(msgModified));
		controls.push_back(control);
		layout.Add(control);
	}
	for (const FormSpec::Check &check : spec.checks) {
		BCheckBox *box = new BCheckBox(check.label.c_str(), nullptr);
		box->SetValue(check.value ? B_CONTROL_ON : B_CONTROL_OFF);
		boxes.push_back(box);
		layout.Add(box);
	}
	BGroupLayout *row = new BGroupLayout(B_HORIZONTAL);
	BView *rowView = new BView("buttons", 0, row);
	rowView->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	row->AddItem(BSpaceLayoutItem::CreateGlue());
	// Default button on the right, as usual on Haiku.
	for (int i = static_cast<int>(spec.buttons.size()) - 1; i >= 0; i--) {
		BMessage *message = new BMessage(msgButton);
		message->AddInt32("button", i);
		BButton *button = new BButton(spec.buttons[i].c_str(), message);
		row->AddView(button);
		if (i == 0)
			SetDefaultButton(button);
	}
	layout.Add(rowView);
	if (!controls.empty())
		controls[0]->MakeFocus(true);
	if (parent) {
		if (!modal)
			AddToSubset(parent);
		ResizeToPreferred();
		CenterIn(parent->Frame());
	} else {
		CenterOnScreen();
	}
}

void FormWindow::Send(uint32 what, int button) {
	BMessage message(what);
	message.AddInt32("kind", kind);
	message.AddInt32("button", button);
	for (BTextControl *control : controls)
		message.AddString("field", control->Text());
	for (BCheckBox *box : boxes)
		message.AddBool("check", box->Value() == B_CONTROL_ON);
	target.SendMessage(&message);
}

void FormWindow::MessageReceived(BMessage *message) {
	switch (message->what) {
	case msgButton:
		Send(msgForm, message->GetInt32("button", -1));
		break;
	case msgModified:
		Send(msgFormChanged, 0);
		break;
	default:
		BWindow::MessageReceived(message);
	}
}

bool FormWindow::QuitRequested() {
	Send(msgForm, -1);
	return true;
}

Collector::Collector() : BLooper("collector") {
	sem = create_sem(0, "collector");
	Run();
}

Collector::~Collector() {
	delete_sem(sem);
}

void Collector::MessageReceived(BMessage *message) {
	if (!done) {
		done = true;
		reply = *message;
		release_sem(sem);
	}
}

void Collector::Wait(BWindow *window) {
	while (acquire_sem_etc(sem, 1, B_RELATIVE_TIMEOUT, 50000) == B_TIMED_OUT) {
		if (window)
			window->UpdateIfNeeded();
	}
}

BMessage RunModalForm(const FormSpec &spec, BWindow *parent) {
	Collector *collector = new Collector();
	FormWindow *form = new FormWindow(spec, 0, BMessenger(collector), parent, true);
	const BMessenger formMessenger(form);
	form->Show();
	collector->Wait(parent);
	const BMessage reply = collector->reply;
	// Closing sends a second message which the collector ignores.
	formMessenger.SendMessage(B_QUIT_REQUESTED);
	while (formMessenger.IsValid())
		snooze(5000);
	collector->Lock();
	collector->Quit();
	return reply;
}

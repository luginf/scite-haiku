// SciTE - Scintilla based Text Editor
// Toolbar.h - the tool bar of the Haiku version.
// The License.txt file describes the conditions under which this software may be distributed.

#ifndef TOOLBAR_SCITE_H
#define TOOLBAR_SCITE_H

#include <functional>
#include <string>

#include <Handler.h>
#include <ToolBar.h>

// Each button sends its own message code, so the tool bar can tell them apart:
// msgTool plus the menu command.
constexpr uint32 msgTool = 0x54420000;	// 'TB\0\0'

// The buttons of SciTE on GTK, with the same icons. translate is applied to tool tips.
BToolBar *CreateToolBar(BHandler *target, const std::function<std::string(const char *)> &translate);

#endif

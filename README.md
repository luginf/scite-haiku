# SciTE for Haiku

[SciTE](https://www.scintilla.org/SciTE.html) 5.7.0 (Scintilla 5.7.0, Lexilla 5.6.0) with a
native Haiku user interface (Be API, no GTK or Qt).

![SciTE on Haiku showing this README, with the tool bar](screenshots/scite-haiku.png)

The icon is a vector redrawing of the SciTE ball (`haiku/icon.py`).

## Install

Download the `.hpkg` of the [latest release](https://github.com/luginf/scite-haiku/releases/latest)
(Haiku x86_64, R1~beta6 or later), open it and click Install, or:

    pkgman install /path/to/scite-5.7.0-2-x86_64.hpkg

SciTE is then in the Deskbar, under Applications, and on the command line:

    scite notes.txt &      # or SciTE; each call opens its own window

## Tool bar and printing

The tool bar is hidden at start, as in SciTE elsewhere: show it with
View > Tool Bar, or keep it with `toolbar.visible=1` in the user options file.
Its icons are those of SciTE on GTK (copyright 1998 Dean S. Jones).

File > Page Setup and File > Print use the printers of Haiku, with the
`print.*` settings of SciTE (header, footer, margins, colours). The whole
document is printed, or a range of pages.

## Build (on Haiku, x86_64)

    make -C haiku              # bin/SciTE and its property files
    make -C haiku package      # out/scite-VERSION-2-x86_64.hpkg
    make -C haiku install      # ~/config/non-packaged, Deskbar entry, `scite` command

From a Linux host with an `ssh haiku` alias, `./sync.sh` copies the sources to
the VM and builds there (`./sync.sh install` also installs). Nothing else is needed than the compiler of
Haiku: Scintilla, Lexilla and Lua are built from this repository.

## Tested in the VM

Tabs, syntax highlighting (Lexilla), autocompletion, open, save and save as,
the "save changes?" question, copy, paste and undo, Replace All, Find and Mark
All, Find in Files, incremental search, filter, Go To, Compile and Go with the
output pane, stopping a command, a Lua startup script, HTML export, opening
files sent by Tracker (refs), sessions restored at start, and the indentation, parameters and About dialogs.

Tool bar buttons and tabs clicked with the mouse. Printing to the Haiku
"Preview" printer (header, footer, colours, wrapped lines, page breaks, a page
range). Not tried on a real printer or a PostScript or PDF driver.

## Present but not tested

The context menu, closing a tab with the mouse, dragging the split bar,
dropping files, the recent files menu, the RTF,
PDF, LaTeX and XML exports, SciTE Help, user defined tools and key bindings.

Settings live in `~/config/settings/SciTE/` (`SciTEUser.properties`).
Haiku specific defaults are in the `PLAT_HAIKU` blocks of the property files.

## Keyboard

The `Ctrl+` shortcuts of SciTE use the Haiku Command key (Control also works).
`Alt+` shortcuts use the Command key too when there is no `Ctrl+` shortcut on
the same key. Exception: Command+Q quits; Control+Q comments a block.

## Not done

- Printing only the selection. Lua user strips (`scite.StripShow`), the director
  interface and "open in the running instance".
- Find and Replace are dialog windows, not strips; they keep no history list.
- The Haiku port of Scintilla has no idle-time styling and is incomplete for
  list boxes and bidirectional text.

## Sources

| Directory   | Origin |
|-------------|--------|
| `haiku/`    | the Haiku user interface (new) |
| `src/`, `lua/` | SciTE 5.7.0 (`scite570.tgz`), a few `__HAIKU__` changes |
| `scintilla/` | Scintilla 5.7.0, with a fork of its Haiku port 5.3.4 |
| `lexilla/`  | Lexilla 5.6.0, built as `liblexilla.so` next to the program |
| `doc/`      | SciTE documentation, installed next to the program |
| `test/`     | scripts driving SciTE in the VM |

`scintilla/haiku/` is a fork of the Haiku port of Scintilla by Andrea Anzani and
Kacper Kasper (`scintillahaiku534.tgz`), maintained here for Scintilla 5.7.0.
Like the Haiku interface, its changes were written with Claude Code:

- notifications are delivered synchronously (they were posted as messages,
  which broke SciTE's tracking of modified documents);
- translucent fills (selection) are no longer opaque black;
- margins use the panel colour instead of the blue highlight colour;
- updated to the Scintilla 5.7.0 interfaces.

Licences: see `License.txt`, `scintilla/License.txt`,
`lexilla/License.txt` and `lua/COPYRIGHT`.

# SciTE for Haiku

[SciTE](https://www.scintilla.org/SciTE.html) 5.3.4 with a native Haiku user
interface (Be API, no GTK or Qt).

The icon is a vector redrawing of the SciTE ball (`haiku/icon.py`).

## Install

Download the `.hpkg` of the [latest release](https://github.com/luginf/scite-haiku/releases/latest)
(Haiku x86_64), open it and click Install, or:

    pkgman install /path/to/scite-5.3.4-1-x86_64.hpkg

SciTE is then in the Deskbar, under Applications.

## Build (on Haiku, x86_64)

    pkgman install lexilla_devel
    make -C haiku              # bin/SciTE and its property files
    make -C haiku package      # out/scite-VERSION-1-x86_64.hpkg
    make -C haiku install      # ~/config/non-packaged, Deskbar entry, `SciTE` command

From a Linux host with an `ssh haiku` alias, `./sync.sh` copies the sources to
the VM and builds there (`./sync.sh install` also installs).

## Tested in the VM

Tabs, syntax highlighting (Lexilla), autocompletion, open, save and save as,
the "save changes?" question, copy, paste and undo, Replace All, Find and Mark
All, Find in Files, incremental search, filter, Go To, Compile and Go with the
output pane, stopping a command, a Lua startup script, HTML export, opening
files sent by Tracker (refs), and the indentation, parameters and About dialogs.

## Present but not tested

Anything that needs the mouse (context menu, clicking and closing tabs,
dragging the split bar, dropping files), sessions and recent files, the RTF,
PDF, LaTeX and XML exports, SciTE Help, user defined tools and key bindings.

Settings live in `~/config/settings/SciTE/` (`SciTEUser.properties`).
Haiku specific defaults are in the `PLAT_HAIKU` blocks of the property files.

## Keyboard

The `Ctrl+` shortcuts of SciTE use the Haiku Command key (Control also works).
`Alt+` shortcuts use the Command key too when there is no `Ctrl+` shortcut on
the same key. Exception: Command+Q quits; Control+Q comments a block.

## Not done

- Tool bar, printing, Lua user strips (`scite.StripShow`), the director
  interface and "open in the running instance".
- Find and Replace are dialog windows, not strips; they keep no history list.
- The Haiku port of Scintilla has no idle-time styling and is incomplete for
  list boxes and bidirectional text.

## Sources

| Directory   | Origin |
|-------------|--------|
| `haiku/`    | the Haiku user interface (new) |
| `src/`, `lua/` | SciTE 5.3.4 (`scite534.tgz`), a few `__HAIKU__` changes |
| `scintilla/` | Scintilla 5.3.4 and its Haiku port (`scintillahaiku534.tgz`) |
| `lexilla/`  | `LexillaAccess`; the lexers come from the `lexilla` package |
| `doc/`      | SciTE documentation, installed next to the program |
| `test/`     | scripts driving SciTE in the VM |

Changes to the Scintilla Haiku port:

- notifications are delivered synchronously (they were posted as messages,
  which broke SciTE's tracking of modified documents);
- translucent fills (selection) are no longer opaque black;
- margins use the panel colour instead of the blue highlight colour.

Licences: see `License.txt` and `scintilla/License.txt`.

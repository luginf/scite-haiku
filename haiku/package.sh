#!/bin/sh
# Haiku only: out/scite-VERSION-REVISION-x86_64.hpkg from bin/ (make -C haiku
# package builds first). REVISION=2: a new package of the same version.
set -e
cd "$(dirname "$0")/.."
[ "$(uname -s)" = Haiku ] || { echo "package.sh: run it on Haiku" >&2; exit 1; }
[ -x bin/SciTE ] || { echo "package.sh: first: make -C haiku" >&2; exit 1; }

version=5.7.0
revision=${REVISION:-1}
out=out/scite-$version-$revision-x86_64.hpkg
mkdir -p out
root=$(mktemp -d out/package.XXXXXX)
doc=$root/documentation/packages/scite
mkdir -p $root/apps/SciTE $root/bin $root/data/deskbar/menu/Applications \
	$root/data/licenses $doc

# SciTE reads its property files and documentation next to the program.
cp -a bin/. $root/apps/SciTE/
ln -s ../apps/SciTE/SciTE $root/bin/SciTE
ln -s ../apps/SciTE/SciTE $root/bin/scite
ln -s ../../../../apps/SciTE/SciTE $root/data/deskbar/menu/Applications/SciTE
cp haiku/licenses/Scintilla $root/data/licenses/
cp README.md $doc/
cp License.txt $doc/License-SciTE.txt
cp scintilla/License.txt $doc/License-Scintilla.txt
cp lexilla/License.txt $doc/License-Lexilla.txt
cp lua/COPYRIGHT $doc/COPYRIGHT-Lua

cat > $root/.PackageInfo <<INFO
name		scite
version		$version-$revision
architecture	x86_64
summary		"SciTE text editor with a native Haiku interface"
description	"SciTE is a text editor based on Scintilla, with syntax highlighting,
folding, tabs, an output pane to compile and run programs, and Lua scripting.
This version uses the native Haiku interface kit."
packager	"Luginfo10"
vendor		"Luginfo10"
copyrights {
	"1998-2026 Neil Hodgson"
	"2011 Andrea Anzani"
	"2014-2021 Kacper Kasper"
	"1994-2020 Lua.org, PUC-Rio"
	"2027 Luginfo10"
}
licenses {
	"Scintilla"
	"MIT"
}
urls {
	"https://github.com/luginf/scite-haiku"
}
provides {
	scite = $version-$revision
	cmd:SciTE = $version-$revision
	cmd:scite = $version-$revision
	app:SciTE = $version-$revision
}
requires {
	haiku
	lib:libgcc_s
	lib:libstdc++
}
INFO

package create -q -C $root $out
echo "$out"

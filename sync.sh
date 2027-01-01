#!/bin/sh
# Copy the sources to the Haiku VM and build there. Usage: ./sync.sh [make target]
# The VM clock may differ from ours, so only files whose content changed are
# copied, and they get the VM's current time.
cd "$(dirname "$0")" || exit 1
tar cf - haiku src lua lexilla scintilla doc README.md License.txt | ssh haiku '
	mkdir -p src/scite-haiku/.sync && cd src/scite-haiku && tar xf - -C .sync &&
	cd .sync && find . -type f | while read -r f; do
		cmp -s "$f" "../$f" || { mkdir -p "../${f%/*}" && cp "$f" "../$f"; }
	done'
ssh haiku "cd src/scite-haiku && nice -n 19 make -C haiku -j2 $*"

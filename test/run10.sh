. /tmp/claude/t/t.sh
SCITE=/boot/home/config/non-packaged/bin/scite
rm -f SciTE.session SciTE.recent SciTEUser.properties
printf 'package main\n\nimport "fmt"\n\n// commentaire\nfunc main() {\n\tfmt.Println("été", 42)\n}\n' > m.go
printf '#include <stdio.h>\n\nint main(void) {\n\t/* deux */\n\treturn 0;\n}\n' > m.c
start m.go m.c
shot w1
$D cmd 902; sleep 2; shot w2
$D list
$D key "$(printf '\033')" 0; sleep 1; $D list

# session: saved on quit, restored on the next start
printf 'save.session=1\nsave.recent=1\nbuffers=10\n' > SciTEUser.properties
$D cmd 140; sleep 1
start m.c
$D cmd 140; sleep 2
echo "--- session"; cat SciTE.session | grep -i path
$SCITE >log 2>&1 &
echo $! > scite.pid; sleep 4
shot w3
$D cmd 140; sleep 2
rm -f SciTEUser.properties

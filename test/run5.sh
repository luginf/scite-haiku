. /tmp/claude/t/t.sh
printf 'un\n' > d.txt
rm -f SciTEUser.properties
start d.txt
$D type 'zero|'
$D key s 2
echo "--- Cmd+S"; cat d.txt
$D type 'plus|'
$D key q 2 ; sleep 1
$D list
shot v1
$D key "$(printf '\033')" 0 ; sleep 1
echo "--- apres Echap"; $D list
hey application/x-vnd.scintilla-SciTE quit >/dev/null 2>&1 &
sleep 2; shot v2
$D button 0; sleep 1
wait
echo "--- processus restant"; ps | grep "bin/SciTE d.txt" | grep -v grep

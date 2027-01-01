. /tmp/claude/t/t.sh
rm -f .SciTE.session .SciTE.recent
printf 'save.session=1\nsave.recent=1\nbuffers=10\n' > SciTEUser.properties
start m.go m.c
$D cmd 140; sleep 2
echo "--- session"; cat .SciTE.session
$SCITE >log 2>&1 &
echo $! > scite.pid; sleep 4
shot w4
$D cmd 140; sleep 2
echo "--- log"; cat log
rm -f SciTEUser.properties

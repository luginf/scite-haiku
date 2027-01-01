. /tmp/claude/t/t.sh
SCITE=/boot/home/config/non-packaged/bin/SciTE
printf 'alpha\nbeta\n' > c.txt
start c.txt
$D cmd 409; sleep 1
$D cmd 220; sleep 1
$D type '2'
$D button 0; sleep 1
$D type 'X'
$D cmd 106
cat c.txt
shot x1
kill "$(cat scite.pid)"; rm -f scite.pid
ls -l /boot/home/config/settings/deskbar/menu/Applications/SciTE

. /tmp/claude/t/t.sh
SCITE=/boot/home/config/non-packaged/bin/SciTE
DOWN=$(printf '\037')
rm -f SciTEUser.properties SciTE.session out.html
printf 'alphabet alphonse\n\n' > g.txt

start g.txt
$D key "$(printf '\004')" 2
$D type 'alp'; $D cmd 234; sleep 1
$D key "$DOWN" 0 0x62; sleep 1
$D type '|'; sleep 1
$D cmd 106
echo "--- completion bas+entree"; cat g.txt

# select all, copy, paste twice, undo once
$D cmd 207; $D cmd 204; $D key "$(printf '\004')" 2; $D cmd 205; $D cmd 205; $D cmd 201; $D cmd 106
echo "--- copier/coller/annuler"; cat g.txt

# indentation settings and parameters
$D cmd 440; sleep 1; shot z1; $D button 2; sleep 1
$D cmd 412; sleep 1; shot z2; $D button 1; sleep 1

# vertical split, wrap, full screen
$D cmd 401; $D cmd 414; sleep 1; shot z3
$D cmd 111; sleep 2; $D type "out.html"; $D type "|"; sleep 2
echo "--- export"; ls -l out.html; head -c 60 out.html; echo
$D cmd 961; sleep 1; shot z4; $D cmd 961; sleep 1

# opening through refs, then the Open panel used and closed, then quit
printf 'par refs\n' > refs.txt
$D open /tmp/claude/t/refs.txt
sleep 1
$D cmd 102; sleep 2; $D key "$(printf '\033')" 0; sleep 1
echo "--- fenetres"; $D list
shot z5
$D cmd 140; sleep 2
echo "--- reste apres Quitter:"; ps | grep "SciTE g.txt" | grep -v grep

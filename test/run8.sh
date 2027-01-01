. /tmp/claude/t/t.sh
SCITE=/boot/home/config/non-packaged/bin/SciTE
TAB=$(printf '\t'); ESC=$(printf '\033'); DOWN=$(printf '\037'); UP=$(printf '\036')
rm -f SciTEUser.properties
printf 'alphabet alphonse\nbeta\nbeta deux\n\n' > f.txt

# Autocompletion
start f.txt
$D key "$(printf '\004')" 2          # Command+End
$D type 'alp'
$D cmd 234; sleep 1
shot y1
$D key "$DOWN" 0; $D key "$(printf '\n')" 0; sleep 1
$D type '|alp'; $D cmd 234; sleep 1
$D key "$ESC" 0; $D type 'FIN'
$D cmd 106
echo "--- completion"; cat f.txt
shot y2

# Escape closes Replace
$D cmd 216; sleep 1; echo "--- avant Echap"; $D list
$D key "$ESC" 0; sleep 1; echo "--- apres Echap"; $D list

# Ctrl+Alt+I opens the incremental search
$D key i 6; sleep 1; echo "--- Cmd+Ctrl+I"; $D list
$D type 'deux'; sleep 1
shot y3
$D button 1; sleep 1

# Find, mark all
$D cmd 210; sleep 1; $D type 'beta'; $D button 1; sleep 1
shot y4
$D button 2; sleep 1

# Filter, then close it
$D cmd 259; sleep 1; $D type 'deux'; sleep 1
shot y5
$D button 0; sleep 1
shot y6

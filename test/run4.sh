. /tmp/claude/t/t.sh
printf 'alpha beta\nbeta gamma\nBETA\n' > c.txt
printf 'print("sortie de script")\nfor i = 1, 3 do print(i) end\n' > t.lua
printf '#include <stdio.h>\nint main() { printf("depuis C\\n"); int x = ; }\n' > e.c
rm -f SciTEUser.properties

start c.txt
$D cmd 216; sleep 1
$D type 'beta'
$D key "$(printf '\t')"
$D type 'ZZ'
$D button 2; sleep 1
$D cmd 106
echo "--- c.txt"; cat c.txt

start c.txt
$D cmd 215; sleep 1
$D type 'gamma'
$D key "$(printf '\t')"
$D type '*.txt'
$D button 0; sleep 3
$D key "$(printf '\020')" 0 5
shot u4

start t.lua
$D cmd 303; sleep 2
shot u5

start e.c
$D cmd 301; sleep 4
$D key "$(printf '\020')" 0 5
shot u6

start c.txt
$D cmd 902; sleep 1
shot u7

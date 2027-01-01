. /tmp/claude/t/t.sh
printf 'alpha beta\nbeta gamma\nBETA\n' > c.txt
printf 'print("sortie de script")\nfor i = 1, 3 do print(i) end\n' > t.lua
printf 'echo debut\nsleep 30\necho jamais\n' > s.sh
cat > start.lua <<'L'
print("script de demarrage charge, buffer: " .. props["FileNameExt"])
function OnSave(path) print("OnSave " .. path) end
L
printf 'ext.lua.startup.script=/tmp/claude/t/start.lua\nstatusbar.visible=1\n' > SciTEUser.properties

start c.txt
$D cmd 216; sleep 1
$D type 'beta'
$D key "$(printf '\t')"
$D type 'ZZ'
$D button 2; sleep 1
shot u1
$D cmd 106
echo "--- c.txt"; cat c.txt

start t.lua
$D cmd 303; sleep 2
shot u2

start s.sh
$D cmd 303; sleep 2
$D cmd 304; sleep 2
shot u3

start c.txt
$D cmd 215; sleep 1
$D type 'gamma'
$D button 0; sleep 3
shot u4
rm -f /tmp/claude/t/SciTEUser.properties

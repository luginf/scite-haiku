. /tmp/claude/t/t.sh
rm -f SciTEUser.properties .SciTE.session
printf 'int main(void) {\n\treturn erreur;\n}\n' > e.c
printf 'print("depuis lua")\n' > u.lua
start e.c
$D cmd 301; sleep 5; shot k1
start u.lua
$D cmd 303; sleep 3; shot k2
PID=$(cat scite.pid)
echo "--- lexilla charge"; listimage $PID | grep -i lexilla
$D cmd 140; sleep 2

. /tmp/claude/t/t.sh
rm -f SciTEUser.properties .SciTE.session
printf 'int main(void) {\n\treturn erreur;\n}\n' > e.c
printf 'x\n' > c.txt
start c.txt
$D cmd 215; sleep 1
$D type 'erreur'
$D button 0; sleep 5
shot k3
$D cmd 140; sleep 2

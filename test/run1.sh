. /tmp/claude/t/t.sh
printf 'int main() {\n\treturn 0;\n}\n' > a.c
printf '# un\nprint("deux")\n' > b.py
start a.c b.py
$D key a 2 0
shot r1
$D type 'x = "saisi"|'
shot r2
$D cmd 502
$D type '// ajout|'
shot r3
$D cmd 106
cat a.c
$D cmd 502
$D cmd 105
shot r4

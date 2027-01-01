. /tmp/claude/t/t.sh
rm -f SciTEUser.properties .SciTE.session
printf 'toolbar.visible=1\n' > SciTEUser.properties
printf 'int main(void) {\n\treturn 0;\n}\n' > h.c
printf 'x = 1\n' > b.py
start h.c b.py
shot t1

. /tmp/claude/t/t.sh
rm -f SciTEUser.properties d.txt
printf 'print(1)\n' > b.py
printf 'contenu ouvert\n' > zz-ouvrir.txt
start b.py
menu() {
	echo "--- menu $1"
	i=0
	while [ $i -lt 14 ]; do
		l=$(hey application/x-vnd.scintilla-SciTE get Label of MenuItem $i of Menu "$1" of View menubar of View root of Window 0 2>/dev/null | grep result | sed 's/.*: "//; s/" *$//')
		[ -n "$l" ] && printf '%s | ' "$l"
		i=$((i+1))
	done
	echo
}
menu Tools
menu Buffers
menu Language
$D cmd 102; sleep 2
$D list
$D type 'zz'; sleep 1
$D type '|'; sleep 2
shot w1

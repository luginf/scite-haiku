. /tmp/claude/t/t.sh
rm -f /tmp/claude/t/neuf.txt
printf 'alpha beta\nbeta gamma\nBETA\n' > c.txt
printf 'print("sortie de script")\nfor i = 1, 3 do print(i) end\n' > t.lua
start
$D type 'contenu neuf é à|'
$D cmd 106
shot s1
$D list
$D type 'neuf.txt|'
shot s2
echo "--- neuf.txt"; cat neuf.txt
start c.txt
$D cmd 216
sleep 1
$D list
shot s3

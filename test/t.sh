# Runs on Haiku: helpers for the tests, which work in /tmp/claude/t
cd /tmp/claude/t || exit 1
export SciTE_USERHOME=/tmp/claude/t
D=/tmp/claude/t/drive
SCITE=/boot/home/src/scite-haiku/bin/SciTE
shot() { $D wake; sleep 1; screenshot -s -f png /tmp/claude/t/$1.png; }
# Starts SciTE, after stopping the instance of the previous test.
start() {
	if [ -f scite.pid ]; then kill "$(cat scite.pid)" 2>/dev/null; sleep 1; fi
	$SCITE "$@" > log 2>&1 &
	echo $! > scite.pid
	sleep 3
}

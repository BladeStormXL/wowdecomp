#!/usr/bin/env bash
# The kept functions and the widgets in the game interface: scene 1 of ScriptedWorld, with tables_probe.dll as the
# extension host and points-probe.lua as an addon. The interface is loaded a second time, to see the numbers of the
# first load dead. At the reload and back at the login the probe keeps functions before the first file, enough to
# reach the numbers the templates before had: none may be lost. Nothing leaves the computer. Git Bash.
#
#   game-check.sh <ScriptedWorld64.exe> <tables_probe.dll> <Data folder> <work folder> <hidden-run.exe>
#
# <Data folder> is reached through a junction and not written to. The work folder is made by this script. The result
# is the list of lines of the probe at the end, and the last line: PASS, exit 0, or FAIL, exit 1.
set -euo pipefail

[[ $# -eq 5 ]] || { sed -n '2,11p' "$0" >&2; exit 2; }
exe="$1"; probe="$2"; data="$3"; work="$4"; hidden="$5"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

[[ ! -e "$work" ]] || { echo "$work exists: give a folder that does not." >&2; exit 2; }
mkdir -p "$work/host" "$work/addon/TablesProbe"
cp "$probe" "$work/host/WarcraftXL64.dll"
cp "$here/points-probe.lua" "$work/addon/TablesProbe/TablesProbe.lua"
printf '## Interface: 30300\r\n## Title: Tables Probe\r\nTablesProbe.lua\r\n' > "$work/addon/TablesProbe/TablesProbe.toc"

export TABLES_PROBE_KEEP=1
code=0
bash "$here/../scripted-world/run.sh" --exe "$exe" --data "$data" --run "$work/run" --hidden "$hidden" --time 240 \
    --copy "$work/host/WarcraftXL64.dll" --addon "$work/addon/TablesProbe" -- -scene 1 -stay 30000 || code=$?
echo "the scene ended with $code"
echo "---- the probe"
log="$work/run/Logs/Extensions.log"
grep -a "points \|FAIL\|early: \|stage \|frame secure\|asks for the interface\|a new interface" "$log" || echo "no line of the probe in $log"

# Each interface after the first of the game: functions kept, seen before the first file and after the last one.
count() { grep -a -c "$1" "$log" || true; }
if [[ $code -eq 0 && $(count "FAIL") -eq 0 && $(count "points game: END PASS") -eq 2 && $(count "ok early: interface 3, where=2") -eq 2 && $(count "ok early: interface 4, where=1") -eq 2 ]]; then
    echo PASS
else
    echo FAIL
    exit 1
fi

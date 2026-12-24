#!/usr/bin/env bash
# The kept functions and the widgets in the game interface: scene 1 of ScriptedWorld, with tables_probe.dll as the
# extension host and points-probe.lua as an addon. The interface is loaded a second time, to see the numbers of the
# first load dead. Nothing leaves the computer. Git Bash.
#
#   game-check.sh <ScriptedWorld64.exe> <tables_probe.dll> <Data folder> <work folder> <hidden-run.exe>
#
# <Data folder> is reached through a junction and not written to. The work folder is made by this script. The result
# is the list of lines of the probe at the end: "points game: END PASS" twice, once for each load.
set -euo pipefail

[[ $# -eq 5 ]] || { sed -n '2,10p' "$0" >&2; exit 2; }
exe="$1"; probe="$2"; data="$3"; work="$4"; hidden="$5"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

[[ ! -e "$work" ]] || { echo "$work exists: give a folder that does not." >&2; exit 2; }
mkdir -p "$work/host" "$work/addon/TablesProbe"
cp "$probe" "$work/host/WarcraftXL.dll"
cp "$here/points-probe.lua" "$work/addon/TablesProbe/TablesProbe.lua"
printf '## Interface: 30300\r\n## Title: Tables Probe\r\nTablesProbe.lua\r\n' > "$work/addon/TablesProbe/TablesProbe.toc"

code=0
bash "$here/../scripted-world/run.sh" --exe "$exe" --data "$data" --run "$work/run" --hidden "$hidden" --time 240 \
    --copy "$work/host/WarcraftXL.dll" --addon "$work/addon/TablesProbe" -- -scene 1 -stay 30000 || code=$?
echo "the scene ended with $code"
echo "---- the probe"
grep -a "points \|FAIL\|stage \|frame secure\|asks for the interface\|a new interface" "$work/run/Logs/Extensions.log" || echo "no line of the probe in $work/run/Logs/Extensions.log"

#!/usr/bin/env bash
# The tables in the real client, on its login screen, with tables_probe.dll as the extension host and a login
# interface changed by a patch folder: glue-probe.lua, then points-probe.lua for the kept functions and the widgets.
# Nothing is sent to a server. Git Bash.
#
#   glue-check.sh <Wow64.exe> <tables_probe.dll> <Data folder> <Config.wtf> <work folder> [runner...]
#
# <Data folder> is not written to: its files are hard-linked into the work folder, which must be on the same volume
# and is made by this script. `runner` is put before the executable, to hide its window for instance; without one the
# client runs in its own window. The client leaves by itself. The result is the list of lines at the end.
set -euo pipefail

[[ $# -ge 5 ]] || { sed -n '2,10p' "$0" >&2; exit 2; }
exe="$1"; probe="$2"; data="$3"; config="$4"; work="$5"; shift 5
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

[[ ! -e "$work" ]] || { echo "$work exists: give a folder that does not." >&2; exit 2; }
mkdir -p "$work/WTF"
cp "$exe" "$work/Wow64.exe"
cp "$(dirname "$exe")/XvidDecoder.dll" "$work/"
cp "$config" "$work/WTF/Config.wtf"
grep -q 'Sound_EnableAllSound' "$work/WTF/Config.wtf" || echo 'SET Sound_EnableAllSound "0"' >> "$work/WTF/Config.wtf"
cp -al "$data" "$work/Data"

locale="$(sed -n 's/^SET locale "\(.*\)".*/\1/p' "$work/WTF/Config.wtf" | tr -d '\r')"
patch="$work/Data/$locale/patch-$locale-probe.MPQ"

run() {
    (cd "$work" && "$@" ./Wow64.exe) || echo "the client ended with $?"
}

# First run: the probe writes the table of contents of the login interface as the client reads it.
cp "$probe" "$work/WarcraftXL64.dll"
EXT_TABLES_PROBE_DUMP='Interface\GlueXML\GlueXML.toc' EXT_TABLES_PROBE_QUIT=200 run "$@"
[[ -s "$work/probe-dump.bin" ]] || { echo "the first run did not write the table of contents" >&2; cat "$work/Logs/Extensions.log" >&2 || true; exit 1; }
mv "$work/Logs/Extensions.log" "$work/first-run.log"

# Second run: the same table of contents with one more file, in a patch folder of the locale.
mkdir -p "$patch/Interface/GlueXML"
{ cat "$work/probe-dump.bin"; printf '\r\nProbe.lua\r\nPoints.lua\r\n'; } > "$patch/Interface/GlueXML/GlueXML.toc"
cp "$here/glue-probe.lua" "$patch/Interface/GlueXML/Probe.lua"
cp "$here/points-probe.lua" "$patch/Interface/GlueXML/Points.lua"
# A loose file of the same name must never run.
mkdir -p "$work/Interface/GlueXML"
echo 'ProbeLog("glue: FAIL a loose file of the interface ran")' > "$work/Interface/GlueXML/Probe.lua"
run "$@"

echo "---- first run"
cat "$work/first-run.log"
echo "---- second run"
cat "$work/Logs/Extensions.log"

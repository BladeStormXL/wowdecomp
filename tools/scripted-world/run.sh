#!/usr/bin/env bash
# Plays one scene of ScriptedWorld64.exe in a folder of its own, on a desktop that is never shown, and prints the verdict.
# From Git Bash; ./run.sh --help.
set -euo pipefail

usage() {
    cat <<'TEXT'
./run.sh --exe <ScriptedWorld64.exe> --data <Data folder of a 3.3.5a client> --run <folder>
         [--hidden <hidden-run.exe>] [--time <seconds>] [--memory <GB>] [--shot <file.bmp> --at <seconds>] [--set '<line of Config.wtf>']...
         [--addon <folder>]... [--copy <file or folder>]... [-- <arguments>]

  --run     the folder the client runs in. A new or an empty folder, or one this script made before (it leaves the
            file .scripted-world-run in it): its Cache, Logs, Errors, WTF and Interface are emptied first. Any other
            folder, and a folder with a Data directory that is not a junction, is refused: it could be a real client.
            A folder inside the Data folder is refused too, and so is a folder another run is using.
  --data    reached through a junction named Data in the run folder, removed at the end; nothing is written in it
  --hidden  the launcher that keeps the window off the screen and holds the time and the memory. Without it, the
            hidden-run.exe built next to the program (target HiddenRun) is taken.
  --time    the run is stopped after this many seconds (default 180); the exit code is then 124
  --memory  the most memory the program may hold, in GB (default 4, 8 at most): the launcher and the program both
            stop the run past it; the exit code is then 123
  --set     one more line for Config.wtf, for instance --set 'SET entityLogicDeferred "0"'
  --addon   an addon folder, copied to Interface/AddOns of the run folder (emptied before each run)
  --copy    a file or a folder copied into the run folder, next to the program, under its own name: a DLL the client
            loads from its folder, and the folder that goes with it. What an earlier run copied is removed first.
            A name the script or the client makes there itself is refused.
  arguments -scene <name> (1 to 5, messages, auras, aura-copies, aura-load, plates, plate-load, rare, rare-effects,
            items, corpses, gameobjects, looks-1 to looks-4, moves-1 to moves-4, moves-load, way-out, memory, unread,
            creature-rows with -part <n>/<of> [-from <id>] [-to <id>] [-without <id>,<id>...] [-stay <ms>], creature-looks with -displays <id>,<id>... [-hold <ms>] [-newer-alone 1] [-map <id> -spot <x>,<y>,<z>] [-ends-newer <id>,...] [-ends-stock <id>,...] [-weapon-kit 1] [-comes-back 1] [-ahead <yards>] [-apart <yards>],
            characters with -people <race>:<sex>:<skin>:<face>:<hair>:<colour>:<beard>:<class>/... [-dressed 1] [-corpses 1] [-self <look>] [-becomes <look>] [-in-turn 1] [-wears <item>,<item>.../...] [-then-wears <item>,.../...] [-turned <angle>] [-hold <ms>] [-ahead <yards>] [-apart <yards>],
            spell-visuals with -part <n>/<of> [-frames <n>], spell-visual-show with -spells <id>,<id>... -moment <cast|missile|impact|state|area|channel> [-hold <ms>] [-at <the seconds of --at>], spell-visual-cases, spell-visual-rules, emotes with [-model <display>]; default 1),
            -pace 0 (frames as fast as they come), -clock real, -stay <ms>,
            -helm 0 (scenes 1 to 5: the character is bare-headed), -hair <style> (its hair style), -hour <0 to 23> (noon without it),
            -looks <displays> (scene 1: creatures of these displays, numbers between commas, stand beside the character),
            -spot <x>,<y>,<z> (scene 1: where the character stands), -list <ms> (stay at the character list before the world),
            -drop <auras|moves|values|destroy> (the server keeps these messages back: the scene must fail).
            An argument or a value the program does not know fails the run.

Exit code: 0 pass, 1 a check of the scene failed, 2 the scene did not end, 3 assertions, 4 a fatal error, 5 the client
returned an error, 6 the client tried to leave the computer, 7 an argument was not understood, 9 the program ended
without a verdict, 123 more memory than allowed, 124 time; 2 also for a wrong use of this script.
The logs are in <run folder>/Logs: ScriptedWorld.log, ScriptedWorld.trace.
TEXT
}

exe="" data="" run="" hidden="" time=180 memory=4 shot="" at="" sets=() addons=() copies=() args=()

while [[ $# -gt 0 ]]; do
    case "$1" in
        --exe)    exe="$2"; shift 2 ;;
        --data)   data="$2"; shift 2 ;;
        --run)    run="$2"; shift 2 ;;
        --hidden) hidden="$2"; shift 2 ;;
        --time)   time="$2"; shift 2 ;;
        --memory) memory="$2"; shift 2 ;;
        --shot)   shot="$2"; shift 2 ;;
        --at)     at="$2"; shift 2 ;;
        --set)    sets+=("$2"); shift 2 ;;
        --addon)  addons+=("$2"); shift 2 ;;
        --copy)   copies+=("$2"); shift 2 ;;
        --)       shift; args=("$@"); break ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

[[ -f "$exe" && -d "$data" && -n "$run" ]] || { usage >&2; exit 2; }
[[ -n "$hidden" ]] || hidden="$(dirname "$exe")/hidden-run.exe"
[[ -f "$hidden" ]] || { echo "no launcher: $hidden (build the target HiddenRun, or give --hidden)" >&2; exit 2; }
[[ "$memory" =~ ^[1-8]$ ]] || { echo "--memory takes 1 to 8 (GB)" >&2; exit 2; }

marker=".scripted-world-run"

# A path inside a PowerShell string between apostrophes: an apostrophe is written twice.
quoted() {
    local path
    path="$(cygpath -w "$1")"
    printf '%s' "${path//\'/\'\'}"
}

# 0: a junction (even one whose target is gone), 1: something else is there, 2: nothing is there.
junction_state() {
    powershell -NoProfile -Command "\$item = Get-Item -LiteralPath '$(quoted "$1")' -Force -ErrorAction SilentlyContinue; if (-not \$item) { exit 2 } elseif (\$item.LinkType -eq 'Junction') { exit 0 } else { exit 1 }" && return 0 || return $?
}

# The run folder is emptied and written in: never one inside the game data. Compared as the system spells them, from
# the deepest part of the path that exists.
spelled() {
    local path="$1" rest=""

    while [[ ! -d "$path" ]]; do
        rest="/$(basename "$path")$rest"
        path="$(dirname "$path")"
    done

    path="$(cd "$path" && pwd -P)$rest"
    printf '%s' "${path,,}"
}

refuse_inside_data() {
    local spelledRun
    spelledRun="$(spelled "$run")"

    if [[ "$spelledRun" == "$dataSpelled" || "$spelledRun" == "$dataSpelled"/* ]]; then
        echo "refused: $run is inside the Data folder" >&2
        exit 2
    fi
}

run="${run//\\//}"
data="${data//\\//}"

# Two spellings of one folder that the comparisons below would not see as the same: a network path to this computer, and
# a name that ends in a dot or a space, which the system reads without it.
for path in "$run" "$data"; do
    if [[ "$path" == //* || "$path/" =~ [^./][.\ ]+/ || "$path/" =~ (^|/)(\.\.\.+|[.\ ]*\ [.\ ]*)/ ]]; then
        echo "refused: $path is a network path or has a name that ends in a dot or a space" >&2
        exit 2
    fi
done

dataSpelled="$(spelled "$data")"

# A path that goes up from a folder that is not there would mean another folder once that one is made.
if [[ ! -e "$run" && "/$run/" == */../* ]]; then
    echo "refused: $run does not exist and has .. in it" >&2
    exit 2
fi

refuse_inside_data
[[ ! -e "$run" || -d "$run" ]] || { echo "refused: $run is not a folder" >&2; exit 2; }
mkdir -p "$run"

# From here on the folder is there, and its real path is the one that is looked at, emptied and written in.
run="$(cd "$run" && pwd -P)"
refuse_inside_data

if [[ ! -f "$run/$marker" && -n "$(ls -A "$run")" ]]; then
    echo "refused: $run is not empty and was not made by this script (no $marker in it)" >&2
    exit 2
fi

state=0
junction_state "$run/Data" || state=$?

if [[ $state -eq 1 ]]; then
    echo "refused: $run/Data is a real directory, not a junction: this looks like a real client" >&2
    exit 2
fi

# One run in a folder at a time: the folder of the lock is made by one script only, and names its process.
lock="$run/.scripted-world-lock"

if ! mkdir "$lock" 2>/dev/null; then
    owner="$(cat "$lock/pid" 2>/dev/null || true)"

    if [[ -n "$owner" ]] && ! kill -0 "$owner" 2>/dev/null; then
        echo "refused: the run of process $owner in $run ended without giving it back; remove $lock" >&2
    else
        echo "refused: another run uses $run (process ${owner:-not known yet})" >&2
    fi

    exit 2
fi

echo $$ > "$lock/pid"
trap 'rm -rf "$lock"' EXIT

copied=()

for copy in ${copies[@]+"${copies[@]}"}; do
    [[ -e "$copy" ]] || { echo "no file or folder to copy: $copy" >&2; exit 2; }
    name="$(basename "$copy")"

    case "${name,,}" in
        data|cache|logs|errors|wtf|interface|scriptedworld64.exe|xviddecoder.dll|run.txt|.*)
            echo "refused: --copy $name is a name of the run folder itself" >&2; exit 2 ;;
    esac

    copied+=("$name")
done

# What an earlier run copied with --copy is listed in the marker, one name a line: removed before this run.
if [[ -f "$run/$marker" ]]; then
    while IFS= read -r name; do
        if [[ -n "$name" && "$name" != */* && "$name" != .* ]]; then
            rm -rf "${run:?}/$name"
        fi
    done < "$run/$marker"
fi

: > "$run/$marker"

for name in ${copied[@]+"${copied[@]}"}; do
    echo "$name" >> "$run/$marker"
done

remove_junction() {
    # rmdir takes the junction away and leaves what it points to. Only ever a junction: see above.
    local now=0
    junction_state "$run/Data" || now=$?

    if [[ $now -eq 0 ]]; then
        (cd "$run" && cmd //c rmdir Data) || true
    fi
}

remove_junction
trap 'remove_junction; rm -rf "$lock"' EXIT

rm -rf "$run/Cache" "$run/Logs" "$run/Errors" "$run/WTF" "$run/Interface"

for addon in ${addons[@]+"${addons[@]}"}; do
    [[ -d "$addon" ]] || { echo "no addon folder: $addon" >&2; exit 2; }
    mkdir -p "$run/Interface/AddOns"
    cp -r "$addon" "$run/Interface/AddOns/"
done
mkdir -p "$run/WTF"
cp "$exe" "$run/ScriptedWorld64.exe"
cp "$(dirname "$exe")/XvidDecoder.dll" "$run/"

for copy in ${copies[@]+"${copies[@]}"}; do
    cp -r "$copy" "$run/"
done

locale="$(basename "$(find "$data" -maxdepth 1 -type d -name '[a-z][a-z][A-Z][A-Z]' | head -n 1)")"

{
    cat <<TEXT
SET locale "$locale"
SET realmList "127.0.0.1"
SET realmName "Scripted"
SET gxWindow "1"
SET gxResolution "1024x768"
SET readTOS "1"
SET readEULA "1"
SET readTerminationWithoutNotice "1"
SET readScanning "-1"
SET readContest "-1"
SET movie "0"
SET showToolsUI "0"
SET hwDetect "0"
SET Sound_EnableAllSound "0"
SET checkAddonVersion "0"
TEXT
    for line in ${sets[@]+"${sets[@]}"}; do
        echo "$line"
    done
} > "$run/WTF/Config.wtf"

powershell -NoProfile -Command "New-Item -ItemType Junction -Path '$(quoted "$run/Data")' -Target '$(quoted "$data")' | Out-Null"

shotArgs=()
[[ -n "$shot" ]] && shotArgs=(--shot "$(cygpath -w "$shot")" --at "${at:-30}")

# A path of symbols may name a server: the client must not fetch anything when it writes a stack.
unset _NT_SYMBOL_PATH _NT_ALT_SYMBOL_PATH

# The sound is mixed and dropped: no device is opened, whatever the settings say.
export WOW_SOUND_OUTPUT=null

code=0
"$hidden" --time "$time" --memory "$memory" --cwd "$(cygpath -w "$run")" ${shotArgs[@]+"${shotArgs[@]}"} -- "$(cygpath -w "$run/ScriptedWorld64.exe")" -memory "$memory" ${args[@]+"${args[@]}"} > "$run/run.txt" 2>&1 || code=$?

log="$run/Logs/ScriptedWorld.log"

# The program's word is not enough: a pass needs its verdict in the log, and nothing wrong after the verdict.
if [[ $code -eq 0 ]] && ! grep -q "VERDICT: PASS" "$log" 2>/dev/null; then
    echo "the program ended with 0 and wrote no passing verdict"
    code=9
fi

if [[ $code -eq 0 ]] && grep -q "ASSERTION AFTER THE VERDICT" "$log" 2>/dev/null; then
    code=3
fi

if grep -q "WAY OUT AFTER THE VERDICT" "$log" 2>/dev/null && [[ $code -ne 4 && $code -ne 7 && $code -lt 100 ]]; then
    code=6
fi

echo "exit code $code"
grep -h "peak\|memory" "$run/run.txt" 2>/dev/null | head -n 3 || true
grep -h "VERDICT\|check FAILED\|ASSERTION\|FATAL\|WAY OUT\|not understood" "$log" 2>/dev/null | head -n 40 || true
exit "$code"

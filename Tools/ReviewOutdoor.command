#!/bin/zsh
# Mac editor preview. Run with no arguments for all three capture sets.
set -eu
project="${0:A:h:h}"
engine="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.9/Engine}"
editor="$engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
cd "$project"
if [[ ! -x "$editor" ]]; then
    print -u2 "UE 5.9 editor missing. Set UE_ENGINE to its Engine directory."
    exit 1
fi

if [[ ${1:-} == Checks ]]; then
    mkdir -p Saved/Logs
    tests=(PaddleLeague.Camera.Enclosure PaddleLeague.Camera.LocalFade PaddleLeague.Camera.WallView PaddleLeague.Style.Swap)
    for style in Classic Stadium AlpineDusk; do
        log="$project/Saved/Logs/Checks-$style.log"
        print "Checking $style cameras, enclosure and paused style swaps"
        "$editor" "$project/PaddleLeague.uproject" -game "-PaddleStyle=$style" -NoGamepad -unattended -NoSound -nosplash \
            -StyleReview -NullRHI -UseFixedTimeStep -FPS=120 "-abslog=$log" \
            "-ExecCmds=Automation RunTests ${(j:+:)tests}" '-TestExit=Automation Test Queue Empty'
        for test in "${tests[@]}"; do
            grep -F 'Test Completed. Result={Success}' "$log" | grep -F "Path={$test}" ||
                { print -u2 "Missing or failed $test. See $log"; exit 1; }
        done
    done
    exit 0
fi

if (( $# )); then
    case "$1" in
        Classic|Stadium|AlpineDusk) style="$1" ;;
        *) print -u2 'Expected Classic, Stadium, AlpineDusk or Checks'; exit 2 ;;
    esac
    shift
    exec "$editor" "$project/PaddleLeague.uproject" -game "-PaddleStyle=$style" -windowed -ResX=1440 -ResY=810 "$@"
fi

mkdir -p Saved/Logs
for style in Classic Stadium AlpineDusk; do
    log="$project/Saved/Logs/Review-$style.log"
    print "Capturing $style"
    "$editor" "$project/PaddleLeague.uproject" -game "-PaddleStyle=$style" -NoGamepad -unattended -NoSound -nosplash \
        -StyleReview -StyleScreens -RenderOffscreen -ResX=2560 -ResY=1440 -ForceRes -UseFixedTimeStep -FPS=120 \
        '-ExecCmds=r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,Automation RunTests PaddleLeague.Style.Samples' \
        '-TestExit=Automation Test Queue Empty' "-abslog=$log"
    grep -Eq 'Test Completed\. Result=\{Success\}.*Path=\{PaddleLeague\.Style\.Samples\}' "$log" ||
        { print -u2 "Review failed. See $log"; exit 1; }
    grep 'Style capture .*StyleRuns/' "$log"
done

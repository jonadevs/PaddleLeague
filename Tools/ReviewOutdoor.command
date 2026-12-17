#!/bin/zsh
# Mac editor preview. Run with no arguments for all seven capture sets.
set -eu
project="${0:A:h:h}"
engine="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.9/Engine}"
editor="$engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
cd "$project"
if [[ ! -x "$editor" ]]; then
    print -u2 "UE 5.9 editor missing. Set UE_ENGINE to its Engine directory."
    exit 1
fi

if [[ ${1:-} == Home ]]; then
    shift
    exec "$editor" "$project/PaddleLeague.uproject" -game -windowed -ResX=1440 -ResY=810 "$@"
fi

if [[ ${1:-} == Checks || ${1:-} == Playtest ]]; then
    mkdir -p Saved/Logs
    tests=(PaddleLeague.Camera.Enclosure PaddleLeague.Camera.LocalFade PaddleLeague.Camera.WallView PaddleLeague.Style.Swap
           PaddleLeague.Settings.StyleSwitch PaddleLeague.Menu.Flow)
    for style in Classic Stadium AlpineDusk Breakwater Cove Glasshouse PocketLeague Soundcheck BlueHour Kiln PaperValley NightMail Totality; do
        log="$project/Saved/Logs/Checks-$style.log"
        print "Checking $style cameras, enclosure, style swaps, settings and menu"
        "$editor" "$project/PaddleLeague.uproject" -game -Training "-PaddleStyle=$style" -NoGamepad -unattended -NoSound -nosplash \
            -StyleReview -NullRHI -UseFixedTimeStep -FPS=120 "-abslog=$log" \
            "-ExecCmds=Automation RunTests ${(j:+:)tests}" '-TestExit=Automation Test Queue Empty'
        for test in "${tests[@]}"; do
            grep -F 'Test Completed. Result={Success}' "$log" | grep -F "Path={$test}" ||
                { print -u2 "Missing or failed $test. See $log"; exit 1; }
        done
    done
    print "All 42 functional checks passed."
    if [[ $1 == Playtest ]]; then
        shift
        exec "$project/Tools/ReviewOutdoor.command" Home "$@"
    fi
    exit 0
fi

if (( $# )); then
    case "$1" in
        Classic|Stadium|AlpineDusk|Breakwater|Cove|Glasshouse|PocketLeague|Soundcheck|BlueHour|Kiln|PaperValley|NightMail|Totality) style="$1" ;;
        *) print -u2 'Expected Classic, Stadium, AlpineDusk, Breakwater, Cove, Glasshouse, PocketLeague, Soundcheck, BlueHour, Kiln, PaperValley, NightMail, Totality, Home, Checks or Playtest'; exit 2 ;;
    esac
    shift
    exec "$editor" "$project/PaddleLeague.uproject" -game -Training "-PaddleStyle=$style" -windowed -ResX=1440 -ResY=810 "$@"
fi

mkdir -p Saved/Logs
for style in Classic Stadium AlpineDusk Breakwater Cove Glasshouse PocketLeague Soundcheck BlueHour Kiln PaperValley NightMail Totality; do
    log="$project/Saved/Logs/Review-$style.log"
    print "Capturing $style"
    extra=()
    case "$style" in
        Cove|Glasshouse|PocketLeague|Soundcheck|BlueHour|Kiln|PaperValley|NightMail|Totality) extra=(-VenueReview) ;;
        Breakwater) extra=(-CoastReview) ;;
    esac
    "$editor" "$project/PaddleLeague.uproject" -game -Training "-PaddleStyle=$style" -NoGamepad -unattended -NoSound -nosplash \
        -StyleReview "${extra[@]}" -StyleScreens -RenderOffscreen -ResX=2560 -ResY=1440 -ForceRes -UseFixedTimeStep -FPS=120 \
        '-ExecCmds=r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,Automation RunTests PaddleLeague.Style.Samples' \
        '-TestExit=Automation Test Queue Empty' "-abslog=$log"
    grep -Eq 'Test Completed\. Result=\{Success\}.*Path=\{PaddleLeague\.Style\.Samples\}' "$log" ||
        { print -u2 "Review failed. See $log"; exit 1; }
    grep 'Style capture .*StyleRuns/' "$log"
done

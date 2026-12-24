#!/bin/bash
# Checks a staged or installed Atlas: every helper refuses the other titles, starts headless naming the commit
# the build recorded, and the MM8 native-profile GameTest chain passes in three separate processes.
# Usage: tools/check_staged_atlas.sh <atlas app> <release build dir> <output dir>
# EC_GAME_DATA overrides the Atlas game data root. Run from a checkout that holds the built commit.
set -u

if [ $# -ne 3 ]; then
    echo "usage: $0 <atlas app> <release build dir> <output dir>" >&2
    exit 2
fi
APP="$1"
BUILD="$2"
OUT="$3"
CHECKOUT=$(git rev-parse --show-toplevel) || exit 2
GAME_DATA="${EC_GAME_DATA:-$HOME/Library/Application Support/Enroth Continuum/Game Data}"
BUILT=$(sed -n 's/^commit: //p' "$BUILD/src/Bin/OpenEnroth/BUILD-INFO.txt" 2>/dev/null)
SHORT=$(git -C "$CHECKOUT" rev-parse --short "${BUILT:-HEAD}") || exit 2
TMP_ROOT=$(cd "${TMPDIR:-/tmp}" && pwd -P)
mkdir -p "$OUT"

data_path() {
    case $1 in
        mm6) echo "$GAME_DATA/MM6/app" ;;
        mm7) echo "$GAME_DATA/MM7" ;;
        mm8) echo "$GAME_DATA/MM8" ;;
    esac
}

FAIL=0
for TITLE in MM6 MM7 MM8; do
    title=$(echo "$TITLE" | tr '[:upper:]' '[:lower:]')
    exe="$APP/Contents/Helpers/$TITLE.app/Contents/MacOS/$TITLE"
    for other in mm6 mm7 mm8; do
        [ "$other" = "$title" ] && continue
        log="$OUT/$TITLE-refuse-$other.txt"
        timeout 5 "$exe" --game "$other" --headless > "$log" 2>&1
        code=$?
        if [ $code -ne 0 ] && [ $code -ne 124 ] && grep -q "This $TITLE app only accepts --game $title." "$log"; then
            echo "PASS $TITLE refuses --game $other (exit $code)"
        else
            echo "FAIL $TITLE refuses --game $other (exit $code)"
            FAIL=1
        fi
    done

    profile=$(mktemp -d "$TMP_ROOT/ec-staged-$title-XXXXXX")
    chmod 700 "$profile"
    log="$OUT/$TITLE-startup.txt"
    timeout 25 "$exe" --game "$title" --data-path "$(data_path "$title")" --user-path "$profile" --log-level info \
        --headless > "$log" 2>&1 # Headless startup idles until the timeout, exit 124.
    code=$?
    if grep -q "$SHORT" "$log"; then
        echo "PASS $TITLE startup names revision $SHORT (exit $code after the 25 s window)"
    else
        echo "FAIL $TITLE startup revision $SHORT not in log (exit $code)"
        FAIL=1
    fi
    rm -rf "$profile"
done

# The gate admits only a canonical owner-only mm8-session-profile-* folder in the system temp directory.
profile=$(mktemp -d "$TMP_ROOT/mm8-session-profile-XXXXXX")
chmod 700 "$profile"
printf 'disposable-mm8-session-profile-v1\n' > "$profile/.codex-mm8-disposable-profile"
for gate in DISABLED_WriteNativeProfile DISABLED_ReloadNativeProfile DISABLED_VerifyRetainedNativeProfile; do
    log="$OUT/native-$gate.txt"
    "$BUILD/test/Bin/GameTest/OpenEnroth_GameTest" --game mm8 --headless --data-path "$(data_path mm8)" \
        --test-path "$CHECKOUT/test/Data" --mm8-disposable-profile "$profile" \
        --gtest_also_run_disabled_tests --gtest_filter="MM8SessionPersistence.$gate" > "$log" 2>&1
    code=$?
    if [ $code -eq 0 ] && grep -q '\[  PASSED  \] 1 test' "$log"; then
        echo "PASS native profile $gate"
    else
        echo "FAIL native profile $gate (exit $code)"
        FAIL=1
    fi
done
rm -rf "$profile"

if [ $FAIL -eq 0 ]; then echo "overall PASS"; else echo "overall FAIL"; fi
exit $FAIL

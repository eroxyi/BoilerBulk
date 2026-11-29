#!/usr/bin/env bash
# sends the daily plan to your phone through ntfy.sh.
# Usage: ./notify.sh [plan_file] [topic]

set -e

DIR="$(cd "$(dirname "$0")/.." && pwd)"
PLAN="${1:-$DIR/output/daily_plan.txt}"
TOPIC="$2"

if [ ! -f "$PLAN" ]; then
    echo "no plan at $PLAN, run BoilerBulk first" >&2
    exit 1
fi

# topic: argument, then "ntfy_topic" in profile.json, then env var, then default
if [ -z "$TOPIC" ]; then
    for f in "${XDG_CONFIG_HOME:-$HOME/.config}/dining-planner/profile.json" "$DIR/data/profile.json"; do
        if [ -f "$f" ]; then
            TOPIC=$(sed -nE 's/.*"ntfy_topic"[[:space:]]*:[[:space:]]*"([^"]*)".*/\1/p' "$f" | head -n1)
            [ -n "$TOPIC" ] && break
        fi
    done
fi
TOPIC="${TOPIC:-${BOILERBULK_NTFY_TOPIC:-boilerbulk_eroxyi}}"

echo "sending to ntfy.sh/$TOPIC"
if curl -sf -H "Title: BoilerBulk Daily Plan" -H "Tags: bento,muscle" \
    --data-binary @"$PLAN" "https://ntfy.sh/$TOPIC" >/dev/null; then
    echo "sent"
else
    echo "failed to send (offline?)" >&2
fi

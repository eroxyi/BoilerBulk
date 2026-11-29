#!/usr/bin/env bash
# Sends the generated BoilerBulk meal plan to the user's phone via ntfy.sh
# Requires no accounts or API keys.

set -e

DIR="$(cd "$(dirname "$0")/.." && pwd)"
PLAN_FILE="${1:-$DIR/output/daily_plan.txt}"
PROFILE_FILE="${DIR}/data/profile.json"
XDG_PROFILE="${XDG_CONFIG_HOME:-$HOME/.config}/dining-planner/profile.json"

if [ ! -f "$PLAN_FILE" ]; then
    echo "No meal plan found at $PLAN_FILE. Run BoilerBulk first." >&2
    exit 1
fi

# Determine ntfy topic: 1) command-line arg, 2) env var, 3) profile.json
TOPIC="$2"
if [ -z "$TOPIC" ]; then
    TOPIC="$BOILERBULK_NTFY_TOPIC"
fi

if [ -z "$TOPIC" ]; then
    # Look for ntfy_topic in user's profile
    CONF=""
    if [ -f "$XDG_PROFILE" ]; then
        CONF="$XDG_PROFILE"
    elif [ -f "$PROFILE_FILE" ]; then
        CONF="$PROFILE_FILE"
    fi

    if [ -n "$CONF" ]; then
        TOPIC=$(grep -o '"ntfy_topic"[[:space:]]*:[[:space:]]*"[^"]*"' "$CONF" 2>/dev/null | head -n1 | sed -E 's/.*"ntfy_topic"[[:space:]]*:[[:space:]]*"([^"]*)".*/\1/')
    fi
fi

if [ -z "$TOPIC" ]; then
    echo "No notification topic set. Skipping phone notification."
    echo "Tip: Set 'ntfy_topic' in profile.json or set BOILERBULK_NTFY_TOPIC to receive phone alerts."
    exit 0
fi

echo "Sending daily meal plan to phone topic: $TOPIC..."

# Send via ntfy.sh messaging endpoint
if curl -s -f \
    -H "Title: BoilerBulk Daily Plan" \
    -H "Tags: bento,muscle" \
    --data-binary @"$PLAN_FILE" \
    "https://ntfy.sh/$TOPIC" >/dev/null 2>&1; then
    echo "Successfully sent daily meal plan to https://ntfy.sh/$TOPIC"
else
    echo "Warning: Notification delivery failed (network offline or ntfy unreachable)." >&2
fi

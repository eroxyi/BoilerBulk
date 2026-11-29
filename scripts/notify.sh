#!/usr/bin/env bash
# sends generated daily meal plans straight to the user's phone via ntfy.sh without requiring accounts or api keys

set -e

DIR="$(cd "$(dirname "$0")/.." && pwd)"
PLAN_FILE="${1:-$DIR/output/daily_plan.txt}"
PROFILE_FILE="${DIR}/data/profile.json"
XDG_PROFILE="${XDG_CONFIG_HOME:-$HOME/.config}/dining-planner/profile.json"

if [ ! -f "$PLAN_FILE" ]; then
    echo "No meal plan found at $PLAN_FILE. Run BoilerBulk first." >&2
    exit 1
fi

DEFAULT_TOPIC="boilerbulk_eroxyi"

# topic resolution priority: command-line arg -> profile.json setting -> env var -> dedicated default topic
TOPIC="$2"
if [ -z "$TOPIC" ]; then
    # check xdg config first, then project data directory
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
    TOPIC="$BOILERBULK_NTFY_TOPIC"
fi

if [ -z "$TOPIC" ]; then
    TOPIC="$DEFAULT_TOPIC"
fi

echo "Sending daily meal plan to phone topic: $TOPIC..."

# quiet curl with fail-on-error (-s -f) prevents spewing html into logs if network is temporarily unreachable
if curl -s -f \
    -H "Title: BoilerBulk Daily Plan" \
    -H "Tags: bento,muscle" \
    --data-binary @"$PLAN_FILE" \
    "https://ntfy.sh/$TOPIC" >/dev/null 2>&1; then
    echo "Successfully sent daily meal plan to https://ntfy.sh/$TOPIC"
else
    echo "Warning: Notification delivery failed (network offline or ntfy unreachable)." >&2
fi

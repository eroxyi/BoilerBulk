#!/usr/bin/env bash
# registers a daily cron job at 7:00 am so meal plans are computed and pushed before breakfast dining halls open

set -e

RUNNER="$(cd "$(dirname "$0")" && pwd)/run_daily.sh"
TAG="# boilerbulk"

chmod +x "$RUNNER"

# crontab -l exits with error code 1 when no crontab exists yet; '|| true' prevents set -e from aborting early
# filtering by our tag comment strips any older boilerbulk cron entry before appending the new one
{ crontab -l 2>/dev/null | grep -v "$TAG" || true; echo "0 7 * * * $RUNNER >/dev/null 2>&1 $TAG"; } | crontab -

echo "installed: runs daily at 07:00"

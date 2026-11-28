#!/usr/bin/env bash
# installs a cron job that runs run_daily.sh every day at 7:00 AM.

set -e

RUNNER="$(cd "$(dirname "$0")" && pwd)/run_daily.sh"
TAG="# boilerbulk"

chmod +x "$RUNNER"

# crontab -l fails when there's no crontab yet, hence the || true
# drop any old entry, then add the new one
{ crontab -l 2>/dev/null | grep -v "$TAG" || true; echo "0 7 * * * $RUNNER >/dev/null 2>&1 $TAG"; } | crontab -

echo "installed: runs daily at 07:00"

#!/usr/bin/env bash
set -e

# cron runs with a stripped-down path; export standard bin directories so cmake and curl are always discovered
export PATH="/usr/local/bin:/usr/bin:/bin:$PATH"

cd "$(dirname "$0")/.."
mkdir -p output
LOG="output/cron.log"

log() { echo "[$(date '+%Y-%m-%d %H:%M:%S')] $*" >> "$LOG"; }

find_binary() {
    if [ -x "build/BoilerBulk" ]; then
        echo "build/BoilerBulk"
    fi
}

binary_path=$(find_binary)

# automatically compile if binary is missing so a fresh clone works in cron without manual setup
if [ -z "$binary_path" ]; then
    log "no binary found, compiling boilerbulk..."
    cmake -S . -B build >> "$LOG" 2>&1
    cmake --build build >> "$LOG" 2>&1
    binary_path=$(find_binary)
fi

if [ -z "$binary_path" ]; then
    log "build failed, giving up"
    exit 1
fi

log "running $binary_path"
if "$binary_path" "$@" >> "$LOG" 2>&1; then
    log "plan generated successfully"
    # only push notification if the output plan actually exists
    if [ -f "output/daily_plan.txt" ]; then
        log "dispatching morning notification to phone"
        ./scripts/notify.sh output/daily_plan.txt >> "$LOG" 2>&1 || true
    fi
    log "done"
else
    exit_code=$?
    log "failed with exit code $exit_code"
    exit $exit_code
fi

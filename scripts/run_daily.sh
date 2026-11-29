#!/usr/bin/env bash
set -e

# cron's PATH is tiny, so cmake can't be found without this
export PATH="/usr/local/bin:/usr/bin:/bin:$PATH"

cd "$(dirname "$0")/.."
mkdir -p output
LOG=output/cron.log

log() { echo "[$(date '+%Y-%m-%d %H:%M:%S')] $*" >> "$LOG"; }

find_bin() {
    if [ -x "build/BoilerBulk" ]; then
        echo "build/BoilerBulk"
    fi
}

bin=$(find_bin)

if [ -z "$bin" ]; then
    log "no binary, trying to build"
    cmake -S . -B build >> "$LOG" 2>&1
    cmake --build build >> "$LOG" 2>&1
    bin=$(find_bin)
fi

if [ -z "$bin" ]; then
    log "build failed, giving up"
    exit 1
fi

log "running $bin"
if "$bin" "$@" >> "$LOG" 2>&1; then
    log "plan generated successfully"
    if [ -f "output/daily_plan.txt" ]; then
        log "dispatching morning notification"
        ./scripts/notify.sh output/daily_plan.txt >> "$LOG" 2>&1 || true
    fi
    log "done"
else
    code=$?
    log "failed with exit code $code"
    exit $code
fi

#!/bin/bash
# Prints the next unused finding ID (F-001, F-002, ...). Safe to call from several agents at once.
# Usage: /opt/qink-review/next-id.sh "<area> <one-line title>"   (the note is logged, to trace IDs)
set -euo pipefail
dir=/opt/qink-review
exec 9> "$dir/id.lock"
flock 9
n=$(cat "$dir/id.counter" 2>/dev/null || echo 0)
n=$((n + 1))
echo "$n" > "$dir/id.counter"
id=$(printf 'F-%03d' "$n")
echo "$id $(date -u +%H:%M:%S) ${1:-}" >> "$dir/id.log"
echo "$id"

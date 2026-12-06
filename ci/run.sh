#!/usr/bin/env bash
#
# Run a CI step's command. If it fails, also post the last 40 lines of
# its output as a GitHub error annotation: annotations can be read
# through the public API without logging in, job logs can't.
#
#   ci/run.sh COMMAND [ARGS...]

log="$(mktemp)"
"$@" 2>&1 | tee "$log"
status=${PIPESTATUS[0]}
if [ "$status" -ne 0 ]; then
  msg=$(tail -n 40 "$log" | sed 's/%/%25/g; s/\r//g' | awk '{ printf "%s%%0A", $0 }')
  echo "::error title=$(basename "$1") failed (exit $status)::$msg"
fi
rm -f "$log"
exit "$status"

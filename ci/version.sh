#!/usr/bin/env bash
#
# Print VERSION=x.y.z for $GITHUB_ENV: from the tag on a tag build
# (v1.2.3 -> 1.2.3; v1.2.3-beta1 -> 1.2.3), otherwise the default in
# CMakeLists.txt.

set -euo pipefail
cd "$(dirname "$0")/.."

if [ "${GITHUB_REF_TYPE:-}" = tag ]; then
  v="${GITHUB_REF_NAME#v}"
  v="${v%%-*}"
else
  v=$(sed -n 's/^set(UNRACKED_VERSION "\([^"]*\)".*/\1/p' CMakeLists.txt)
fi
if ! [[ "$v" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
  echo "bad version '$v' (tags must be vMAJOR.MINOR.PATCH)" >&2
  exit 1
fi
echo "VERSION=$v"

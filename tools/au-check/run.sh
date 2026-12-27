#!/bin/bash
# Checks that the built Audio Unit tells its host when a setting changes
# (au_settings_check.mm says what it looks at). macOS only.
#
# Usage: tools/au-check/run.sh "<path>/Biltroy Scope.component"
#
# Builds the check, then runs it natively and, where Rosetta is installed on
# an Apple Silicon Mac, on the bundle's Intel slice too. The bundle needn't be
# installed. It needs a logged-in session: Scope's window opens for a moment.
# It runs with a home folder of its own, with Scope's update check off, so it
# neither changes your Scope settings nor asks the download server.
set -euo pipefail
[ $# -eq 1 ] && [ -d "$1" ] || { echo "usage: $0 <AU bundle>" >&2; exit 2; }
here="$(cd "$(dirname "$0")" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# No -Werror: a release tag's build must not fail on a newer compiler's warning.
clang++ -std=c++17 -fobjc-arc -O1 -Wall -Wextra \
  -arch arm64 -arch x86_64 -mmacosx-version-min=11.0 \
  -framework AudioToolbox -framework Cocoa \
  -o "$work/au_settings_check" "$here/au_settings_check.mm"

settings="$work/home/Library/Application Support/Biltroy Audio"
mkdir -p "$settings"
echo '<?xml version="1.0" encoding="UTF-8"?><PROPERTIES><VALUE name="updateCheck" val="0"/></PROPERTIES>' \
  > "$settings/Biltroy Scope.settings"
export CFFIXED_USER_HOME="$work/home"

echo "== AU settings check, $(uname -m): $1 =="
"$work/au_settings_check" "$1"
[ "$(uname -m)" = "arm64" ] || exit 0
if arch -x86_64 /usr/bin/true 2>/dev/null; then
  echo "== AU settings check, x86_64 under Rosetta: $1 =="
  arch -x86_64 "$work/au_settings_check" "$1"
elif [ -n "${CI:-}" ]; then
  echo "::error::Rosetta is not installed on this runner: the AU's Intel slice can't be checked"
  exit 1
else
  echo "Rosetta is not installed: the Intel slice was not checked"
fi

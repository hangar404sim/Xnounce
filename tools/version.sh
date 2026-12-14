#!/usr/bin/env bash
# Prints the version from CMakeLists.txt: "X.Y.Z-rc.N" for a release candidate, "X.Y.Z" for a final release
# (project(Xnounce VERSION X.Y.Z) and set(XN_PRERELEASE "rc.N"), docs/ARCHITECTURE.md § 6).
#
#   tools/version.sh          the full version
#   tools/version.sh --base   X.Y.Z only (the CHANGELOG.md section)
set -euo pipefail

die() { echo "version.sh: $*" >&2; exit 1; }

cmakelists="$(cd "$(dirname "$0")/.." && pwd)/CMakeLists.txt"
version=$(sed -n 's/^project(Xnounce VERSION \([0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*\)[ )].*/\1/p' "$cmakelists")
[ -n "$version" ] || die "no project(Xnounce VERSION X.Y.Z ...) in CMakeLists.txt"
grep -q '^set(XN_PRERELEASE "[^"]*")' "$cmakelists" || die "no set(XN_PRERELEASE \"...\") in CMakeLists.txt"
pre=$(sed -n 's/^set(XN_PRERELEASE "\([^"]*\)").*/\1/p' "$cmakelists")

case "${1:-}" in
    --base) echo "$version"; exit 0 ;;
    "") ;;
    *) die "usage: tools/version.sh [--base]" ;;
esac

if [ -z "$pre" ]; then
    echo "$version"
elif [[ $pre =~ ^rc\.[1-9][0-9]*$ ]]; then
    echo "$version-$pre"
else
    die "XN_PRERELEASE must be empty or rc.N (N from 1), not \"$pre\""
fi

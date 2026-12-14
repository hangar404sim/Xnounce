#!/usr/bin/env bash
# Renders the README's pictures: docs/header.png and docs/img/ad-*.png, from
# the HTML in this folder and the window pictures of xn_shots (run that
# first). Needs Google Chrome or Chromium (headless). Usage, from the
# repository root:
#   cmake --preset dev -DXN_SHOTS=ON && cmake --build --preset dev --target xn_shots
#   build/dev/xn_shots docs/img && tools/readme_art/render.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
chrome="${CHROME:-$(command -v google-chrome || command -v chromium || command -v chromium-browser || true)}"
if [[ -z "$chrome" ]]; then
  echo "render.sh: no Chrome or Chromium found (set CHROME)" >&2
  exit 1
fi
# A throwaway profile, so the user's own browser profile is never touched.
profile="$(mktemp -d)"
trap 'rm -rf "$profile"' EXIT
shoot() {  # template, output, width, height
  "$chrome" --headless=new --user-data-dir="$profile" --disable-gpu \
    --hide-scrollbars --no-first-run --no-default-browser-check \
    --force-device-scale-factor=1 --default-background-color=00000000 \
    --allow-file-access-from-files --window-size="$3,$4" \
    --screenshot="$2" "file://$here/$1" >/dev/null 2>&1
  echo "wrote ${2#"$root"/}"
}
mkdir -p "$root/docs/img"
shoot header.html "$root/docs/header.png" 2400 900
for ad in boarding timeline packs sound; do
  shoot "$ad.html" "$root/docs/img/ad-$ad.png" 1600 1100
done

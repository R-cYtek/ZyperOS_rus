#!/bin/sh
# Puts the Google and Apple sign-in keys into Cloudflare:
#
#   sh tools/set-signins.sh dev     the try-out Board (wrangler.dev.toml)
#   sh tools/set-signins.sh prod    the Board on zyperos.com
#
# Each "Continue with ..." button shows once its keys are there. Pasted
# values go straight to wrangler; nothing is written to the screen or a file.
set -eu
cd "$(dirname "$0")/.."
case "${1:-}" in
	dev) C="-c wrangler.dev.toml" ;;
	prod) C="" ;;
	*) echo "usage: sh tools/set-signins.sh dev|prod [path/to/AuthKey_XXXXXXXXXX.p8]"; exit 2 ;;
esac
if [ "$(node -p 'process.versions.node.split(".")[0]' 2>/dev/null || echo 0)" -lt 22 ]; then
	echo "Node 22 or newer first: nvm use 24"; exit 1
fi
export WRANGLER_HIDE_BANNER=true
# shellcheck disable=SC2086
put() { npx wrangler secret put "$1" $C; }

echo "1/6 Google: Cloud Console > APIs & Services > Credentials > the web client > Client ID. Paste it here."
put GOOGLE_CLIENT_ID
echo "2/6 Google: the same client's Client secret. Paste it here."
put GOOGLE_CLIENT_SECRET
echo "3/6 Apple: the Services ID's identifier (for example com.zyperos.board). Paste it here."
put APPLE_SERVICES_ID
echo "4/6 Apple: your Team ID (developer.apple.com > Membership details). Paste it here."
put APPLE_TEAM_ID
echo "5/6 Apple: the Sign in with Apple key's Key ID (Keys > the key). Paste it here."
put APPLE_KEY_ID
KEY="${2:-}"
if [ -z "$KEY" ]; then printf "6/6 Apple: the path of the downloaded AuthKey_XXXXXXXXXX.p8 file: "; read -r KEY; fi
case "$KEY" in "~/"*) KEY="$HOME/${KEY#"~/"}" ;; esac
[ -f "$KEY" ] || { echo "No file at $KEY"; exit 1; }
put APPLE_PRIVATE_KEY < "$KEY"
echo "Done. The Google and Apple buttons show on the sign-in page now."

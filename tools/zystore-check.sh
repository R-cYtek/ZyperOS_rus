#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-zystore, its second half: the app store's engine (store/,
# docs/apps.md "On the handheld") end to end on this computer, with no
# handheld. The program is the check's build of it (-DZYSTORE_CHECK,
# store/store.h), the only one that takes its keys, its catalog and its zyapp
# from here: a throwaway key from tools/catalog-key.sh, lists signed with it,
# a small web server on this computer for the catalog and its packs, and a
# stand-in for `zyapp extract` (a pack here is a tar file; the real one is a
# squashfs image that only root on Linux mounts, tools/zyapp-check.sh).
#
#   refresh  a good list is taken and kept; one signed by another key, one
#            with a changed byte, one with a lower seq, one of a later
#            level, and lists whose ids and card folders would leave Apps
#            are each refused with the old one kept; no network keeps it too;
#            an image with no key has no store
#   install  a good pack lands every file; what the words do not cover is
#            asked for and nothing is fetched; a changed byte, a wrong size
#            (both ways), a manifest of another id, build or asks, a pack
#            with no manifest, no room and a stopped build are each refused
#            with nothing of it on the card; a download cut in the middle
#            goes on from where it stopped; ids that are paths do nothing
#   update   the new pack over the old with its data and its allowed words
#            kept; one that asks for more waits for a yes; one that fails
#            leaves the older build as it was; an app from the card and a
#            running app are left alone
#   stop     gate refuses and state.txt says stopped, also after state.txt
#            was overwritten by hand; the build is the pack's own, whatever
#            the manifest beside it claims and whatever zyapp's status said
#            of the icon; a pack that does not say its build (no pack, no
#            manifest, another app's, no zyapp) is stopped too where a stop
#            line names the app, and no pack is opened where none does; with
#            no list a handheld starts its apps
#   image    the list the system's image brought holds where the card keeps
#            none, keeps a spoiled one or keeps an older one, with its
#            signature checked as the card's is; the card's newer one holds
#            over it, and no list older than it is taken from the catalog
#   remove   the folder goes with its data, the card folder stays, a link is
#            never followed
#   art      the icon and pictures, each checked, none fetched twice; of
#            several apps in one run every icon first, then the first app's
#            pictures, each in place as it comes, four at once at the most
#            and on connections that are kept
#   auto     the list once a day, updates that ask for nothing new, never a
#            running app's, stopped by the card's floor and by no network
#   card     the whole card as a word: read and kept, never granted without
#            its own yes, an install and an update that ask for it answered
#            with status 6 until then, and an update that adds it waiting
#
# And the wiring: the cross build and the image's "has" line, which says
# store only for an image with zystore and a key (plastron's has-store.sh,
# run here on scratch folders); the build an image carries has no way to be
# pointed at other keys; one copy runs at a time.
#
# Under AddressSanitizer and UBSan where the compiler has them: a line of
# theirs in any run fails it. Skips without libcrypto, libcurl or OpenSSL 3.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/build-native/zystore.check
SHIP=$ROOT/build-native/zystore
T=$ROOT/build-native/zystore-check.d
fails=0

ok()   { echo "  ok   $*"; }
bad()  { echo "  FAIL $*"; fails=$((fails + 1)); }
expect() { # expect WHAT ACTUAL WANTED
	if [ "$2" = "$3" ]; then ok "$1"; else bad "$1: got '$2', wanted '$3'"; fi
}
have() { grep -qF -- "$2" "$1" 2> /dev/null; }

cd "$ROOT" || exit 1

# --- the wiring ---------------------------------------------------------------
echo "the build and the image"
MK=plastron/buildroot/package/zyperos/zyperos.mk
grep -q '^HELPER_ELF_store := $(BUILD)/zystore$' mk/cross.mk &&
	grep -q '^$(BUILD)/zystore: $(STORE_SRC) store/store.h ' mk/cross.mk &&
	ok "a device with the store builds zystore (mk/cross.mk, its helper \"store\")" ||
	bad "mk/cross.mk does not build zystore for the helper \"store\""
grep -q '$(INSTALL) -D -m 0755 $(@D)/$(ZYPEROS_BUILD_DIR)/zystore $(TARGET_DIR)/usr/lib/zyperos/zystore' $MK &&
	grep -q '$(if $(filter store,$(ZYDEV_HELPERS)),$(ZYPEROS_INSTALL_ZYSTORE))' $MK &&
	ok "its image carries it in /usr/lib/zyperos, beside zyrun and zyapp (plastron's package/zyperos)" ||
	bad "plastron's package/zyperos does not put zystore in /usr/lib/zyperos for a device with the store"
# The "has" line is written first, the keys next, zystore and its word last
n_sys=$(grep -n '^	$(ZYPEROS_INSTALL_SYSTEM)$' $MK | cut -d: -f1)
n_keys=$(grep -n '^	$(ZYPEROS_INSTALL_CATALOG_KEYS)$' $MK | cut -d: -f1)
n_store=$(grep -n '^	$(if $(filter store,$(ZYDEV_HELPERS)),$(ZYPEROS_INSTALL_ZYSTORE))$' $MK | cut -d: -f1)
[ -n "$n_sys" ] && [ -n "$n_keys" ] && [ -n "$n_store" ] && [ "$n_sys" -lt "$n_store" ] && [ "$n_keys" -lt "$n_store" ] &&
	grep -q '^	sh $(ZYPEROS_PKGDIR)/has-store.sh $(TARGET_DIR)$' $MK &&
	ok "and the \"has\" line gets its word after the keys and zystore are in the image (has-store.sh)" ||
	bad "plastron's package/zyperos does not run has-store.sh after the keys and zystore are installed"
with=
for d in config/device/*.mk; do
	h=" $(sed -n 's/^ZYDEV_HELPERS = *//p' "$d") "
	case $h in *" store "*) s=1 ;; *) s=0 ;; esac
	case $h in *" apps "*) a=1 ;; *) a=0 ;; esac
	[ $s = $a ] || { bad "$d: the store's engine goes with the box: helper apps $a, helper store $s"; with=bad; }
	[ $s = 1 ] && [ "$with" != bad ] && with="$with $(basename "$d" .mk)"
done
[ "$with" = bad ] || [ -z "$with" ] || ok "each device with the helper \"apps\" has the helper \"store\", and no other:$with"
[ -n "$with" ] || bad "no device has the helper \"store\""
grep -q '^ZYSTORE=/usr/lib/zyperos/zystore$' sd/zyperos/launch.sh &&
	grep -q '^APP_RUNNING=/tmp/zyperos_app_running$' sd/zyperos/launch.sh &&
	grep -q '^#define STORE_RUNNING  *"/tmp/zyperos_app_running"$' store/store.h &&
	ok "launch.sh asks the image's zystore, and names the running app where zystore reads it" ||
	bad "launch.sh and store/store.h do not agree on zystore's place or the running app's file"
# The list an image brings (res/apps/lists): where zystore looks
grep -q '^#define STORE_IMAGE_LISTS  *"/usr/share/zyperos/catalog"$' store/store.h &&
	grep -q '^	for l in $(@D)/res/apps/lists/apps-\*.txt; do ' $MK &&
	grep -q '$(INSTALL) -m 0644 "$$l" $(TARGET_DIR)/usr/share/zyperos/catalog/' $MK &&
	ok "an image with the store gets res/apps/lists in the folder zystore looks in (STORE_IMAGE_LISTS)" ||
	bad "plastron's package/zyperos does not put res/apps/lists where store/store.h's STORE_IMAGE_LISTS says"

rm -rf "$T"
mkdir -p "$T"

# The "has" line's word, by the script the image's build runs
HS=plastron/buildroot/package/zyperos/has-store.sh
img() { # img NAME HAS-LINE: a scratch image's /etc and /usr/lib
	mkdir -p "$T/img/$1/etc/zyperos/catalog-keys" "$T/img/$1/usr/lib/zyperos"
	printf 'version 1.2.0\nupdate 1\ndevice some\n%s\n' "$2" > "$T/img/$1/etc/zyperos/system"
}
has() { sed -n 's/^has//p' "$T/img/$1/etc/zyperos/system"; }
img both "has usbdrive apps"
: > "$T/img/both/etc/zyperos/catalog-keys/0123456789abcdef.pem"
printf '#!/bin/sh\n' > "$T/img/both/usr/lib/zyperos/zystore"; chmod +x "$T/img/both/usr/lib/zyperos/zystore"
sh $HS "$T/img/both"
expect "an image with zystore and a key: its \"has\" line says store" "$(has both)" " usbdrive apps store"
sh $HS "$T/img/both"
expect "  ...once, however often it is installed" "$(has both)" " usbdrive apps store"
expect "  ...and no other line changed" "$(head -n 3 "$T/img/both/etc/zyperos/system" | tr '\n' ';')" "version 1.2.0;update 1;device some;"
img nokey "has usbdrive apps"
printf '#!/bin/sh\n' > "$T/img/nokey/usr/lib/zyperos/zystore"; chmod +x "$T/img/nokey/usr/lib/zyperos/zystore"
sh $HS "$T/img/nokey"
expect "an image with zystore and no key: no store" "$(has nokey)" " usbdrive apps"
img noprog "has apps"
: > "$T/img/noprog/etc/zyperos/catalog-keys/0123456789abcdef.pem"
sh $HS "$T/img/noprog"
expect "an image with a key and no zystore: no store" "$(has noprog)" " apps"
img bare "has"
: > "$T/img/bare/etc/zyperos/catalog-keys/0123456789abcdef.pem"
printf '#!/bin/sh\n' > "$T/img/bare/usr/lib/zyperos/zystore"; chmod +x "$T/img/bare/usr/lib/zyperos/zystore"
sh $HS "$T/img/bare"
expect "an image whose \"has\" line was empty" "$(has bare)" " store"

# The catalog's repository has one spelling, tarikbc/ZyperOS-Apps, wherever
# it is named: the address in every system image (store/store.h), the
# Board's setting and its default, the tests and the texts. GitHub takes
# the name in any case and answers an old name for a while; an image that
# shipped another spelling would hang on that. (The folder of the apps'
# process groups, zyperos-apps with no owner before it, is another thing.)
named=$(git grep -n -i '[t]arikbc/zyperos-apps' 2> /dev/null)
other=$(printf '%s\n' "$named" | grep -v 'tarikbc/ZyperOS-Apps' | cut -d: -f1,2 | tr '\n' ' ')
if [ -z "$named" ]; then
	[ -e .git ] && bad "no file names the catalog's repository (tarikbc/ZyperOS-Apps): this row read nothing" ||
		echo "  skipped: no git here to list the files that name the catalog's repository"
elif [ -n "$(printf '%s' "$other" | tr -d ' ')" ]; then
	bad "the catalog's repository is spelled another way than tarikbc/ZyperOS-Apps in: $other"
else
	grep -q '^#define STORE_SOURCE  *"https://github.com/tarikbc/ZyperOS-Apps/releases/latest/download/"$' store/store.h &&
		grep -q '^APPS_REPO = "tarikbc/ZyperOS-Apps"$' portal/wrangler.toml &&
		grep -q 'env.APPS_REPO || "tarikbc/ZyperOS-Apps"' portal/src/apps-github.js &&
		ok "the catalog's repository is tarikbc/ZyperOS-Apps in each of the $(printf '%s\n' "$named" | wc -l | tr -d ' ') lines that name it: the store's address, the Board's setting and its default among them" ||
		bad "store/store.h, portal/wrangler.toml or portal/src/apps-github.js does not name tarikbc/ZyperOS-Apps"
fi
# And where the Board compares a name GitHub sent, it compares without regard
# to case, as GitHub does
[ "$(grep -c 'toLowerCase() [!=]== repoOf(env).toLowerCase()' portal/src/apps-hook.js portal/src/apps-github.js | awk -F: '{ n += $2 } END { print n }')" = 4 ] &&
	! grep -n 'full_name.*[!=]==' portal/src/apps-hook.js portal/src/apps-github.js | grep -v toLowerCase | grep -q . &&
	ok "the Board holds a delivery's repository, a pull request's base, a status's link and the App's one repository to the catalog without regard to case" ||
	bad "the Board compares a repository's name from GitHub by its letters' case (portal/src/apps-hook.js, apps-github.js)"

# The handhelds' compiler for apps, which the catalog builds every app with:
# a release makes it and carries it, a candidate only when asked, a kit never
REL=tools/release.sh
# shellcheck disable=SC2016 # the script's own words
grep -q 'make -C "$PLASTRON" sdk-toolchain VERSION="$VERSION"' $REL &&
	grep -q 'RELEASE_FILES="$RELEASE_FILES $SDKTC_FILE"' $REL &&
	grep -q 'stop "no zyperos-sdk-toolchain-$VERSION-linux-<cpu>.tar.xz in' $REL &&
	ok "a release makes the handhelds' compiler for apps, puts it in its files and SHA256SUMS, and stops without it (tools/release.sh)" ||
	bad "tools/release.sh does not make the handhelds' compiler for apps a file of the release"
# shellcheck disable=SC2016
grep -q '^NAME=zyperos-sdk-toolchain-$VERSION-linux-$(uname -m)$' plastron/scripts/sdk-toolchain.sh &&
	grep -q 'zyperos-sdk-toolchain-"$VERSION"-linux-\*.tar.xz' $REL &&
	ok "  ...by the name plastron's sdk-toolchain.sh gives it" ||
	bad "tools/release.sh and plastron's sdk-toolchain.sh name the compiler's file differently"
sed -n "/^# The handhelds' compiler for apps (see the top)/,/^sdk_toolchain_file() {/p" $REL | sed '$d' > "$T/sdktc.sh"
tc() { # tc KIT RC ASKED: what the release script decides
	( KIT=$1 RC=$2 SDKTC=$3; usage() { echo usage; exit 0; }; . "$T/sdktc.sh"; echo "${SDKTC:-none}" )
}
expect "  ...in every release, in a candidate only with --sdk-toolchain, never in a kit" \
	"$(tc "" 0 ""):$(tc "" 0 1):$(tc "" 1 ""):$(tc "" 1 1):$(tc pixel2 0 ""):$(tc pixel2 0 1)" "1:1:none:1:0:usage"

# --- what the rest needs ------------------------------------------------------
if ! pkg-config --exists libcrypto libcurl 2>/dev/null; then
	echo "skipped: no libcrypto or libcurl here"
	echo "zystore: $fails failed"
	[ $fails = 0 ]; exit
fi
case $(openssl version 2>/dev/null) in
"OpenSSL "[3-9]*|"OpenSSL "[1-9][0-9]*) ;;
*) echo "skipped: no OpenSSL 3 here for Ed25519"; echo "zystore: $fails failed"; [ $fails = 0 ]; exit ;;
esac
[ -x "$BIN" ] && [ -x "$SHIP" ] || { echo "FAIL no $BIN or $SHIP: make check-zystore builds them" >&2; exit 1; }

# The lists in res/apps/lists: only ones the store's own keys signed, each for
# the level its name says. Here, since a signature is read with OpenSSL 3
api=$(sed -n 's/^#define ZY_API  *\([0-9][0-9]*\).*/\1/p' sdk/include/zyper/zyper.h)
lists=
for l in res/apps/lists/apps-*.txt; do
	[ -f "$l" ] || continue
	n=${l##*/apps-}; n=${n%.txt}
	if ! sh tools/catalog-key.sh verify "$l" > /dev/null 2>&1; then
		bad "$l is signed by no key in res/apps/keys"
	elif [ "$(sed -n '3s/^api //p' "$l")" != "$n" ]; then
		bad "$l is a list for another level than its name's"
	else
		lists="$lists $n"
	fi
done
case "$lists " in
" ") echo "  no list in res/apps/lists: an image built from here brings none" ;;
*" $api "*) ok "the lists an image brings are signed by the store's key, and level $api, this system's, is among them:$lists" ;;
*) bad "res/apps/lists has a list, and none for level $api, which this system asks for:$lists" ;;
esac

CARD=$T/card
WWW=$T/www
REQ=$T/requests
mkdir -p "$CARD/ZyperOS" "$WWW/packs" "$WWW/art" "$T/src" "$T/nokeys" "$T/outside"
echo "the player's own" > "$T/outside/keep.txt"
: > "$REQ"

# The keys: the store's, and one no image has
ZYPEROS_CATALOG_KEYS=$T/keys ZYPEROS_UPDATE_KEYS=$T/update-keys sh tools/catalog-key.sh new "$T/key.pem" > /dev/null 2>&1 ||
	{ echo "FAIL tools/catalog-key.sh new"; exit 1; }
ZYPEROS_CATALOG_KEYS=$T/keys2 ZYPEROS_UPDATE_KEYS=$T/update-keys sh tools/catalog-key.sh new "$T/other.pem" > /dev/null 2>&1 ||
	{ echo "FAIL tools/catalog-key.sh new (a second key)"; exit 1; }

# zyapp's stand-in: extract alone, a pack being a tar file here
cat > "$T/zyapp" <<EOF
#!/bin/sh
echo "zyapp \$*" >> "$T/zyapp-calls"
[ "\$1" = extract ] && [ \$# = 3 ] || exit 125
tar -xf "\$2" -C "\$3" zyper.manifest 2> /dev/null || { echo "zyapp: \$2 is no pack" >&2; exit 125; }
for f in icon.png about.txt news.txt; do
	rm -f "\$3/\$f"
	tar -xf "\$2" -C "\$3" "\$f" 2> /dev/null
done
exit 0
EOF
chmod +x "$T/zyapp"
# And one that copies everything out and then ends as the real one does for
# an icon over its size: the manifest is there, the status is 125
printf '#!/bin/sh\n"%s" "$@"\nexit 125\n' "$T/zyapp" > "$T/zyapp-125"
chmod +x "$T/zyapp-125"

# The catalog's server: every request written down with its range, a pack
# cut in the middle while $T/cut is there, and one that comes half and then
# says nothing while $T/cut.stall is. It keeps a connection for the next
# request, as the catalog's does, and writes down which one each came on
# ($T/cut.conns). A file waits while $T/cut.hold/<its name> is there
cat > "$T/serve.py" <<'PY'
import http.server, os, socket, sys
import time
root, portfile, log, cut = sys.argv[1:5]
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def do_GET(self):
        rel = self.path.lstrip('/')
        path = os.path.normpath(os.path.join(root, rel))
        rng = self.headers.get('Range', '')
        with open(log, 'a') as f:
            f.write('GET /%s %s\n' % (rel, rng[6:] if rng.startswith('bytes=') else '-'))
        with open(cut + '.conns', 'a') as f:
            f.write('%d /%s\n' % (self.client_address[1], rel))
        while os.path.exists(os.path.join(cut + '.hold', os.path.basename(rel))):
            time.sleep(0.02)
        if rel.startswith('broken/'):
            self.send_error(500); return
        if not path.startswith(root + os.sep) or not os.path.isfile(path):
            self.send_error(404); return
        data = open(path, 'rb').read()
        a, b = 0, len(data) - 1
        if rng.startswith('bytes='):
            x, y = rng[6:].split('-')
            a, b = int(x), int(y) if y else len(data) - 1
            if a >= len(data):
                self.send_error(416); return
            self.send_response(206)
            self.send_header('Content-Range', 'bytes %d-%d/%d' % (a, b, len(data)))
        else:
            self.send_response(200)
        body = data[a:b + 1]
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        if os.path.exists(cut) and path.endswith('.zyper'):
            self.wfile.write(body[:len(body) // 2])
            self.wfile.flush()
            self.connection.shutdown(socket.SHUT_RDWR)
            self.close_connection = True
            return
        if os.path.exists(cut + '.stall') and path.endswith('.zyper'):
            self.wfile.write(body[:len(body) // 2])
            self.wfile.flush()
            time.sleep(60)
            self.close_connection = True
            return
        self.wfile.write(body)
    def log_message(self, *a): pass
s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H)
open(portfile + '.tmp', 'w').write(str(s.server_address[1]))
os.rename(portfile + '.tmp', portfile)
s.serve_forever()
PY
python3 "$T/serve.py" "$WWW" "$T/port" "$REQ" "$T/cut" &
srv=$!
trap 'kill $srv 2> /dev/null' EXIT
i=0
while [ ! -s "$T/port" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
[ -s "$T/port" ] || { echo "FAIL the check's web server did not start"; exit 1; }
HERE="http://127.0.0.1:$(cat "$T/port")/"
NOWHERE="http://127.0.0.1:1/"

# One run of the check's build on the card: its exit status in $rc, its
# output in $T/out and $T/err. SRC, KEYS, FREE and RUNNING are the stand-ins
# a case changes.
SRC=$HERE
KEYS=$T/keys
IMAGE=$T/no-image-list
FREE=
RUNNING=$T/running
ZYAPP=$T/zyapp
# What stands in for "https://<host>/" in every address: the check's own
# server. Empty for the one row that asks a real https address.
MIRROR=$HERE
run() {
	ZYSTORE_CHECK_IMAGE=$IMAGE \
	ZYSTORE_CHECK_KEYS=$KEYS ZYSTORE_CHECK_SOURCE=$SRC ZYSTORE_CHECK_MIRROR=$MIRROR ZYSTORE_CHECK_ZYAPP=$ZYAPP \
		ZYSTORE_CHECK_RUNNING=$RUNNING ZYSTORE_CHECK_FREE=$FREE "$BIN" "$@" --card "$CARD" > "$T/out" 2> "$T/err"
	rc=$?
	if grep -q 'Sanitizer\|runtime error' "$T/err"; then
		bad "zystore $*: a sanitizer stopped it: $(grep -m1 'Sanitizer\|runtime error' "$T/err")"
	fi
}
# The same in the background, for a signal: its pid in $bg
start() {
	ZYSTORE_CHECK_IMAGE=$IMAGE \
	ZYSTORE_CHECK_KEYS=$KEYS ZYSTORE_CHECK_SOURCE=$SRC ZYSTORE_CHECK_MIRROR=$HERE ZYSTORE_CHECK_ZYAPP=$T/zyapp \
		ZYSTORE_CHECK_RUNNING=$RUNNING ZYSTORE_CHECK_FREE=$FREE "$BIN" "$@" --card "$CARD" > "$T/out" 2> "$T/err" &
	bg=$!
}
# Wait, 10 s at most, until a download of at least $2 bytes is at $1
coming() {
	i=0
	while [ $i -lt 100 ]; do
		[ -f "$1" ] && [ "$(size "$1")" -ge "$2" ] && return 0
		sleep 0.1
		i=$((i + 1))
	done
	return 1
}
ST=$CARD/Apps/.store
state() { sed -n 's/^state //p' "$ST/status"; }
field() { sed -n "s/^$1 //p" "$ST/status"; }
lines() { tr '\n' ';' < "$ST/$state_name"; }
size() { wc -c < "$1" | tr -d ' '; }
sha() { shasum -a 256 "$1" | cut -c1-64; }
asked() { grep -c "^GET /$1 " "$REQ"; }
# Nothing of an app on the card: no folder, no download
none_of() { [ ! -e "$CARD/Apps/$1" ] && [ -z "$(ls -A "$CARD/Apps/.partial" 2> /dev/null | grep "^$1-")" ]; }

# pack NAME ID BUILD VERSION [EXTRA]: $WWW/packs/NAME.zyper, a tar with the
# manifest, an icon, a text and 200 KB of its own
pack() {
	d=$T/src/$1
	mkdir -p "$d"
	{
		printf 'zyper-pack 1\nid %s\nname Some App\nby kaori\nkind games\nwhat Puzzle game\nline One line.\n' "$2"
		printf 'version %s\nbuild %s\napi 1\nruntime native\nexec bin/aarch64/app\nlicense MIT\n' "$4" "$3"
		printf 'source https://git.example.org/kaori/app\n'
		[ -z "${5:-}" ] || printf '%s\n' "$5"
	} > "$d/zyper.manifest"
	echo "icon of $1" > "$d/icon.png"
	echo "about $1" > "$d/about.txt"
	head -c 200000 /dev/urandom > "$d/payload.bin"
	tar -cf "$WWW/packs/$1.zyper" -C "$d" zyper.manifest icon.png about.txt payload.bin
}
# rec NAME ID BUILD VERSION [EXTRA [SIZE]]: the list's record for that pack
rec() {
	f=$WWW/packs/$1.zyper
	printf 'app %s %s %s\nname Some App\nby kaori\nkind games\nwhat Puzzle game\nline One line.\napi 1\nruntime native\n' "$2" "$3" "$4"
	[ -z "${5:-}" ] || printf '%s\n' "$5"
	s=${6:-$(size "$f")}
	printf 'size %s %s\nsha256 %s\nurl https://apps.example.org/packs/%s.zyper\nend-app\n' "$s" "$((s + 4096))" "$(sha "$f")" "$1"
}
# sign SEQ KEY KEYS OUT [LEVEL]: the records on standard input as a signed list
client_api=${ZYSTORE_FIXTURE_API:-2}
refresh_stamp=refreshed-$client_api
state_name=state-$client_api.txt
if [ "$client_api" = 1 ]; then
	refresh_stamp=refreshed
	state_name=state.txt
fi
case $client_api in 1|2) ;; *) exit 2 ;; esac
sign() {
	{ printf 'zyper-catalog 1\nseq %s\napi %s\n' "$1" "${5:-$client_api}"; cat; } > "$T/body"
	printf 'end %s\n' "$(grep -c '^app ' "$T/body")" >> "$T/body"
	ZYPEROS_CATALOG_KEYS=$3 ZYPEROS_UPDATE_KEYS=$T/update-keys sh tools/catalog-key.sh sign "$T/body" "$4" "$2" > "$T/sign.out" 2>&1 ||
		bad "the check could not sign a list: $(cat "$T/sign.out")"
}
publish() { sign "$1" "$T/key.pem" "$T/keys" "$T/list-$1.txt"; cp "$T/list-$1.txt" "$WWW/apps-$client_api.txt"; }
flip() { # flip FILE OFFSET: one byte of it changed, its size the same
	python3 -c 'import sys
p, at = sys.argv[1], int(sys.argv[2])
d = bytearray(open(p, "rb").read()); d[at] ^= 0x20; open(p, "wb").write(bytes(d))' "$1" "$2"
}

ASKS2='asks rumble When a line clears
asks lights They count your lines'
BOOKS='asks internet To fetch a cover
folder Books'
WHY='It sent data it did not say it would.'

pack block-drop-32 block-drop 32 3.2.0 "$ASKS2"
pack page-turner-1 page-turner 1 1.0 "$BOOKS"
pack dice-tray-1 dice-tray 1 1.0
pack lap-timer-1 lap-timer 1 1.0
pack moss-quest-9 moss-quest 9 0.9.3
pack spare-1 spare 1 1.0
pack slow-app-1 slow-app 1 1.0
pack bad-byte-1 bad-byte 1 1.0
pack bad-more-1 bad-more 1 1.0
pack bad-less-1 bad-less 1 1.0
pack wrong-id-1 other-app 1 1.0
pack wrong-build-8 wrong-build 7 1.0
pack wrong-asks-1 wrong-asks 1 1.0 'asks internet For scores'
pack no-manifest-1 no-manifest 1 1.0
tar -cf "$WWW/packs/no-manifest-1.zyper" -C "$T/src/no-manifest-1" icon.png payload.bin
for p in bd-icon bd-1 bd-2; do head -c 3000 /dev/urandom > "$WWW/art/$p.png"; done
art() { printf '%s %s %s https://apps.example.org/art/%s.png' "$1" "$(sha "$WWW/art/$2.png")" "$(size "$WWW/art/$2.png")" "$2"; }
BDART="$(art icon bd-icon)
$(art shot bd-1)
$(art shot bd-2)"

list10() {
	rec block-drop-32 block-drop 32 3.2.0 "$ASKS2
$BDART"
	rec page-turner-1 page-turner 1 1.0 "$BOOKS"
	rec dice-tray-1 dice-tray 1 1.0
	rec lap-timer-1 lap-timer 1 1.0
	rec moss-quest-9 moss-quest 9 0.9.3
	rec spare-1 spare 1 1.0
	rec slow-app-1 slow-app 1 1.0
	rec bad-byte-1 bad-byte 1 1.0
	rec bad-more-1 bad-more 1 1.0 "" $(($(size "$WWW/packs/bad-more-1.zyper") + 1))
	rec bad-less-1 bad-less 1 1.0 "" $(($(size "$WWW/packs/bad-less-1.zyper") - 1))
	rec wrong-id-1 wrong-id 1 1.0
	rec wrong-build-8 wrong-build 8 1.0
	rec wrong-asks-1 wrong-asks 1 1.0
	rec no-manifest-1 no-manifest 1 1.0
	printf 'stop moss-quest 9 %s\n' "$WHY"
}

# --- refresh -------------------------------------------------------------------
echo "refresh"
list10 > "$T/records10"
# The list's hash is of the pack as it was; then one byte of what the server
# sends is changed
flip "$WWW/packs/bad-byte-1.zyper" 150000
publish 10 < "$T/records10"
KEYS=$T/nokeys
run refresh
expect "an image with no key of the store's: no store" "$rc:$(state)" "4:nostore"
have "$ST/status" "message this system has no store" && ok "  ...in those words" || bad "  ...not said: $(field message)"
expect "  ...and nothing asked of the catalog, nothing kept" "$(asked apps-$client_api.txt):$([ -e "$ST/apps-$client_api.txt" ] && echo kept)" "0:"
run install block-drop --allow "rumble lights"
expect "  ...and nothing installs" "$rc:$(state)" "4:nostore"
KEYS=$T/keys
run refresh
expect "a good list is taken" "$rc:$(state):$(field cmd):$(field seq):$(field apps)" "0:done:refresh:10:14"
cmp -s "$ST/apps-$client_api.txt" "$T/list-10.txt" && ok "  ...and kept, byte for byte" || bad "  ...the kept list is not the catalog's"
[ -s "$ST/$refresh_stamp" ] && ok "  ...with the time of the look" || bad "  ...no stamp"
run refresh
expect "the same list again: nothing to do" "$rc:$(state):$(field seq)" "1:nothing:10"
kept() { cmp -s "$ST/apps-$client_api.txt" "$T/list-10.txt" && echo kept || echo changed; }
sign 11 "$T/other.pem" "$T/keys2" "$WWW/apps-$client_api.txt" < "$T/records10"
run refresh
expect "a newer list signed by a key no image has: refused, the old one kept" "$rc:$(state):$(kept)" "2:refused:kept"
sign 11 "$T/key.pem" "$T/keys" "$T/list-11.txt" < "$T/records10"
cp "$T/list-11.txt" "$WWW/apps-$client_api.txt"
flip "$WWW/apps-$client_api.txt" 60
run refresh
expect "a newer list with one byte changed: refused, the old one kept" "$rc:$(state):$(kept)" "2:refused:kept"
sign 9 "$T/key.pem" "$T/keys" "$WWW/apps-$client_api.txt" < "$T/records10"
run refresh
expect "a list with a lower seq, signed in its day: refused, the old one kept" "$rc:$(state):$(kept)" "2:refused:kept"
have "$ST/status" "lower than the kept list's" && ok "  ...and the status says why" || bad "  ...why not said: $(field message)"
sign 12 "$T/key.pem" "$T/keys" "$WWW/apps-$client_api.txt" "$((client_api+1))" < /dev/null
run refresh
expect "a list of a later API level: it needs a newer ZyperOS" "$rc:$(state):$(kept)" "2:needs-system:kept"
hostile() { # hostile WHAT RECORD-EDIT: list 12 with one record changed by sed
	sed "$2" "$T/records10" | sign 12 "$T/key.pem" "$T/keys" "$WWW/apps-$client_api.txt"
	run refresh
	expect "a signed list with $1: refused whole, the old one kept" "$rc:$(state):$(kept)" "2:refused:kept"
}
before=$(ls -A "$T" "$CARD" "$CARD/Apps" | tr '\n' ' ')
hostile "an id that is a path (../evil)" 's|^app dice-tray 1 |app ../evil 1 |'
hostile "an id with a slash (a/b)" 's|^app dice-tray 1 |app a/b 1 |'
hostile "a dot id (.store)" 's|^app dice-tray 1 |app .store 1 |'
hostile "a card folder that leaves the card (../Up)" 's|^folder Books$|folder ../Up|'
hostile "a card folder that is the card's own (Roms)" 's|^folder Books$|folder Roms|'
hostile "a card folder that is a path (Books/Mine)" 's|^folder Books$|folder Books/Mine|'
hostile "a pack's address that is not https" 's|^url https://apps.example.org/packs/dice-tray-1|url http://apps.example.org/packs/dice-tray-1|'
for id in ../evil ../../etc/passwd .store .. Block-Drop a/b "block drop" ""; do
	for c in gate install update remove art; do
		run $c "$id" --allow "rumble lights internet folder"
		[ $rc = 64 ] || bad "zystore $c \"$id\": status $rc, wanted 64"
	done
done
ok "eight ids that are paths or no ids, to gate, install, update, remove and art: status 64 each"
expect "  ...and nothing was made or removed anywhere by any of them" "$(ls -A "$T" "$CARD" "$CARD/Apps" | tr '\n' ' ')" "$before"
SRC=$NOWHERE
run refresh
expect "no network: the last good list stays, and the status says so" "$rc:$(state):$(field seq):$(kept)" "8:offline:10:kept"
SRC=${HERE}nowhere/
run refresh
expect "a catalog that answers with no list there (404): none yet, which is no network's fault, the old one kept" "$rc:$(state):$(kept)" "2:none-yet:kept"
# The daily look's stamp says "the catalog was asked and answered": written
# for a list, for no list there and for a list that is none; never where the
# catalog did not answer, so that the next look asks again and a stop is not
# a day late. A server's own failure is no answer. And a certificate that is
# not the catalog's is no catalog at all: a network with a sign-in page of
# its own answers so, and that is no network.
cp "$ST/$refresh_stamp" "$T/stamp.keep"
stamped() { [ -e "$ST/$refresh_stamp" ] && echo stamped; }
rm -f "$ST/$refresh_stamp"
SRC=${HERE}broken/
run refresh
expect "a server that cannot give the list (500): failed, the old one kept, and no stamp: the next look asks again" \
	"$rc:$(state):$(kept):$(stamped)" "2:failed:kept:"
SRC=${HERE}nowhere/
run refresh
expect "no list there (404) is the catalog's answer: stamped" "$rc:$(state):$(stamped)" "2:none-yet:stamped"
rm -f "$ST/$refresh_stamp"
if openssl req -x509 -newkey rsa:2048 -nodes -keyout "$T/tls.key" -out "$T/tls.crt" -days 2 -subj "/CN=127.0.0.1" \
	-addext "subjectAltName=IP:127.0.0.1" > "$T/tls.log" 2>&1; then
	cat > "$T/serve-tls.py" <<'PY'
import http.server, os, ssl, sys
cert, key, portfile = sys.argv[1:4]
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self): self.send_error(404)
    def log_message(self, *a): pass
s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(cert, key)
s.socket = ctx.wrap_socket(s.socket, server_side=True)
open(portfile + '.tmp', 'w').write(str(s.server_address[1]))
os.rename(portfile + '.tmp', portfile)
s.serve_forever()
PY
	python3 "$T/serve-tls.py" "$T/tls.crt" "$T/tls.key" "$T/tls.port" &
	tls=$!
	i=0
	while [ ! -s "$T/tls.port" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
	if [ -s "$T/tls.port" ]; then
		# The address as it is, with nothing in its host's place, and the
		# certificates a handheld trusts where the card has them: so the
		# answer is the one a certificate nobody signed gets
		SRC="https://127.0.0.1:$(cat "$T/tls.port")/"
		MIRROR=
		cp res/ssl/cacert.pem "$CARD/ZyperOS/cacert.pem"
		run refresh
		MIRROR=$HERE
		rm -f "$CARD/ZyperOS/cacert.pem"
		expect "a certificate that is not the catalog's (a network's own sign-in page): no network, the list kept, no stamp" \
			"$rc:$(state):$(kept):$(stamped)" "8:offline:kept:"
	else
		bad "the check's server with a certificate of its own did not start"
	fi
	kill $tls 2> /dev/null
else
	bad "no certificate could be made for the wrong-certificate row: $(tail -n 1 "$T/tls.log")"
fi
cp "$T/stamp.keep" "$ST/$refresh_stamp"
SRC=$HERE
cp "$T/list-10.txt" "$WWW/apps-$client_api.txt"

# --- install -------------------------------------------------------------------
echo "install"
run state
expect "state with no app on the card: an empty state.txt" "$rc:$(state):$(lines)" "0:done:"
run install block-drop --allow "rumble"
expect "what it asks for and the words do not cover: asked for" "$rc:$(state):$(field more)" "6:asks:lights"
none_of block-drop && expect "  ...with nothing on the card, and the pack never asked for" "$(asked packs/block-drop-32.zyper)" "0" ||
	bad "  ...something of it is on the card"
run install block-drop --allow "rumble lights" --build 31
expect "a yes that was for another build of it: asked again, with everything this build asks for" \
	"$rc:$(state):$(field more)" "6:asks:rumble lights"
none_of block-drop && expect "  ...with nothing on the card, and the pack never asked for" "$(asked packs/block-drop-32.zyper)" "0" ||
	bad "  ...something of it is on the card"
for b in 0 1x -3 99999999999; do
	run install block-drop --allow "rumble lights" --build "$b"
	[ $rc = 64 ] || bad "zystore install --build \"$b\": status $rc, wanted 64"
done
run refresh --build 32
[ $rc = 64 ] || bad "zystore refresh --build 32: status $rc, wanted 64"
run install block-drop --allow "rumble lights" --folder ../Roms
[ $rc = 64 ] || bad "zystore install --folder ../Roms: status $rc, wanted 64"
none_of block-drop && ok "a build that is no build, a folder that is no card folder, and either with another command: status 64, nothing made" ||
	bad "  ...something of block-drop is on the card after a refused command line"
run install block-drop --allow "lights rumble" --build 32
expect "a good pack installs, its yes for the build the list has" "$rc:$(state):$(field cmd):$(field id):$(field build):$(field version)" "0:done:install:block-drop:32:3.2.0"
A=$CARD/Apps/block-drop
cmp -s "$A/app.zyper" "$WWW/packs/block-drop-32.zyper" && ok "  ...the pack, as the catalog has it" || bad "  ...app.zyper is not the pack"
cmp -s "$A/zyper.manifest" "$T/src/block-drop-32/zyper.manifest" && cmp -s "$A/icon.png" "$T/src/block-drop-32/icon.png" &&
	cmp -s "$A/about.txt" "$T/src/block-drop-32/about.txt" && ok "  ...its manifest, icon and text beside it" ||
	bad "  ...the manifest, the icon or the text is not beside the pack"
expect "  ...allowed, from the player's words, in zyapp's order" "$(tr '\n' ';' < "$A/allowed")" "rumble;lights;"
[ -d "$A/data" ] && ok "  ...its own folder made" || bad "  ...no data folder"
expect "  ...nothing left among the downloads" "$(ls -A "$CARD/Apps/.partial" | tr '\n' ' ')" ""
expect "  ...and state.txt has nothing to say of it" "$(lines)" ""
run install block-drop --allow "rumble lights"
expect "installing it again: nothing to do" "$rc:$(state)" "1:nothing"
run install page-turner --allow "internet folder" --build 1 --folder Shelf
expect "a yes that was for a card folder of another name: asked again" "$rc:$(state):$(field more)" "6:asks:internet folder"
none_of page-turner && [ ! -e "$CARD/Shelf" ] && [ ! -e "$CARD/Books" ] && ok "  ...nothing of it on the card, and no folder made at its top" ||
	bad "  ...something of it, or a card folder, is on the card"
run install page-turner --allow "internet folder rumble" --build 1 --folder Books
expect "an app with a card folder installs, its yes for that build and that folder" "$rc:$(state)" "0:done"
[ -d "$CARD/Books" ] && ok "  ...its card folder made at the card's top" || bad "  ...no Books folder"
expect "  ...and allowed holds what it asks for of the words, no more" "$(tr '\n' ';' < "$CARD/Apps/page-turner/allowed")" "internet;folder;"
echo "a book" > "$CARD/Books/my-book.txt"
run install dice-tray
expect "an app that asks for nothing installs with no words" "$rc:$(state):$(size "$CARD/Apps/dice-tray/allowed")" "0:done:0"

: > "$T/cut"
run install lap-timer --allow ""
part=$CARD/Apps/.partial/lap-timer-1.zyper
got=$([ -f "$part" ] && size "$part" || echo 0)
full=$(size "$WWW/packs/lap-timer-1.zyper")
expect "a download cut in the middle: it waits, with the network to blame" "$rc:$(state)" "8:offline"
[ "$got" -gt 0 ] && [ "$got" -lt "$full" ] && [ ! -e "$CARD/Apps/lap-timer" ] &&
	ok "  ...keeping what came ($got of $full bytes) among the downloads, nothing in Apps" ||
	bad "  ...kept $got of $full bytes, or something is in Apps"
expect "  ...and the status says how far" "$(field done):$(field total)" "$got:$full"
rm -f "$T/cut"
run install lap-timer --allow ""
expect "the next try goes on and finishes" "$rc:$(state)" "0:done"
have "$REQ" "GET /packs/lap-timer-1.zyper $got-" && ok "  ...asking only for the rest (bytes $got on)" ||
	bad "  ...it did not ask from byte $got: $(grep lap-timer "$REQ" | tr '\n' ';')"
cmp -s "$CARD/Apps/lap-timer/app.zyper" "$WWW/packs/lap-timer-1.zyper" && ok "  ...and the pack is whole" || bad "  ...the pack differs"

# A pack that comes half and then nothing: the program is told to stop
: > "$T/cut.stall"
part=$CARD/Apps/.partial/slow-app-1.zyper
start install slow-app --allow ""
coming "$part" 1 && [ "$(state)" = downloading ] && expect "a download under way: the status names the program and the app" \
	"$(field pid):$(field id):$(field total)" "$bg:slow-app:$(size "$WWW/packs/slow-app-1.zyper")" || bad "the download did not start: $(state)"
kill -TERM $bg
wait $bg
rc=$?
first=$(size "$part" 2> /dev/null || echo 0)
expect "told to stop (TERM): paused, with what came kept" "$rc:$(state):$([ "$first" -gt 0 ] && echo kept)" "8:paused:kept"
start install slow-app --allow ""
coming "$part" $((first + 1)) || bad "the second try did not go on from $first bytes"
kill -USR1 $bg
wait $bg
expect "Cancel (USR1): cancelled, and the download gone" "$?:$(state):$([ -e "$part" ] && echo kept)" "2:cancelled:"
none_of slow-app && ok "  ...nothing of it on the card" || bad "  ...something of it stays"
rm -f "$T/cut.stall"

refused() { # refused ID WHAT [WORD]: an install the engine must refuse, nothing of it kept
	run install "$1" --allow ""
	expect "$2: refused" "$rc:$(state)" "2:refused"
	none_of "$1" && ok "  ...and nothing of it stays on the card" || bad "  ...something of $1 stays: $(ls -A "$CARD/Apps" "$CARD/Apps/.partial" | tr '\n' ' ')"
	[ -z "${3:-}" ] || { have "$ST/status" "$3" && ok "  ...the status says why ($3)" || bad "  ...why not said: $(field message)"; }
}
refused bad-byte "a pack with one changed byte" "SHA-256"
refused bad-more "a pack smaller than the list says" "the list says"
refused bad-less "a pack bigger than the list says" "bigger than the list says"
refused wrong-id "a pack whose manifest has another id than the record" "id is not the list's"
refused wrong-build "a pack whose manifest has another build" "build is not the list's"
refused wrong-asks "a pack whose manifest asks for more than the record said" "asks is not the list's"
refused no-manifest "a pack with no manifest"
FREE=1000000
run install spare --allow ""
want=$(($(size "$WWW/packs/spare-1.zyper") + 4096 + 200000000))
expect "no room: refused, with the room it needs, the floor in" "$rc:$(state):$(field need)" "7:space:$want"
none_of spare && expect "  ...nothing on the card, nothing asked of the catalog" "$(asked packs/spare-1.zyper)" "0" || bad "  ...something of it stays"
FREE=$((want - 1))
run install spare --allow ""
expect "one byte short of that: still no room" "$rc:$(state)" "7:space"
FREE=
run install moss-quest --allow ""
expect "a build the list stops: not installed, with the catalog's reason" "$rc:$(state):$(field message)" "5:stopped:$WHY"
none_of moss-quest && ok "  ...and nothing of it on the card" || bad "  ...something of it stays"
run install no-such-app --allow ""
expect "an app the list does not have" "$rc:$(state)" "2:unknown"
mkdir -p "$CARD/Apps/.partial"
head -c "$(size "$WWW/packs/spare-1.zyper")" /dev/urandom > "$CARD/Apps/.partial/spare-1.zyper"
echo old > "$CARD/Apps/.partial/spare-0.zyper"
run install spare --allow ""
expect "a download on the card that is not the pack: refused once" "$rc:$(state)" "2:refused"
none_of spare && ok "  ...and gone, an older build's download with it" || bad "  ...a download stays: $(ls -A "$CARD/Apps/.partial" | tr '\n' ' ')"
run install spare --allow ""
expect "  ...so the next try is a whole one" "$rc:$(state)" "0:done"

# --- update --------------------------------------------------------------------
echo "update"
pack block-drop-33 block-drop 33 3.3.0 "$ASKS2"
pack page-turner-2 page-turner 2 1.1 "$BOOKS
asks rumble When a page turns"
pack spare-2 spare 2 2.0
pack dice-tray-2 dice-tray 2 2.0
pack my-tool-5 my-tool 5 5.0
list20() {
	rec block-drop-33 block-drop 33 3.3.0 "$ASKS2
$BDART"
	rec page-turner-2 page-turner 2 1.1 "$BOOKS
asks rumble When a page turns"
	rec dice-tray-2 dice-tray 2 2.0
	rec lap-timer-1 lap-timer 1 1.0
	rec spare-2 spare 2 2.0
	rec my-tool-5 my-tool 5 5.0
	rec wrong-id-1 wrong-id 1 1.0
	rec moss-quest-9 moss-quest 9 0.9.3
	printf 'stop moss-quest 9 %s\n' "$WHY"
}
list20 > "$T/records20"
flip "$WWW/packs/spare-2.zyper" 150000
# An app pushed over the cable: the developer's own, at a build under the store's
mkdir -p "$CARD/Apps/my-tool"
pack my-tool-1 my-tool 1 0.1
cp "$WWW/packs/my-tool-1.zyper" "$CARD/Apps/my-tool/app.zyper"
: > "$CARD/Apps/my-tool/from-card"
publish 20 < "$T/records20"
run refresh
expect "a newer list is taken" "$rc:$(state):$(field seq)" "0:done:20"
expect "state.txt names each update, and none for the app from the card" "$(lines)" \
	"block-drop update 3.3.0;dice-tray update 2.0;page-turner update 1.1;spare update 2.0;"
echo "forty lines" > "$A/data/save.dat"
run update block-drop --allow "" --build 32
expect "an update whose yes was for another build: asked again, though this one adds nothing" "$rc:$(state):$(field more)" "6:asks:"
cmp -s "$A/app.zyper" "$WWW/packs/block-drop-32.zyper" && expect "  ...the older build stays, and the new pack was not asked for" \
	"$(asked packs/block-drop-33.zyper)" "0" || bad "  ...the older build's pack changed"
run update block-drop --allow "" --build 33
expect "an update that asks for nothing new installs" "$rc:$(state):$(field cmd):$(field build)" "0:done:update:33"
cmp -s "$A/app.zyper" "$WWW/packs/block-drop-33.zyper" && ok "  ...the new pack in the old one's place" || bad "  ...the pack is not build 33"
grep -q '^build 33$' "$A/zyper.manifest" && ok "  ...its manifest beside it" || bad "  ...the manifest beside it is not build 33's"
expect "  ...its data kept" "$(cat "$A/data/save.dat" 2> /dev/null)" "forty lines"
expect "  ...its allowed words kept" "$(tr '\n' ';' < "$A/allowed")" "rumble;lights;"
expect "  ...and state.txt no longer names it" "$(lines)" "dice-tray update 2.0;page-turner update 1.1;spare update 2.0;"
run update block-drop --allow ""
expect "updating it again: nothing to do" "$rc:$(state)" "1:nothing"
P=$CARD/Apps/page-turner
run update page-turner --allow ""
expect "an update that asks for more: refused until allowed, with what is new" "$rc:$(state):$(field more)" "6:asks:rumble"
cmp -s "$P/app.zyper" "$WWW/packs/page-turner-1.zyper" && expect "  ...the older build stays, its words as they were" \
	"$(tr '\n' ';' < "$P/allowed")" "internet;folder;" || bad "  ...the older build's pack changed"
expect "  ...and the new pack was not asked for" "$(asked packs/page-turner-2.zyper)" "0"
run update page-turner --allow "rumble" --build 1 --folder Books
expect "the yes given for the build on the card, not the one that waits: asked again" "$rc:$(state):$(field more)" "6:asks:rumble"
run update page-turner --allow "rumble" --build 2 --folder Shelf
expect "the yes given for a card folder of another name: asked again" "$rc:$(state):$(field more)" "6:asks:rumble"
cmp -s "$P/app.zyper" "$WWW/packs/page-turner-1.zyper" && expect "  ...the older build stays both times, the new pack never asked for" \
	"$(asked packs/page-turner-2.zyper)" "0" || bad "  ...the older build's pack changed"
run update page-turner --allow "rumble" --build 2 --folder Books
expect "with the player's yes for that build and that folder it installs" "$rc:$(state)" "0:done"
expect "  ...allowed holds the old words and the new one" "$(tr '\n' ';' < "$P/allowed")" "rumble;internet;folder;"
expect "  ...and the card folder's file is the player's still" "$(cat "$CARD/Books/my-book.txt")" "a book"
S1=$CARD/Apps/spare
cp "$S1/zyper.manifest" "$T/spare-manifest"
run update spare --allow ""
expect "an update whose pack has a changed byte: refused" "$rc:$(state)" "2:refused"
cmp -s "$S1/app.zyper" "$WWW/packs/spare-1.zyper" && cmp -s "$S1/zyper.manifest" "$T/spare-manifest" &&
	[ -z "$(ls -A "$CARD/Apps/.partial")" ] && ok "  ...the older build as it was, and nothing among the downloads" ||
	bad "  ...the older build changed, or a download stays"
run gate spare
expect "  ...and it still starts" "$rc" "0"
run update lap-timer --allow ""
expect "an app with nothing newer in the list: nothing to do" "$rc:$(state)" "1:nothing"
run update wrong-id --allow ""
expect "an app that is not on the card: nothing to update" "$rc:$(state)" "1:nothing"
run update my-tool --allow ""
expect "an app from the card: the store leaves it as it is" "$rc:$(state)" "1:nothing"
cmp -s "$CARD/Apps/my-tool/app.zyper" "$WWW/packs/my-tool-1.zyper" && ok "  ...the developer's pack untouched" || bad "  ...the developer's pack changed"
echo dice-tray > "$RUNNING"
run update dice-tray --allow ""
expect "an app that is running: its update waits" "$rc:$(state)" "2:running"
cmp -s "$CARD/Apps/dice-tray/app.zyper" "$WWW/packs/dice-tray-1.zyper" && ok "  ...its pack untouched" || bad "  ...a running app's pack changed"
rm -f "$RUNNING"

# --- the first packs alone (launch.sh's ZYPEROS_APPS_FIRST) ---------------------

L1=$CARD/Apps/lap-timer
mv "$L1/zyper.manifest" "$T/lap-manifest"
opened() { : > "$T/zyapp-calls"; run state; grep -c "extract .*/lap-timer/app.zyper" "$T/zyapp-calls"; }
ZYPEROS_APPS_FIRST="files=$(sha "$S1/app.zyper") books=" && export ZYPEROS_APPS_FIRST
expect "where the first packs alone may start, another pack with no manifest beside it is never opened" "$(opened)" "0"
ZYPEROS_APPS_FIRST="files=$(sha "$S1/app.zyper") books=$(sha "$L1/app.zyper")"
expect "  ...a known sum under another app ID is still refused" "$(opened)" "0"
ZYPEROS_APPS_FIRST=""
expect "  ...a present but empty list opens nothing" "$(opened)" "0"
ZYPEROS_APPS_FIRST="lap-timer=$(sha "$L1/app.zyper")"
expect "  ...the exact ID and sum allow the manifest to be read" "$(opened)" "1"
unset ZYPEROS_APPS_FIRST
expect "  ...as is any with nothing said of first packs" "$(opened)" "1"
mv "$T/lap-manifest" "$L1/zyper.manifest"
run state

# Exercise the normal store entry points, not a separate implementation
# of the matcher. Reuse the signed fixture lists and the local server.
# Each card is new so an incorrect install cannot affect another case.
first_card=$CARD
first_st=$ST
first_v1=$(sha "$WWW/packs/dice-tray-1.zyper")
first_v2=$(sha "$WWW/packs/dice-tray-2.zyper")
first_level=$(sed -n '3s/^api //p' "$T/list-10.txt")
first_seq=0
first_scratch() {
	first_seq=$((first_seq + 1))
	CARD=$T/first-$first_seq
	ST=$CARD/Apps/.store
	mkdir -p "$ST" "$CARD/ZyperOS"
	cp "$T/list-10.txt" "$ST/apps-$first_level.txt"
	date +%s > "$ST/$refresh_stamp"
	: > "$T/zyapp-calls"
}
first_unchanged() {
	for first_file in app.zyper zyper.manifest allowed icon.png about.txt data/progress; do
		cmp -s "$first_saved/$first_file" "$first_app/$first_file" ||
			bad "$1 changed $first_file on the card"
	done
}
first_waits() {
	first_asset=${3:-dice-tray-2.zyper}
	run state
	expect "$1, no impossible update on the shelf" "$rc:$(lines)" "0:"
	first_gets=$(asked "packs/$first_asset")
	# Keep the negative cases independent even if the first case fails.
	first_update_card=$CARD
	first_update_st=$ST
	first_auto=$CARD-auto-$2
	cp -R "$CARD" "$first_auto" || bad "could not copy the update fixture"
	first_manual=$CARD-manual-$2
	cp -R "$CARD" "$first_manual" || bad "could not copy the manual fixture"
	CARD=$first_manual
	ST=$CARD/Apps/.store
	first_app=$CARD/Apps/dice-tray
	: > "$T/zyapp-calls"
	run update dice-tray --allow "" --build 2
	expect "$1, a manual update needs another system" "$rc:$(state)" "2:needs-system"
	first_unchanged "$1 manual"
	[ ! -e "$CARD/Apps/.partial/dice-tray-2.zyper" ] || bad "$1 kept a manual partial"
	CARD=$first_auto
	ST=$CARD/Apps/.store
	first_app=$CARD/Apps/dice-tray
	run auto
	expect "$1, automatic update skips the ineligible pack" "$rc:$(state):$(field updated)" "1:nothing:0"
	first_unchanged "$1 automatic"
	run gate dice-tray
	expect "$1, the installed pack still passes the stop check" "$rc" "0"
	expect "$1, neither path fetched the pack" "$(asked "packs/$first_asset")" "$first_gets"
	have "$T/zyapp-calls" 'dice-tray-2.zyper' && bad "$1 extracted an ineligible download"
	[ ! -e "$CARD/Apps/.partial/dice-tray-2.zyper" ] || bad "$1 kept a new partial"
	CARD=$first_update_card
	ST=$first_update_st
	first_app=$CARD/Apps/dice-tray
}
for first_rule in "" "books=$first_v1" "dice-tray=$first_v2" "my-dice-tray=$first_v1" \
                  "dice-tray=${first_v1}a" "dice-tray=$first_v2 books=$first_v1"; do
	first_scratch
	export ZYPEROS_APPS_FIRST="$first_rule"
	first_gets=$(asked packs/dice-tray-1.zyper)
	run install dice-tray --allow "" --build 1
	expect "first packs, refused install $first_seq" "$rc:$(state)" "2:needs-system"
	expect "  ...no download, even with a valid signed list" "$(asked packs/dice-tray-1.zyper)" "$first_gets"
	none_of dice-tray && [ ! -s "$T/zyapp-calls" ] || bad "  ...a refused install opened or created a pack"
done

for first_order in old-first new-first; do
	first_scratch
	if [ "$first_order" = old-first ]; then
		first_both="dice-tray=$first_v1 dice-tray=$first_v2"
	else
		first_both="dice-tray=$first_v2 dice-tray=$first_v1"
	fi
	export ZYPEROS_APPS_FIRST="$first_both"
	run install dice-tray --allow "" --build 1
	expect "first packs, build 1 installs with $first_order" "$rc:$(state)" "0:done"
	first_app=$CARD/Apps/dice-tray
	cmp -s "$first_app/app.zyper" "$WWW/packs/dice-tray-1.zyper" || bad "wrong first build"
	first_saved=$T/saved-$first_order
	printf 'one level\n' > "$first_app/data/progress"
	cp -R "$first_app" "$first_saved"
	cp "$T/list-20.txt" "$ST/apps-$first_level.txt"
	ZYPEROS_APPS_FIRST="dice-tray=$first_v1"
	first_waits "only the current build" current
	ZYPEROS_APPS_FIRST="dice-tray=$first_v1 other=$first_v2"
	first_waits "the new sum belongs to another ID" wrong

	ZYPEROS_APPS_FIRST=$first_both
	run state
	expect "the eligible update appears" "$rc:$(lines)" "0:dice-tray update 2.0;"
	if [ "$first_order" = old-first ]; then run update dice-tray --allow "" --build 2
	else run auto
	fi
	expect "first packs, build 2 installs with $first_order" "$rc:$(state)" "0:done"
	cmp -s "$first_app/app.zyper" "$WWW/packs/dice-tray-2.zyper" || bad "wrong updated pack"
	cmp -s "$first_app/data/progress" "$first_saved/data/progress" || bad "the allowed update changed app data"
done

# A record may be eligible while the actual bytes fail verification.
first_scratch
first_sum=$(awk '$1 == "app" { keep = ($2 == "bad-byte") } keep && $1 == "sha256" { print $2; exit }' "$T/records10")
export ZYPEROS_APPS_FIRST="bad-byte=$first_sum"
run install bad-byte --allow "" --build 1
expect "an eligible signed record with changed bytes is refused" "$rc:$(state)" "2:refused"
none_of bad-byte && [ ! -s "$T/zyapp-calls" ] || bad "changed bytes reached extraction or installation"
unset ZYPEROS_APPS_FIRST
run install dice-tray --allow "" --build 1
expect "an unrestricted system still accepts a normal install" "$rc:$(state)" "0:done"
CARD=$first_card
ST=$first_st

# Use an actual second pack whose requirements match the signed record.
first_scratch
pack dice-stick dice-tray 2 2.0 'needs stick'
rec dice-stick dice-tray 2 2.0 'needs stick' |
    sign 22 "$T/key.pem" "$T/keys" "$T/list-stick.txt" "$first_level"
export ZYPEROS_STORE_HAS=
run install dice-tray --allow "" --build 1
expect "no stick needed by build 1" "$rc:$(state)" "0:done"
first_app=$CARD/Apps/dice-tray
first_saved=$T/saved-stick
printf 'one level\n' > "$first_app/data/progress"
cp -R "$first_app" "$first_saved"
cp "$T/list-stick.txt" "$ST/apps-$first_level.txt"
first_stick_gets=$(asked packs/dice-stick.zyper)
first_waits "the new build needs a stick" stick dice-stick.zyper
expect "no transfer of a stick-only update" "$(asked packs/dice-stick.zyper)" "$first_stick_gets"
ZYPEROS_STORE_HAS="video sticks stic"
run state
expect "video, and a word that is nearly stick, are no stick" "$rc:$(lines)" "0:"
ZYPEROS_STORE_HAS="stick video"
run state
expect "a device with a stick and video sees the update" "$rc:$(lines)" "0:dice-tray update 2.0;"
ZYPEROS_STORE_HAS=stick
run state
expect "a device with a stick sees the update" "$rc:$(lines)" "0:dice-tray update 2.0;"
run update dice-tray --allow "" --build 2
expect "a device with a stick installs build 2" "$rc:$(state)" "0:done"
cmp -s "$first_app/data/progress" "$first_saved/data/progress" || bad "progress changed"
unset ZYPEROS_STORE_HAS
first_scratch
cp "$T/list-stick.txt" "$ST/apps-$first_level.txt"
first_stick_gets=$(asked packs/dice-stick.zyper)
run install dice-tray --allow "" --build 2
expect "a missing hardware declaration grants no stick" "$rc:$(state)" "2:needs-system"
export ZYPEROS_STORE_HAS=stick ZYPEROS_STORE_PIN="$first_v1"
run install dice-tray --allow "" --build 1
expect "a newer build still gets a new question before transfer" "$rc:$(state)" "6:asks"
run install dice-tray --allow "" --build 2
expect "a changed digest invalidates the saved choice" "$rc:$(state)" "2:refused"
expect "no stale or unsupported choice downloads the pack" "$(asked packs/dice-stick.zyper)" "$first_stick_gets"
none_of dice-tray || bad "an unsupported pack reached the card"
ZYPEROS_STORE_PIN=$(sha "$WWW/packs/dice-stick.zyper")
run install dice-tray --allow "" --build 2
expect "the exact choice on a capable device installs" "$rc:$(state)" "0:done"
unset ZYPEROS_STORE_PIN ZYPEROS_STORE_HAS
CARD=$first_card
ST=$first_st

# --- stop ----------------------------------------------------------------------
echo "a stop line"
list30() {
	rec block-drop-33 block-drop 33 3.3.0 "$ASKS2
$BDART"
	rec page-turner-2 page-turner 2 1.1 "$BOOKS
asks rumble When a page turns"
	rec dice-tray-2 dice-tray 2 2.0
	printf 'left lap-timer\nstop dice-tray 1 %s\n' "$WHY"
}
list30 > "$T/records30"
publish 30 < "$T/records30"
run refresh
expect "a list with a stop line is taken" "$rc:$(state):$(field seq)" "0:done:30"
expect "state.txt: stopped wins over the update, and what the list dropped has left" "$(lines)" \
	"dice-tray stopped $WHY;lap-timer left;spare left;"
run gate dice-tray
expect "gate refuses the stopped build, with the catalog's reason" "$rc:$(cat "$T/out")" "5:$WHY"
run gate block-drop
expect "gate lets another app start, and says nothing" "$rc:$(cat "$T/out")" "0:"
run gate lap-timer
expect "an app that left the store still starts" "$rc" "0"
run gate my-tool
expect "an app from the card starts" "$rc" "0"
run gate not-on-the-card
expect "an app that is not there is not gate's to refuse" "$rc" "0"
echo "dice-tray update 2.0" > "$ST/$state_name"
run gate dice-tray
expect "state.txt overwritten by hand: gate refuses all the same" "$rc:$(cat "$T/out")" "5:$WHY"
expect "  ...and state.txt says stopped again" "$(lines)" "dice-tray stopped $WHY;lap-timer left;spare left;"
: > "$ST/$state_name"
run state
expect "state.txt emptied by hand: state writes it whole again" "$rc:$(lines)" "0:dice-tray stopped $WHY;lap-timer left;spare left;"
# From here to its restore the manifest beside the pack claims build 99, which
# no stop covers: nothing below may believe it
D=$CARD/Apps/dice-tray
cp "$D/zyper.manifest" "$T/dice-manifest"
sed 's/^build 1$/build 99/' "$T/dice-manifest" > "$D/zyper.manifest"
: > "$ST/$state_name"
run gate dice-tray
expect "the manifest beside the pack changed to a later build: stopped by the pack's own build" "$rc:$(cat "$T/out")" "5:$WHY"
expect "  ...and state.txt goes by the pack's build too" "$(lines)" "dice-tray stopped $WHY;lap-timer left;spare left;"
: > "$ST/$state_name"
run state
expect "  ...as state does by itself" "$rc:$(lines)" "0:dice-tray stopped $WHY;lap-timer left;spare left;"
run update dice-tray --allow ""
cmp -s "$D/app.zyper" "$WWW/packs/dice-tray-2.zyper" && expect "  ...and the safe build is still offered over it" "$rc:$(state)" "0:done" ||
	bad "  ...the update went by the manifest beside the pack: $rc $(state)"
cp "$WWW/packs/dice-tray-1.zyper" "$D/app.zyper"
sed 's/^build 1$/build 99/' "$T/dice-manifest" > "$D/zyper.manifest"
ZYAPP=$T/zyapp-125
run gate dice-tray
expect "zyapp ending 125 for a file it left out, the manifest copied: the build is read all the same" "$rc:$(cat "$T/out")" "5:$WHY"
ZYAPP=$T/zyapp
UNREAD=$(sed -n 's/^#define STORE_UNREAD  *"\(.*\)"$/\1/p' store/store.h)
[ -n "$UNREAD" ] || bad "store/store.h has no STORE_UNREAD"
unread() { # unread WHAT: the stopped app's pack does not say its build
	: > "$ST/$state_name"
	run gate dice-tray
	expect "a stop line, and $1: stopped, and the reason says the build cannot be read" "$rc:$(cat "$T/out")" "5:$UNREAD"
	expect "  ...and state.txt says so" "$(lines)" "dice-tray stopped $UNREAD;lap-timer left;spare left;"
}
head -c 5000 /dev/urandom > "$D/app.zyper"
unread "a pack that is no pack"
tar -cf "$D/app.zyper" -C "$T/src/dice-tray-1" icon.png about.txt
unread "a pack with no manifest in it"
{ printf 'zyper-pack 1\nid dice-tray\nname ../../etc\n'; } > "$T/src/broken.manifest"
mkdir -p "$T/src/broken" && cp "$T/src/broken.manifest" "$T/src/broken/zyper.manifest"
tar -cf "$D/app.zyper" -C "$T/src/broken" zyper.manifest
unread "a pack whose manifest breaks a rule"
cp "$WWW/packs/block-drop-33.zyper" "$D/app.zyper"
unread "another app's pack in its folder"
cp "$WWW/packs/dice-tray-1.zyper" "$D/app.zyper"
ZYAPP=$T/no-such-zyapp
unread "no zyapp to read the pack with"
n=$(grep -c . "$T/zyapp-calls")
run gate block-drop
expect "an app the list has no stop line for, with no zyapp either: it starts" "$rc:$(cat "$T/out")" "0:"
ZYAPP=$T/zyapp
head -c 5000 /dev/urandom > "$T/block-drop-pack"
cp "$A/app.zyper" "$T/block-drop-kept"
cp "$T/block-drop-pack" "$A/app.zyper"
run gate block-drop
expect "  ...and its pack is not gate's to judge, nor even opened" "$rc:$(grep -c . "$T/zyapp-calls")" "0:$n"
cp "$T/block-drop-kept" "$A/app.zyper"
rm -f "$D/app.zyper"
run gate dice-tray
expect "a stop line, and no pack in its folder at all: stopped" "$rc:$(cat "$T/out")" "5:$UNREAD"
expect "  ...and state.txt has no line for a folder that is no app" "$(lines)" "lap-timer left;spare left;"
cp "$WWW/packs/dice-tray-1.zyper" "$D/app.zyper"
run gate dice-tray
expect "the pack back: stopped for the catalog's reason, the manifest beside it still claiming build 99" "$rc:$(cat "$T/out")" "5:$WHY"
cp "$T/dice-manifest" "$D/zyper.manifest"
cp "$ST/apps-$client_api.txt" "$T/kept30"
flip "$ST/apps-$client_api.txt" 40
run gate dice-tray
expect "a kept list changed on the card is no list: the app starts, as on a handheld with none" "$rc" "0"
run state
expect "  ...and state.txt says nothing of any app" "$rc:$(lines)" "0:"
run install wrong-id --allow ""
expect "  ...and nothing installs from it" "$rc:$(state)" "2:nolist"
rm -f "$ST/apps-$client_api.txt"
run gate dice-tray
expect "no kept list at all: the app starts" "$rc" "0"
# A system's first start with its own API level, with no network: the card
# keeps no list of that level yet, and the image brought one
mkdir -p "$T/image" "$T/image-other"
cp "$T/list-30.txt" "$T/image/apps-$client_api.txt"
IMAGE=$T/image
run gate dice-tray
expect "no kept list, and one the image brought: its stop holds" "$rc:$(cat "$T/out")" "5:$WHY"
run state
expect "  ...and state.txt goes by it" "$rc:$(lines)" "0:dice-tray stopped $WHY;lap-timer left;spare left;"
SRC=$NOWHERE
run refresh
expect "  ...no network: it is the list, and the card still keeps none" "$rc:$(state):$(field seq):$([ -e "$ST/apps-$client_api.txt" ] && echo kept)" "8:offline:30:"
SRC=$HERE
cp "$T/kept30" "$ST/apps-$client_api.txt"
flip "$ST/apps-$client_api.txt" 40
run gate dice-tray
expect "a kept list changed on the card: the image's holds" "$rc:$(cat "$T/out")" "5:$WHY"
cp "$T/list-10.txt" "$ST/apps-$client_api.txt"
run gate dice-tray
expect "a kept list older than the image's: the image's holds" "$rc:$(cat "$T/out")" "5:$WHY"
rec dice-tray-2 dice-tray 2 2.0 | sign 31 "$T/key.pem" "$T/keys" "$T/list-31.txt"
cp "$T/list-31.txt" "$ST/apps-$client_api.txt"
run gate dice-tray
expect "a kept list newer than the image's, where the stop was taken back: the card's holds" "$rc" "0"
rm -f "$ST/apps-$client_api.txt"
cp "$WWW/apps-$client_api.txt" "$T/www-list"
cp "$T/list-10.txt" "$WWW/apps-$client_api.txt"
run refresh
expect "the catalog answers with a list older than the image's: not taken" "$rc:$(state):$(field seq):$([ -e "$ST/apps-$client_api.txt" ] && echo kept)" "2:refused:30:"
cp "$T/www-list" "$WWW/apps-$client_api.txt"
sign 30 "$T/other.pem" "$T/keys2" "$T/image-other/apps-$client_api.txt" < "$T/records30"
IMAGE=$T/image-other
run gate dice-tray
expect "a list in the image that no key of the image signed is none" "$rc" "0"
mkdir -p "$T/image-cut"
head -c "$(($(wc -c < "$T/list-30.txt") - 20))" "$T/list-30.txt" > "$T/image-cut/apps-$client_api.txt"
IMAGE=$T/image-cut
run gate dice-tray
expect "a list in the image that was cut off is none" "$rc" "0"
IMAGE=$T/no-image-list
cp "$T/kept30" "$ST/apps-$client_api.txt"
run gate dice-tray
expect "the list back: stopped again" "$rc" "5"
run update dice-tray --allow ""
expect "the safe build installs over the stopped one" "$rc:$(state)" "0:done"
run gate dice-tray
expect "  ...and it starts" "$rc" "0"
ZYAPP=$T/zyapp-125
run gate dice-tray
expect "  ...also when zyapp ends 125 with the manifest copied: a build above the stop" "$rc" "0"
ZYAPP=$T/zyapp
expect "  ...and state.txt no longer names it" "$(lines)" "lap-timer left;spare left;"

# --- remove --------------------------------------------------------------------
echo "remove"
echo "a save" > "$P/data/save.dat"
run remove page-turner
expect "remove takes the app" "$rc:$(state):$(field cmd)" "0:done:remove"
[ ! -e "$P" ] && ok "  ...its folder and its data gone" || bad "  ...Apps/page-turner is still there"
expect "  ...its card folder and the player's file stay" "$(cat "$CARD/Books/my-book.txt" 2> /dev/null)" "a book"
expect "  ...and nothing of it under the name it is emptied by (Apps/.gone-<id>)" "$(ls -A "$CARD/Apps" | grep -c '^\.gone-')" "0"
run remove page-turner
expect "removing it again: nothing to do" "$rc:$(state)" "1:nothing"
mkdir -p "$CARD/Apps/.gone-page-turner/data" "$CARD/Apps/.gone-page-turner.1"
echo "what a cut left" > "$CARD/Apps/.gone-page-turner/data/save.dat"
run remove page-turner
expect "what a cut removal left of an app that is no longer there: removing it finishes that, and says so" \
	"$rc:$(state):$(ls -A "$CARD/Apps" | grep -c 'page-turner')" "0:done:0"
run remove page-turner
expect "  ...and then there is nothing to do" "$rc:$(state)" "1:nothing"
# A removal the power cut short left the folder under that name, out of every
# list: the next removal of that app takes it too, and launch.sh finishes it
# by the same name when the next app is started (never at the handheld's own
# start, which pays nothing for apps)
grep -q '^#define STORE_GONE "\.gone-"$' store/main.c && grep -q '^#define APPS_GONE  *"\.gone-"$' src/appshelf.h &&
	grep -q 'for d in /mnt/SDCARD/Apps/\.gone-\*; do' sd/zyperos/launch.sh && [ "$(grep -c '^[[:space:]]*apps_gone$' sd/zyperos/launch.sh)" = 1 ] && ! grep -q '^apps_gone$' sd/zyperos/launch.sh &&
	ok "the store, the launcher and launch.sh have one name for a folder being removed, and an app's start finishes one, not the handheld's" ||
	bad "store/main.c, src/appshelf.h and sd/zyperos/launch.sh do not agree on the name of a folder being removed"
mkdir -p "$CARD/Apps/.gone-my-tool/data"
echo "what a cut left" > "$CARD/Apps/.gone-my-tool/data/save.dat"
run state
expect "what a cut removal left is no app: state does not name it" "$rc:$(grep -c gone "$ST/$state_name")" "0:0"
run remove my-tool
[ ! -e "$CARD/Apps/my-tool" ] && expect "an app from the card is removed the same way" "$rc:$(state)" "0:done" || bad "the app from the card is still there"
expect "  ...and what the cut left of an earlier removal of it went with it" "$(ls -A "$CARD/Apps" | grep -c 'my-tool')" "0"
# A card that takes no rename (read only, or full for the longer name): the
# app stays whole, and it says so. Root writes a folder whatever its bits,
# so this is asked as another user only.
if [ "$(id -u)" != 0 ]; then
	sum_before=$(cd "$CARD/Apps/lap-timer" && find . -type f | LC_ALL=C sort | xargs cat | shasum | cut -c1-16)
	chmod 555 "$CARD/Apps"
	run remove lap-timer
	chmod 755 "$CARD/Apps"
	expect "a card that does not take the move aside: not removed, and said" "$rc:$(state):$(field message | grep -c 'is as it was')" "2:failed:1"
	expect "  ...the app whole: every file as it was, nothing under the other name" \
		"$(cd "$CARD/Apps/lap-timer" && find . -type f | LC_ALL=C sort | xargs cat | shasum | cut -c1-16):$(ls -A "$CARD/Apps" | grep -c '^\.gone-')" "$sum_before:0"
else
	echo "  skipped: as root a read-only folder takes the move, so a card that refuses it is not played"
fi
ln -s "$T/outside" "$CARD/Apps/evil-link"
run remove evil-link
expect "a name in Apps that is a link to another place: nothing removed" "$rc:$(state):$(cat "$T/outside/keep.txt")" "2:refused:the player's own"
rm -f "$CARD/Apps/evil-link"
ln -s "$T/outside" "$S1/data/link"
ln -s "$T/outside/keep.txt" "$S1/data/file-link"
# And folders in folders, as deep as an app likes to make them: 1500 levels
# with a file in each, made a few levels at a time (no path is that long),
# removed with fewer files to open than it has levels
( cd "$S1/data" && i=0 && while [ $i -lt 300 ]; do
	mkdir -p d/d/d/d/d && echo deep > d/f && cd d/d/d/d/d || exit 1
	i=$((i + 1))
done ) || bad "the deep folder could not be made"
got=$(ulimit -n 128 && run remove spare && echo "$rc:$(state):$(cat "$T/outside/keep.txt")")
[ ! -e "$S1" ] && expect "a link inside an app's data goes as a link: what it points to stays" \
	"$got" "0:done:the player's own" || bad "Apps/spare is still there"
[ ! -e "$S1" ] && ok "  ...and its data 1500 folders deep went with it, with 128 files to open at the most" ||
	bad "  ...an app whose data is 1500 folders deep was not removed: $got"
echo block-drop > "$RUNNING"
run remove block-drop
[ -f "$A/app.zyper" ] && expect "a running app is not removed" "$rc:$(state)" "2:running" || bad "a running app's pack is gone"
rm -f "$RUNNING"
expect "state.txt after the removals" "$(lines)" "lap-timer left;"

# --- art -----------------------------------------------------------------------
echo "art"
R=$ST/art/block-drop
run art block-drop
expect "the icon and the pictures are fetched" "$rc:$(state):$(field files)" "0:done:3 3"
cmp -s "$R/icon.png" "$WWW/art/bd-icon.png" && cmp -s "$R/1.png" "$WWW/art/bd-1.png" && cmp -s "$R/2.png" "$WWW/art/bd-2.png" &&
	ok "  ...as icon.png, 1.png and 2.png, each the catalog's" || bad "  ...a picture differs or is missing: $(ls -A "$R" | tr '\n' ' ')"
n=$(grep -c . "$REQ")
run art block-drop
expect "a second time: everything is there, nothing is asked for" "$rc:$(state):$(grep -c . "$REQ")" "1:nothing:$n"
cp "$WWW/art/bd-2.png" "$T/bd-2.png"
flip "$WWW/art/bd-2.png" 100
flip "$R/1.png" 100
echo "an older version's picture" > "$R/3.png"
rm -f "$R/2.png"
run art block-drop
expect "a picture with a changed byte at the catalog: refused" "$rc:$(state)" "2:refused"
[ ! -e "$R/2.png" ] && [ ! -e "$R/2.png.part" ] && ok "  ...and not kept" || bad "  ...the wrong picture is on the card"
cmp -s "$R/1.png" "$WWW/art/bd-1.png" && ok "  ...a picture changed on the card was fetched again" || bad "  ...the changed picture stays"
[ ! -e "$R/3.png" ] && ok "  ...and a picture the record no longer has is gone" || bad "  ...an older version's picture stays"
cp "$T/bd-2.png" "$WWW/art/bd-2.png"
run art block-drop
expect "the right picture back at the catalog: fetched" "$rc:$(state)" "0:done"
run art lap-timer
expect "art of an app the list does not have" "$rc:$(state)" "2:unknown"

# Three apps in one run, on a list of their own; the card's and the
# catalog's are put back after
PICS=$ST/art
cp "$ST/apps-$client_api.txt" "$T/art-kept.txt"; cp "$ST/$refresh_stamp" "$T/art-stamp"; cp "$WWW/apps-$client_api.txt" "$T/art-www.txt"
cp "$ST/$state_name" "$T/art-state.txt"
seq=$(sed -n 's/^seq //p' "$ST/apps-$client_api.txt")
three() { # the list, each app with an icon and two pictures
	for a in aa bb cc; do
		rec spare-1 "app-$a" 1 1.0 "$(art icon "$a-icon")
$(art shot "$a-1")
$(art shot "$a-2")"
	done
}
for a in aa bb cc; do for p in icon 1 2; do head -c 20000 /dev/urandom > "$WWW/art/$a-$p.png"; done; done
three > "$T/records-three"
publish $((seq + 1)) < "$T/records-three"
run refresh
expect "a list of three apps with pictures" "$rc:$(state)" "0:done"
mkdir -p "$T/cut.hold"
for a in aa bb cc; do for p in 1 2; do : > "$T/cut.hold/$a-$p.png"; done; done
: > "$REQ"; : > "$T/cut.conns"
there() { i=0; while [ $i -lt 100 ]; do [ -e "$1" ] && return 0; sleep 0.1; i=$((i + 1)); done; return 1; }
asks() { i=0; while [ $i -lt 100 ]; do [ "$(grep -c . "$REQ")" -ge "$1" ] && return 0; sleep 0.1; i=$((i + 1)); done; return 1; }
start art app-aa app-bb app-cc
there "$PICS/app-aa/icon.png" && there "$PICS/app-bb/icon.png" && there "$PICS/app-cc/icon.png" &&
	ok "three apps in one run: every icon is in place while no picture has come" ||
	bad "three apps in one run: an icon waits for the pictures: $(cd "$PICS" && echo app-*/*)"
asks 7
# Four connections beside each other: which of them the catalog writes down
# first is chance, so what was asked is held without its order. That the icons
# go first is held above: four pictures that are held back would take every place
expect "  ...the first apps' pictures are asked for next, four files at once at the most" \
	"$(grep -c . "$REQ"):$(cut -d' ' -f2 "$REQ" | sort | tr '\n' ' ')" "7:/art/aa-1.png /art/aa-2.png /art/aa-icon.png /art/bb-1.png /art/bb-2.png /art/bb-icon.png /art/cc-icon.png "
expect "  ...and the status counts each as it comes" "$(state):$(field files):$(field id)" "fetching:3 9:app-aa"
rm "$T/cut.hold/aa-2.png"
there "$PICS/app-aa/2.png" && [ ! -e "$PICS/app-aa/1.png" ] && ok "a picture that came is in place, and one that is slow holds up no other" ||
	bad "a slow picture holds up the others: $(cd "$PICS" && echo app-aa/*)"
rm -r "$T/cut.hold"
wait $bg
expect "  ...and all nine are fetched" "$?:$(state):$(field files):$(grep -c . "$REQ")" "0:done:9 9:9"
same=0
for a in aa bb cc; do for p in icon 1 2; do cmp -s "$WWW/art/$a-$p.png" "$PICS/app-$a/$p.png" && same=$((same + 1)); done; done
expect "  ...each the catalog's, none half" "$same:$(find "$PICS" -name '*.part' | wc -l | tr -d ' ')" "9:0"
n=$(cut -d' ' -f1 "$T/cut.conns" | sort -u | grep -c .)
[ "$n" -le 4 ] && ok "  ...nine files on $n connections, kept from one file to the next" || bad "  ...nine files took $n connections"
rm -r "$PICS/app-aa" "$PICS/app-bb"
flip "$WWW/art/aa-1.png" 100
rm "$WWW/art/bb-icon.png"
: > "$REQ"
run art app-aa app-bb app-aa no-such-app
expect "one with a changed byte and one that is not there: refused, and the other four kept" \
	"$rc:$(state):$(field files):$(cd "$PICS" && find app-aa app-bb -type f | sort | tr '\n' ' ')" "2:refused:4 6:app-aa/2.png app-aa/icon.png app-bb/1.png app-bb/2.png "
expect "  ...an app named twice is fetched once" "$(asked art/aa-2.png)" "1"
rm -r "$PICS/app-cc"
mkdir -p "$T/cut.hold"; : > "$T/cut.hold/cc-1.png"
start art app-cc
there "$PICS/app-cc/2.png" && kill "$bg"
wait $bg
expect "told to stop in the middle: what came stays, nothing half" "$?:$(state):$(cd "$PICS" && find app-cc -type f | sort | tr '\n' ' ')" "8:paused:app-cc/2.png app-cc/icon.png "
rm -r "$T/cut.hold"
SAVED=$HERE; MIRROR=$NOWHERE
run art app-cc
expect "no network: offline, and what came stays" "$rc:$(state):$(cd "$PICS" && find app-cc -type f | sort | tr '\n' ' ')" "8:offline:app-cc/2.png app-cc/icon.png "
MIRROR=$SAVED
FREE=200010000
run art app-cc
expect "no room for a picture: said, and nothing asked for" "$rc:$(state):$(field need)" "7:space:200020000"
FREE=
run art app-cc ../x
expect "an id that is a path among good ones: no command" "$rc" "64"
rm -rf "$PICS/app-aa" "$PICS/app-bb" "$PICS/app-cc"
cp "$T/art-kept.txt" "$ST/apps-$client_api.txt"; cp "$T/art-stamp" "$ST/$refresh_stamp"; cp "$T/art-www.txt" "$WWW/apps-$client_api.txt"
cp "$T/art-state.txt" "$ST/$state_name"

# --- auto ----------------------------------------------------------------------
echo "auto"
pack block-drop-34 block-drop 34 3.4.0 "$ASKS2"
pack dice-tray-3 dice-tray 3 3.0
pack lap-timer-2 lap-timer 2 2.0 'asks internet For lap records'
list40() {
	rec block-drop-34 block-drop 34 3.4.0 "$ASKS2
$BDART"
	rec dice-tray-3 dice-tray 3 3.0
	rec lap-timer-2 lap-timer 2 2.0 'asks internet For lap records'
}
list40 > "$T/records40"
publish 40 < "$T/records40"
old() { echo $(($(date +%s) - 90000)) > "$ST/$refresh_stamp"; }
n=$(asked apps-$client_api.txt)
run auto
expect "a look less than a day ago: the list is not asked for again, and nothing is due" \
	"$rc:$(state):$(field cmd):$(asked apps-$client_api.txt):$(field updated):$(field waiting)" "1:nothing:auto:$n:0:0"
old
echo dice-tray > "$RUNNING"
run auto
expect "a day later: the new list, then the update that asks for nothing new" \
	"$rc:$(state):$(field seq):$(field updated):$(field waiting)" "0:done:40:1:1"
expect "  ...the list asked for once" "$(asked apps-$client_api.txt)" "$((n + 1))"
cmp -s "$A/app.zyper" "$WWW/packs/block-drop-34.zyper" && ok "  ...block-drop updated, its data kept ($(cat "$A/data/save.dat"))" || bad "  ...block-drop is not build 34"
cmp -s "$CARD/Apps/dice-tray/app.zyper" "$WWW/packs/dice-tray-2.zyper" && expect "  ...the running app passed by, its pack never asked for" \
	"$(asked packs/dice-tray-3.zyper)" "0" || bad "  ...the running app's pack changed"
cmp -s "$CARD/Apps/lap-timer/app.zyper" "$WWW/packs/lap-timer-1.zyper" && expect "  ...the update that asks for more waits, its pack never asked for" \
	"$(asked packs/lap-timer-2.zyper)" "0" || bad "  ...the update that asks for more was installed"
expect "  ...and state.txt names the two that wait" "$(lines)" "dice-tray update 3.0;lap-timer update 2.0;"
rm -f "$RUNNING"
run auto
expect "the app ended: its update installs at the next run" "$rc:$(state):$(field updated):$(field waiting)" "0:done:1:1"
cmp -s "$CARD/Apps/dice-tray/app.zyper" "$WWW/packs/dice-tray-3.zyper" && ok "  ...dice-tray is build 3" || bad "  ...dice-tray is not build 3"
run auto
expect "nothing left but the one that waits for a yes" "$rc:$(state):$(field updated):$(field waiting)" "1:nothing:0:1"
pack block-drop-35 block-drop 35 3.5.0 "$ASKS2"
{ rec block-drop-35 block-drop 35 3.5.0 "$ASKS2"; rec dice-tray-3 dice-tray 3 3.0; rec lap-timer-2 lap-timer 2 2.0 'asks internet For lap records'; } > "$T/records41"
publish 41 < "$T/records41"
old
FREE=199000000
run auto
expect "the card under its floor: the list is taken, the update is not" "$rc:$(state):$(field seq):$(asked packs/block-drop-35.zyper)" "7:space:41:0"
cmp -s "$A/app.zyper" "$WWW/packs/block-drop-34.zyper" && ok "  ...the build on the card stays" || bad "  ...the pack changed"
FREE=
old
SRC=$NOWHERE
run auto
expect "no network when the look is due: nothing is tried" "$rc:$(state):$(asked packs/block-drop-35.zyper)" "8:offline:0"
SRC=$HERE
: > "$T/cut"
run auto
expect "the network going in the middle of an update: it stops there" "$rc:$(state):$(field id)" "8:offline:block-drop"
rm -f "$T/cut"
run auto
cmp -s "$A/app.zyper" "$WWW/packs/block-drop-35.zyper" && expect "  ...and the next run goes on and installs it" "$rc:$(state):$(field updated)" "0:done:1" ||
	bad "  ...the next run did not install build 35"

# --- the whole card -----------------------------------------------------------
# The fifth word (docs/apps.md, "The whole card"), held as each of the others
# is: read from the list and kept, never granted without the player's yes
# for it, never covered by another word's yes, and an update that adds it
# waits
echo "the whole card"
CARDF='asks card To copy, move and rename your files
folder Inbox'
KEEPS='asks rumble When a copy is done'
pack file-desk-1 file-desk 1 1.0 "$CARDF"
pack save-keeper-1 save-keeper 1 1.0 "$KEEPS"
list50() {
	rec block-drop-35 block-drop 35 3.5.0 "$ASKS2"
	rec dice-tray-3 dice-tray 3 3.0
	rec lap-timer-2 lap-timer 2 2.0 'asks internet For lap records'
	rec file-desk-1 file-desk 1 1.0 "$CARDF"
}
{ list50; rec save-keeper-1 save-keeper 1 1.0 "$KEEPS"; } > "$T/records50"
publish 50 < "$T/records50"
run refresh
expect "a list whose record asks for the whole card is taken" "$rc:$(state):$(field seq)" "0:done:50"
have "$ST/apps-$client_api.txt" "asks card To copy, move and rename your files" && ok "  ...and kept, the word and its reason as they came" ||
	bad "  ...the kept list has no asks card line"
run install file-desk --allow "" --build 1 --folder Inbox
expect "an app that asks for the whole card, with no yes: asked, with both things it asks for" \
	"$rc:$(state):$(field more):$(asked packs/file-desk-1.zyper)" "6:asks:card folder:0"
run install file-desk --allow "rumble lights internet folder" --build 1 --folder Inbox
expect "every other word said yes to: the card is still asked" "$rc:$(state):$(field more)" "6:asks:card"
run install file-desk --allow "card" --build 1 --folder Inbox
expect "the card's yes alone does not stand for its folder's: each word is its own" "$rc:$(state):$(field more)" "6:asks:folder"
none_of file-desk && [ ! -e "$CARD/Inbox" ] && expect "  ...nothing of it on the card after the three, its pack never asked for" \
	"$(asked packs/file-desk-1.zyper)" "0" || bad "  ...something of file-desk, or its folder, is on the card"
run install file-desk --allow "folder card" --build 1 --folder Inbox
expect "with the yes for the card and its folder it installs" "$rc:$(state)" "0:done"
expect "  ...allowed holds both, in zyapp's order" "$(tr '\n' ';' < "$CARD/Apps/file-desk/allowed")" "card;folder;"
[ -d "$CARD/Inbox" ] && ok "  ...and its card folder is made" || bad "  ...no Inbox folder"
run install save-keeper --allow "rumble card" --build 1
expect "an app that does not ask for the card, told the card too: installed" "$rc:$(state)" "0:done"
K=$CARD/Apps/save-keeper
expect "  ...and allowed holds only what it asks for: no card" "$(tr '\n' ';' < "$K/allowed")" "rumble;"
pack save-keeper-2 save-keeper 2 2.0 "$KEEPS
asks card To copy your saves"
{ list50; rec save-keeper-2 save-keeper 2 2.0 "$KEEPS
asks card To copy your saves"; } > "$T/records51"
publish 51 < "$T/records51"
old
run auto
expect "by itself: an update that adds the whole card waits, with the one that waited" \
	"$(field seq):$(field updated):$(field waiting):$(asked packs/save-keeper-2.zyper)" "51:0:2:0"
cmp -s "$K/app.zyper" "$WWW/packs/save-keeper-1.zyper" && expect "  ...the build on the card stays, its words as they were" \
	"$(tr '\n' ';' < "$K/allowed")" "rumble;" || bad "  ...the update that adds the card was installed by itself"
run update save-keeper --allow "" --build 2
expect "asked for with no word: refused until allowed, with what is new" "$rc:$(state):$(field more)" "6:asks:card"
run update save-keeper --allow "rumble lights internet folder" --build 2
expect "  ...and with every word but the card's" "$rc:$(state):$(field more):$(asked packs/save-keeper-2.zyper)" "6:asks:card:0"
run update save-keeper --allow "card" --build 2
expect "with the player's yes for the card it installs" "$rc:$(state)" "0:done"
expect "  ...allowed holds the old word and the card" "$(tr '\n' ';' < "$K/allowed")" "rumble;card;"

# --- one copy at a time, and the build an image carries -----------------------
echo "one copy, and the image's build"
python3 -c 'import fcntl, sys, time
f = open(sys.argv[1], "a"); fcntl.flock(f, fcntl.LOCK_EX); open(sys.argv[2], "w").close(); time.sleep(30)' "$ST/lock" "$T/locked" &
holder=$!
i=0
while [ ! -e "$T/locked" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
cp "$ST/status" "$T/status-before"
run state
expect "while another copy holds the lock: status 3" "$rc" "3"
cmp -s "$ST/status" "$T/status-before" && ok "  ...and the status file is still the other copy's" || bad "  ...the status file changed"
run gate block-drop
expect "  ...gate answers all the same" "$rc" "0"
kill $holder 2> /dev/null
wait $holder 2> /dev/null

if [ -d /etc/zyperos/catalog-keys ]; then
	echo "  skipped: this computer has /etc/zyperos/catalog-keys, so the image's build would use them"
else
	n=$(grep -c . "$REQ")
	ZYSTORE_CHECK_KEYS=$T/keys ZYSTORE_CHECK_SOURCE=$HERE ZYSTORE_CHECK_MIRROR=$HERE ZYSTORE_CHECK_ZYAPP=$T/zyapp \
		"$SHIP" refresh --card "$CARD" > "$T/out" 2> "$T/err"
	expect "the build an image carries, given the check's keys and catalog in the environment: no store" \
		"$?:$(state):$(grep -c . "$REQ")" "4:nostore:$n"
	ZYSTORE_CHECK_KEYS=$T/keys "$SHIP" install wrong-id --allow "" --card "$CARD" > "$T/out" 2> "$T/err"
	expect "  ...and nothing installs" "$?:$(state)" "4:nostore"
	for o in --keys --source --zyapp; do
		"$SHIP" refresh $o "$T/keys" --card "$CARD" > "$T/out" 2> "$T/err"
		[ $? = 64 ] || bad "the image's build took the option $o"
	done
	ok "  ...it has no option for keys, a catalog or a zyapp either"
fi
if strings "$SHIP" | grep -q 'ZYSTORE_CHECK'; then
	bad "the build an image carries knows the check's variables: $(strings "$SHIP" | grep ZYSTORE_CHECK | tr '\n' ' ')"
else
	ok "the check's variables are not in it at all"
fi
strings "$SHIP" | grep -q '^/etc/zyperos/catalog-keys$' && strings "$SHIP" | grep -q '^https://github.com/tarikbc/ZyperOS-Apps/releases/latest/download/$' &&
	strings "$SHIP" | grep -q '^/usr/share/zyperos/catalog$' &&
	ok "its keys and its first list are the image's, and its catalog the store's own address" ||
	bad "the image's build does not name /etc/zyperos/catalog-keys, /usr/share/zyperos/catalog and the catalog's address"

echo "zystore: $fails failed"
[ $fails = 0 ]

#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-g2d-pan: where the A133's kernel turns fb0 onto its panel with
# the G2D (CONFIG_SUNXI_DISP2_FB_HW_ROTATION_SUPPORT, the Smart Pro's 1280x720
# framebuffer on its 720x1280 panel), each pan turns the page it goes to.
#
# The display scans a buffer of the driver's there, which
# fb_g2d_rot_apply() fills with a turned copy of fb0's page at each pan
# (sunxi_fb_pan_display()), and nothing else reaches the panel. It took the
# page from the framebuffer's var.yoffset, which the core's fb_pan_display()
# sets only after the driver's pan returns: every pan turned the page of the
# pan before, and the panel showed each frame one pan late. The PowerVR's
# display class pans fb0 at each present, so it held for everything drawn
# through EGL, and a program that draws only when something changes showed
# the screen before a press until the next one: PortMaster's menu on a Smart
# Pro, one press behind. The Smart Pro's kernel patch 0008 gives
# fb_g2d_rot_apply() the pan's own yoffset, as Allwinner's later disp2 does.
#
# Read from the patches as scripts/build-brick-kernel.sh applies them (the
# Brick's, then the board's own), with no kernel tree. Each hunk's new side
# is read as one line, its spaces made single, so a wrapped call is the
# same call:
# 1. a patch defines fb_g2d_rot_apply() with the page as an argument, and
#    struct fb_g2d_rot_t's apply pointer with it;
# 2. in fb_g2d_rot_apply() the G2D's source (src_image_h.laddr[0]) is that
#    page, in the hunk that takes out its read of fb->var.yoffset;
# 3. sunxi_fb_pan_display() passes its var->yoffset, and
#    display_fb_request() the y_offset it sets the layer up with;
# 4. each A133 board whose <board>_defconfig, as its patches leave it, turns
#    the framebuffer has those patches in its series and no later patch that
#    touches the three files; the Smart Pro is one of them, and its kernel
#    is the Brick's patches, then its own.
set -u
cd "$(dirname "$0")/.." || exit 1
R=$PWD
P=plastron
B=$P/buildroot
# shellcheck disable=SC2034 # scripts/flavor.sh reads it
PLASTRON_BOARDS=$B/board
. $P/scripts/flavor.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
D=drivers/video/fbdev/sunxi/disp2/disp
FB=$D/dev_fb.c
ROT=$D/fb_g2d_rot.c
ROTH=$D/fb_g2d_rot.h
U=$(printf '\037')

# The A133's boards: plastron's flavors with SOC=a133, by board folder
boards=$(for f in $B/board/*/*.flavor; do
	[ "$(flavor_get "$f" SOC)" = a133 ] || continue
	b=${f%/*}
	echo "${b##*/}"
done | sort -u)

# series BOARD: its kernel patches in the order the build applies them
series() {
	ls "$B"/board/brick/linux/patches/*.patch
	[ "$1" = brick ] || ls "$B/board/$1/linux/patches/"*.patch 2>/dev/null
	return 0
}

# Each hunk of the three files in every patch of the A133's boards, as
# "patch, file, hunk's function, old side, new side" with the unit separator
# between; a side is its lines joined with a space, tabs and runs of spaces
# made one space, none after "(" or before ")"
for b in $boards; do series "$b"; done | sort -u | while read -r p; do
	awk -v p="$p" -v u="$U" '
		function norm(s) {
			gsub(/[ \t]+/, " ", s)
			gsub(/\( /, "(", s)
			gsub(/ \)/, ")", s)
			sub(/^ /, "", s)
			sub(/ $/, "", s)
			return s
		}
		function flush() {
			if (f != "" && h) print p u f u fn u norm(o) u norm(n)
			h = 0; o = ""; n = ""
		}
		/^diff / { flush(); f = ""; next }
		/^\+\+\+ / { f = $2; sub(/^b\//, "", f); next }
		/^--- / { next }
		/^@@ / { flush(); fn = $0; sub(/^@@ [^@]* @@ ?/, "", fn); h = 1; next }
		!h { next }
		/^-/ { o = o " " substr($0, 2); next }
		/^\+/ { n = n " " substr($0, 2); next }
		/^ / { o = o " " substr($0, 2); n = n " " substr($0, 2); next }
		END { flush() }
	' "$p"
done | grep -F -e "$U$FB$U" -e "$U$ROT$U" -e "$U$ROTH$U" > "$T/hunks"

# has FILE FUNCTION-PREFIX NEW [OLD]: the patches with a hunk of FILE, in a
# function whose name starts with FUNCTION-PREFIX ("" for any), whose new
# side has NEW and, when given, whose old side has OLD
has() {
	awk -F "$U" -v f="$1" -v fn="$2" -v new="$3" -v old="${4:-}" '
		$2 == f && index($3, fn) == 1 && index($5, new) && (old == "" || index($4, old)) { print $1 }
	' "$T/hunks" | sort -u
}

def=$(has $ROT "" "int fb_g2d_rot_apply(struct fb_g2d_rot_t *inst, struct disp_layer_config *config, unsigned int yoffset) {")
[ -n "$def" ] && ok "fb_g2d_rot_apply() takes the page to turn ($(basename "$def"))" ||
	bad "no patch defines fb_g2d_rot_apply(struct fb_g2d_rot_t *inst, struct disp_layer_config *config, unsigned int yoffset)"
ptr=$(has $ROTH "struct fb_g2d_rot_t {" "int (*apply)(struct fb_g2d_rot_t *inst, struct disp_layer_config *config, unsigned int yoffset);")
[ -n "$ptr" ] && ok "struct fb_g2d_rot_t's apply pointer takes it too" ||
	bad "no patch gives struct fb_g2d_rot_t's apply pointer the page (unsigned int yoffset)"
src=$(has $ROT "int fb_g2d_rot_apply(" \
	"inst->info.src_image_h.laddr[0] = inst->fb->fix.smem_start + inst->fb->fix.line_length * yoffset;" \
	"inst->fb->fix.line_length * inst->fb->var.yoffset;")
[ -n "$src" ] && ok "the G2D's source is that page, where it was the framebuffer's var.yoffset (the pan before)" ||
	bad "no patch makes fb_g2d_rot_apply()'s src_image_h.laddr[0] the page it is given, in place of fb->var.yoffset"
pan=$(has $FB "static int sunxi_fb_pan_display(" "if (g_fbi.fb_rot[sel]) g_fbi.fb_rot[sel]->apply(g_fbi.fb_rot[sel], &config, var->yoffset);")
[ -n "$pan" ] && ok "sunxi_fb_pan_display() gives it the pan's own var->yoffset" ||
	bad "no patch makes sunxi_fb_pan_display() pass var->yoffset to the G2D's apply"
req=$(has $FB "static s32 display_fb_request(" "g_fbi.fb_rot[fb_id]->apply(g_fbi.fb_rot[fb_id], &config, y_offset);")
[ -n "$req" ] && ok "display_fb_request() gives it the y_offset it sets the layer up with" ||
	bad "no patch makes display_fb_request() pass y_offset to the G2D's apply"
# shellcheck disable=SC2086 # patch paths of plastron's, no spaces; none when not found
fix=$(printf '%s\n' $def $ptr $src $pan $req | sort -u)

# The boards that turn the framebuffer
patched() { # board: <board>_defconfig as its patches leave it, made in $T/<board>
	o=$T/$1
	mkdir -p "$o"
	for p in $(series "$1"); do
		(cd "$o" && git apply --include='arch/arm64/configs/*' "$R/$p") || return 1
	done
	[ -f "$o/arch/arm64/configs/$1_defconfig" ] && echo "$o/arch/arm64/configs/$1_defconfig"
}
turned=
for b in $boards; do
	if ! cfg=$(patched "$b"); then
		bad "${b}_defconfig does not come out of the A133's kernel patches"
		continue
	fi
	last=$(grep -E '^(CONFIG_SUNXI_DISP2_FB_HW_ROTATION_SUPPORT=|# CONFIG_SUNXI_DISP2_FB_HW_ROTATION_SUPPORT is not set)' "$cfg" | tail -n 1)
	[ "$last" = CONFIG_SUNXI_DISP2_FB_HW_ROTATION_SUPPORT=y ] || continue
	turned="$turned $b"
	s=$(series "$b")
	if [ -z "$fix" ]; then
		bad "$b turns its framebuffer with the G2D, and no patch makes a pan turn its own page"
		continue
	fi
	miss=
	for p in $fix; do printf '%s\n' "$s" | grep -qxF "$p" || miss="$miss $(basename "$p")"; done
	[ -z "$miss" ] && ok "$b turns its framebuffer with the G2D, and its series has the fix" ||
		bad "$b turns its framebuffer with the G2D, and its series lacks:$miss"
	# Nothing after the fix in that series touches the three files
	lastfix=$(printf '%s\n' "$s" | awk -v fix="$fix" '
		BEGIN { n = split(fix, a, "\n"); for (i = 1; i <= n; i++) w[a[i]] = 1 }
		$0 in w { l = NR }
		END { print l + 0 }')
	later=$(printf '%s\n' "$s" | tail -n +"$((lastfix + 1))" | while read -r p; do
		cut -d "$U" -f 1 "$T/hunks" | grep -qxF "$p" && basename "$p"
	done)
	[ -z "$later" ] && ok "no patch after it in $b's series touches $(basename $FB) or fb_g2d_rot.[ch]" ||
		bad "patches after the fix in $b's series touch the driver, check the fix still holds: $(printf '%s\n' "$later" | tr '\n' ' ')"
done
case " $turned " in
*" smartpro "*) ok "the Smart Pro's kernel turns its framebuffer (smartpro_defconfig after its patches)" ;;
*) bad "smartpro_defconfig, as its patches leave it, does not turn the framebuffer with the G2D: this check holds the wrong thing" ;;
esac

# The Smart Pro's kernel is the Brick's patches, then its own
S=$P/scripts/build-brick-kernel.sh
grep -q '^BOARD=/src/buildroot/board/brick/linux$' $S &&
	grep -q '^for p in "\$BOARD"/patches/\*\.patch; do patch -p1 -F0' $S &&
	grep -q '^	for p in /src/buildroot/board/\$DEV/linux/patches/\*\.patch; do patch -p1 -F0' $S &&
	ok "an A133 board's kernel takes the Brick's patches, then its own (scripts/build-brick-kernel.sh)" ||
	bad "scripts/build-brick-kernel.sh no longer applies the Brick's patches, then the board's: this check reads the wrong series"

echo "g2d-pan: $fails failed"
[ "$fails" = 0 ]

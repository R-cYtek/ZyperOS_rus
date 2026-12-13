#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""No device guessed: the launcher asks the profile what the handheld has and
the platform what the system has, never a file's presence or a stub's answer
(docs/building.md, Devices).

In src/*.c and src/*.h, outside src/device/ and src/profile.c, it fails on:
  - access("/usr/sbin/...") - what the system has is plat_system_has()'s;
  - plat_usb_peer() compared with USB_PEER_UNKNOWN as a capability (a port
    that cannot tell what is plugged in is not a device's identity);
  - a handheld's id as a string literal ("pixel2") - a device by name;
  - device_profile_<id> or device_profile_desktop - a device's profile by
    name, which a device build does not even link (it has its own alone);
  - td_model_pixel2 and the like - a handheld's drawing by name, for the
    same reason (plat_profile()->model is the one in force).
src/usblink.c may still compare with USB_PEER_UNKNOWN: it acts on the peer
it is told, not on which device it runs on.

And no device by name in a condition for the USB port's behaviour, in the
launcher's shared USB code (src/ outside src/device/: its usb, udc,
gadget, xfer, link, cable, hare, sshlink, devmode, phonelink and hotspot
files), in plastron's shared USB programs (package/usbrole, package/usbdrive)
or in a shared script (every shell script in board/px2's overlay, which the
R36S's image takes too, and in board/zyperos's, and sd/zyperos's): a word
with a handheld's id in it, in lower or upper case (r36s, R36S, PIXEL2), in
an if, an #if, a case, a test, a ?: or an && / ||.

The ids are config/handhelds' (tools/handhelds.py), so a handheld added
there is held to all of it at once. A device's behaviour enters through its own files (src/device/:
its profile, such as its USB port's usb_port, src/usbport.h) or its board's defaults
(board/<board>/rootfs-overlay/etc/default/*). Comments may cite a device.

    python3 tools/devices-lint.py        (make check-devices runs it)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'src'
sys.path.insert(0, str(ROOT / 'tools'))
from handhelds import ids  # noqa: E402

HANDHELDS = ids()
NAMES = '|'.join(HANDHELDS)

RULES = [
    (re.compile(r'access\(\s*("/usr/sbin/|HOSTAPD\b)'), 'a system program by its file: use plat_system_has()'),
    (re.compile(r'plat_usb_peer\(\)\s*[!=]=\s*USB_PEER_UNKNOWN|USB_PEER_UNKNOWN\s*[!=]=\s*plat_usb_peer\(\)'),
     'the USB peer as a device guess: use the profile (usb_shared_port, wifi)'),
    (re.compile(r'"(%s)"' % NAMES), 'a device by name: ask the profile'),
    (re.compile(r'\bdevice_profile_(%s|desktop)\b' % NAMES),
     'a device\'s profile by name (a device build links its own alone): use plat_profile() or plat_profile_at()'),
    (re.compile(r'\btd_model_(%s|desktop)\b' % NAMES),
     'a handheld\'s model by name (a device build links its own alone): use plat_profile()->model'),
]
# A device's name in a condition (above), in C with its comments out
COND_C = re.compile(r'^\s*#\s*(if|ifdef|ifndef|elif)\b|\b(if|while|switch|case)\b|\?|&&|\|\|')
DEVICE_WORD = re.compile(r'\b\w*(%s|%s)\w*\b' % (NAMES, NAMES.upper()))
# and in shell, its comments out
COND_SH = re.compile(r'\b(if|elif|while|case|test)\b|\[|&&|\|\|')
# Every script of the overlays more than one board takes (board/px2's, which
# the R36S's image takes too, and board/zyperos's), and the card's shared ones
SHARED_SH_GLOBS = ['plastron/buildroot/board/px2/rootfs-overlay/**/*',
                   'plastron/buildroot/board/zyperos/rootfs-overlay/**/*',
                   'sd/zyperos/*.sh']
SHARED_C = ['plastron/buildroot/package/usbrole/src', 'plastron/buildroot/package/usbdrive/src']
# the launcher's USB files: the port, its link and what runs over it
USB_FILE = re.compile(r'usb|udc|gadget|xfer|link|cable|hare|sshlink|devmode|phonelink|hotspot')

# Files a rule does not apply to, each with its reason
ALLOW = {
    ('src/usblink.c', 1): 'acts on the peer it is told about',
}
# Device names in a shared condition that were there before the rule named
# every handheld (it named the R36S and the Pixel 2 alone until
# config/handhelds): how many each file has, and why. More fails; fewer
# says to lower the number, so the debt only goes down. usbdrive takes the
# Brick's facts and keys on -DUSBDRIVE_BRICK (usbdrive.mk); moving them into
# per-board files is a known gap (docs/porting.md, "Known gaps")
KNOWN = {
    'plastron/buildroot/package/usbdrive/src/device.h': 1,
    'plastron/buildroot/package/usbdrive/src/usbdrive.c': 4,
}


def strip_comments(text):
    """C comments out, newlines kept, so line numbers stay true"""
    out, i, n = [], 0, len(text)
    while i < n:
        if text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:j]))
            i = j
        elif text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif text[i] == "'":
            # a character literal, '"' among them, kept as it is
            j = i + 1
            while j < n and text[j] != "'":
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text[i] == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(text[i])
            i += 1
    return ''.join(out)


def shared_scripts():
    """The shared overlays' and the card's shell scripts (a #! line)"""
    out = []
    for g in SHARED_SH_GLOBS:
        for p in sorted(ROOT.glob(g)):
            if not p.is_file():
                continue
            try:
                head = p.read_bytes()[:64]
            except OSError:
                continue
            if head.startswith(b'#!') and b'sh' in head.split(b'\n')[0]:
                out.append(p)
    return out


def self_test():
    """The two rules on lines whose answer is known, so a rule that stops
    matching fails here and not in silence"""
    bad_c = ['#if RK_R36S_PORT', 'if (!strcmp(RK_ID, "r36s")) return;', 'ok = is_pixel2 && free;',
             'case DEV_R36S:', 'return r36s ? host : device;', '#ifdef USBDRIVE_BRICK',
             'if (smartpro_pads) return;']
    good_c = ['/* the R36S\'s port */', 'static const usb_port r36s_port = { true };', 'x = y ? 1 : 2;']
    bad_sh = ['if [ "$BOARD" = r36s ]; then', 'case $DEVICE in pixel2) ;; esac', '[ -e /r36s ] && ROLE=host']
    good_sh = ['# the R36S binds here too', 'PRODUCT="R36S"', 'if [ -r /etc/default/usbgadget ]; then']
    fails = 0
    for line in bad_c:
        code = strip_comments(line)
        if not (COND_C.search(code) and DEVICE_WORD.search(code)):
            print(f'FAIL devices-lint self-test: C not caught: {line}')
            fails += 1
    for line in good_c:
        code = strip_comments(line)
        if COND_C.search(code) and DEVICE_WORD.search(code):
            print(f'FAIL devices-lint self-test: C caught wrongly: {line}')
            fails += 1
    for line in bad_sh + good_sh:
        code = re.sub(r'(^|\s)#.*$', '', line)
        hit = bool(COND_SH.search(code) and DEVICE_WORD.search(code))
        if hit != (line in bad_sh):
            print(f'FAIL devices-lint self-test: shell {"not caught" if line in bad_sh else "caught wrongly"}: {line}')
            fails += 1
    if not shared_scripts():
        print('FAIL devices-lint self-test: no shared script found to read')
        fails += 1
    return fails


def main():
    bad = self_test()
    for path in sorted(SRC.glob('*.[ch]')):
        rel = path.relative_to(ROOT).as_posix()
        if rel == 'src/profile.c':
            continue
        text = strip_comments(path.read_text(errors='replace'))
        for k, (rx, why) in enumerate(RULES):
            if (rel, k) in ALLOW:
                continue
            for m in rx.finditer(text):
                line = text.count('\n', 0, m.start()) + 1
                print(f'FAIL {rel}:{line}: {why}')
                bad += 1
    # a device by name in a condition: the launcher's shared C, usbrole's
    c_files = [p for p in sorted(SRC.glob('*.[ch]')) if USB_FILE.search(p.name)]
    for d in SHARED_C:
        c_files += sorted((ROOT / d).glob('*.[ch]'))
    for path in c_files:
        rel = path.relative_to(ROOT).as_posix()
        text = strip_comments(path.read_text(errors='replace'))
        hits = [n for n, line in enumerate(text.split('\n'), 1)
                if COND_C.search(line) and DEVICE_WORD.search(line)]
        known = KNOWN.get(rel, 0)
        if len(hits) > known:
            for n in hits:
                print(f'FAIL {rel}:{n}: a device by name in a condition: give it a hook in its device file')
            bad += len(hits) - known
        elif len(hits) < known:
            print(f'note: {rel} has {len(hits)} device conditions, KNOWN says {known}: lower it')
    for path in shared_scripts():
        rel = path.relative_to(ROOT).as_posix()
        for n, line in enumerate(path.read_text(errors='replace').split('\n'), 1):
            code = re.sub(r'(^|\s)#.*$', '', line)
            if COND_SH.search(code) and DEVICE_WORD.search(code):
                print(f'FAIL {rel}:{n}: a device by name in a condition: read the board\'s etc/default file')
                bad += 1
    if bad:
        print(f'devices-lint: {bad} device guess(es)')
        return 1
    print('devices-lint: no device guessed in src/, and no device by name in a shared condition')
    return 0


if __name__ == '__main__':
    sys.exit(main())

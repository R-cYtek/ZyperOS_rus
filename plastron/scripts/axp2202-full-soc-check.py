#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""make check-axp2202-full-soc: a full battery reads 100% on an AXP2202.

The AXP2202's gauge counts against a model of the battery that the device
tree carries (battery-model's `parameter`), and its 100% is the model's top
voltage at rest. The charger stops at pmu_init_chgvol. The Brick's and the
Smart Pro's model ends at 4.15 V, which a charge to 4.2 V reaches. The Smart
Pro S's, TrimUI's own too, ends at 4.30 V, a cell charged to 4.35 V, and its
charger stops at 4.2 V: a full battery is 88% in the gauge. pmu_bat_full_soc
in the battery's node says so, and the driver shows the percentage by it
(board/smartpros/linux/patches/0012).

In each board tree with an AXP2202 battery node, then: what the gauge reads
at the end of a charge is worked out from the tree's own values, and the line
is there with that number where it is under 100, and is not there otherwise.

  the end of a charge  pmu_init_chgvol, less the current it stops at
                       (pmu_terminal_chgcur, the driver's 128 mA with no
                       line) over the battery's resistance (pmu_battery_rdc)
  the model's voltages X-Powers does not document the bytes. Read off two
                       models: 21-22 the top voltage in mV, 27-28 the
                       capacity in mAh, and from 29 on 22 voltages, high byte
                       first, each high byte less 10, 10, 5, 0, 0, 5, 0, 0 in
                       turn. The first is the top voltage and the list falls
                       to the end in both, which this check asks of every
                       model before it uses one
  their percentages    100, 95, 90, 80, 70, 60 and 50 for the first seven.
                       In a Smart Pro S's battery log the 8 starts over 50%
                       after half an hour or more off lie 2.3 points from
                       that (root mean square, 24 mV added for the load of a
                       start), and 15.7 points from the Brick's model

  axp2202-full-soc-check.py
      Every tree under plastron/buildroot/board/*/dts. Host Python, no
      device.
"""
import glob
import importlib.util
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location(
    'axp2202_usb_current_check', os.path.join(HERE, 'axp2202-usb-current-check.py'))
dts = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(dts)

COMPATIBLE = 'x-powers,axp2202-bat-power-supply'
HIGH_LESS = (10, 10, 5, 0, 0, 5, 0, 0)
VOLTAGES = 22
PERCENT = (100, 95, 90, 80, 70, 60, 50)
TERMINAL_MA = 128       # axp2202_battery.c, with no pmu_terminal_chgcur

failed = []


def check(ok, what):
    print(('  ok   ' if ok else '  FAIL ') + what)
    if not ok:
        failed.append(what)
    return ok


def battery(text):
    """The battery node's numbers, its &label blocks over them, or None"""
    m = re.search(r'compatible\s*=\s*"%s"' % re.escape(COMPATIBLE), text)
    b = dts.opening(text, m.start()) if m else -1
    if b < 0:
        return None
    label = re.match(r'\s*([\w-]+)\s*:', text[text.rfind('\n', 0, b) + 1:b])
    blocks = [dts.own(dts.body(text, b))]
    if label:
        for r in re.finditer(r'&%s\s*\{' % re.escape(label.group(1)), text[b:]):
            blocks.append(dts.own(dts.body(text, b + r.end() - 1)))
    p = {}
    for blk in blocks:
        for k, v in re.findall(r'\b(pmu_\w+)\s*=\s*<\s*(\w+)\s*>', blk):
            p[k] = int(v, 0)
    return p


def model(text):
    """The gauge's model: its bytes, as the driver reads them (u8)"""
    m = re.search(r'\bbattery-model\s*\{\s*parameter\s*=\s*<([^>]*)>', text)
    return b''.join(int(c, 0).to_bytes(4, 'big') for c in m.group(1).split()) if m else b''


def voltages(raw):
    """(top, its voltages in mV), or None for a model that is not read right"""
    if len(raw) < 29 + 2 * VOLTAGES:
        return None
    top = int.from_bytes(raw[21:23], 'big')
    mv = [((raw[29 + 2 * i] + HIGH_LESS[i % 8]) << 8) + raw[30 + 2 * i] for i in range(VOLTAGES)]
    return (top, mv) if mv[0] == top and all(a >= b for a, b in zip(mv, mv[1:])) else None


def percent(at, mv):
    """What a gauge with these voltages reads at `at` mV, at rest"""
    if at >= mv[0]:
        return 100
    for hi, lo, p, q in zip(mv, mv[1:], PERCENT, PERCENT[1:]):
        if at >= lo:
            return q + (p - q) * (at - lo) / (hi - lo)
    return None


def main():
    trees = sorted(glob.glob(os.path.join(dts.BOARDS, '*', 'dts', '*.dts')))
    held = 0
    for path in trees:
        name = os.path.relpath(path, dts.BOARDS)
        text = dts.tree(path)
        p = battery(text)
        if p is None:
            continue
        held += 1
        m = voltages(model(text))
        if not check(m is not None, '%s: its gauge model reads as voltages that fall from its top one' % name):
            continue
        if not check('pmu_init_chgvol' in p and 'pmu_battery_rdc' in p,
                     '%s: its battery node names pmu_init_chgvol and pmu_battery_rdc' % name):
            continue
        end = p['pmu_init_chgvol'] - p.get('pmu_terminal_chgcur', TERMINAL_MA) * p['pmu_battery_rdc'] / 1000
        full = percent(end, m[1])
        if not check(full is not None, '%s: a charge ends in the upper half of its model' % name):
            continue
        want = int(full) if full < 100 else None
        got = p.get('pmu_bat_full_soc')
        says = 'names no pmu_bat_full_soc' if got is None else 'names pmu_bat_full_soc %d' % got
        check(got == want, '%s: a charge ends at %.0f mV at rest, %s%% in a gauge that counts to %d mV, and the tree %s'
              % (name, end, '100' if want is None else '%d' % want, m[0], says))
    check(held > 0, 'a board tree has an AXP2202 battery node (%d trees read)' % len(trees))
    if failed:
        print('axp2202-full-soc-check: %d failed' % len(failed))
        return 1
    print('axp2202-full-soc-check: all held')
    return 0


if __name__ == '__main__':
    sys.exit(main())

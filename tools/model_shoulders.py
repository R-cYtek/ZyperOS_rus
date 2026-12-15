#!/usr/bin/env python3
"""The R36S family's shoulder keys, one design for the R36S, the BatleXP G350
and the Powkiddy RGB20S, for their 3D models (tools/build-r36s-model.py,
build-g350-model.py, build-rgb20s-model.py).

Measured on a CAD model of a whole R36S (84 x 130 x 27.5 mm), read as data
and sliced across: its grip 21.0 deep from the front, its thin part 14.5,
and between them the back curving in, a cove 13.5 mm tall. Each shoulder is
a cap lying over that step, 15.5 wide: its foot on the grip's back 1.1 mm
under the cove's start, its face rising steeply to its crest, 6.4 mm proud
of the body 3.0 mm over the cove's start, and its back sloping up along the
cove to its top end 14.3 mm over the cove's start, 2.6 mm proud of the thin
part. (The reference also has a low lip under each pair of caps, which this
leaves out: the caps stand on no shelf.) Seen from
behind, a shield, flat on top and round below; nothing of the model is
copied, only these numbers.

Here the cap is an outline in the model's (depth, height) plane, depth y
back positive, from those numbers alone, laid on a case by four of its own:
its grip's back G and thin part's back T (depths), and Zs, the height where
its back leaves the grip for the thin part. On a case whose back steps there
at once (the R36S's and the G350's models), the cap's upper part follows the
reference's cove scaled to that case's step, so it fills the corner as the
real one does. Standard library only, so the Blender scripts import it from
tools/.
"""

# How far the cap stands proud of the body, mm, by u, mm over the cove's
# start (the reference's slices, 0.5 mm apart where it turns)
PROUD = [(-1.1, 0.0), (-0.5, 0.8), (0.0, 1.8), (0.5, 2.9), (1.0, 4.5), (1.5, 5.45), (2.0, 5.94),
         (2.5, 6.37), (3.0, 6.42), (3.5, 6.28), (4.0, 6.11), (4.5, 5.95), (5.5, 5.62), (6.5, 5.4),
         (7.5, 5.02), (8.5, 4.61), (9.5, 4.22), (10.5, 3.82), (11.5, 3.41), (12.5, 3.18),
         (13.5, 2.78), (14.0, 2.57), (14.3, 2.3)]
# The reference's cove, from the grip's back (0) to the thin part's (1), by
# u over its start; 13.5 mm tall
COVE = [(0.0, 0.0), (0.5, 0.017), (1.0, 0.057), (1.5, 0.14), (2.0, 0.215), (2.5, 0.295), (3.0, 0.37),
        (3.5, 0.44), (4.0, 0.5), (4.5, 0.55), (5.0, 0.6), (5.5, 0.65), (6.0, 0.70), (6.5, 0.75),
        (7.0, 0.77), (7.5, 0.81), (8.0, 0.85), (8.5, 0.87), (9.0, 0.89), (9.5, 0.91), (10.0, 0.94),
        (10.5, 0.95), (11.0, 0.97), (11.5, 0.975), (12.5, 0.99), (13.5, 1.0)]
# Its width, mm; seen from behind, a shield: flat on top, a half circle as
# wide as it below. A plate this thick, its lower end free from u LOW
WIDTH = 15.5
THICK = 3.0
LOW = 0.5
# Its top, u, and where its outline starts (its free end, as LOW)
TOP = PROUD[-1][0]
FOOT = 0.5


def _at(table, u):
    if u <= table[0][0]:
        return table[0][1]
    for (u0, v0), (u1, v1) in zip(table, table[1:]):
        if u <= u1:
            return v0 + (v1 - v0) * (u - u0) / (u1 - u0)
    return table[-1][1]


def back(u, G, T):
    """The body's back at u: the grip's below the step, the reference's cove
    scaled to this case's step above it"""
    return G if u <= 0 else G - (G - T) * _at(COVE, u)


def surface(u, G, T):
    """The cap's back at u, and how far it leans back from upright there
    (radians): where its name is moulded"""
    import math
    y = back(u, G, T) + _at(PROUD, u)
    dy = (back(u + .5, G, T) + _at(PROUD, u + .5)) - (back(u - .5, G, T) + _at(PROUD, u - .5))
    return y, math.atan2(-dy, 1.0)


def outline(G, T, Zs):
    """The cap's outline, (y, z) points: a curved plate THICK deep, its back
    from its free lower end up to its top end, where it goes into the body,
    then its inside back down, THICK in front of its back, so the step shows
    between it and the body as on the reference"""
    us = [u for u, _ in PROUD if u >= LOW]
    outer = [(back(u, G, T) + _at(PROUD, u), Zs + u) for u in us]
    inner = [(y - THICK, z) for y, z in reversed(outer)]
    # its top end into the body, and its free end rounded
    top = [(min(G, T) - 0.3, Zs + TOP), (min(G, T) - 0.3, Zs + TOP - THICK)]
    y0, z0 = outer[0]
    end = [(y0 - THICK / 2 + THICK / 2 * __import__('math').cos(a / 6 * 3.14159), z0 - THICK / 2 * __import__('math').sin(a / 6 * 3.14159))
           for a in range(7)]
    return outer + top[:1] + inner[1:] + end[::-1][1:-1]


def face(G, T, Zs):
    """Where the cap's shield lies: the middle of its back from the foot to
    the top end, (y, z), how far that back leans from upright (radians, the
    turn about x that takes a front view's outline onto it), and its length"""
    import math
    y0, z0 = back(FOOT, G, T) + _at(PROUD, FOOT), Zs + FOOT
    y1, z1 = back(TOP, G, T) + _at(PROUD, TOP), Zs + TOP
    return ((y0 + y1) / 2, (z0 + z1) / 2), math.atan2(y0 - y1, z1 - z0), math.hypot(y1 - y0, z1 - z0)

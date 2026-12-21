"""Argent coupe for the standard chassis. Run BuildMatchAssets.ps1 -Argent."""
from math import cos, sin, pi, sqrt
from pathlib import Path
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildMatchMeshes import (Mesh, alloy, amber, black, block, circular, curve, glass, lathe,
                              paint, pipe, rect, red, rubber, steel, surface, trim)

SIDES = (-1, 1)
silver = surface((.56, .59, .63), .28, .54)
bright = surface((.81, .82, .81), .24, .38)
carbon = surface((.015, .019, .026), .39, .29)
gunmetal = surface((.075, .085, .10), .30, .70)
lamp = surface((1, .93, .80), .18, .10, 4.2)
# In mesh space the ground is at -57 and the 20 cm tyres turn around z = -37.
AXLE = 65
HUB_Z = -37
# Cabin rings as rear x, front x, half width and height.
CABIN = [(-80,46,39,-9), (-74,40,38,-5), (-54,14,33,10), (-46,8,32,12.4), (-40,4,31.7,13)]


def width(x):
    return curve(x, [(-103,42), (-97,45.5), (-80,47.8), (-57,47.8), (-36,45),
                     (-20,43), (36,43), (54,47), (74,47), (94,43.5), (101,41)])


def deck(x):
    return curve(x, [(-103,-3.5), (-96,-3), (-60,-4.5), (-32,-5), (40,-7.5),
                     (70,-11), (92,-16), (101,-20)])


def roof(x):
    return curve(x, [(-43.5,13), (-40,14), (-35,14.4), (0,14.4), (4,14), (7.5,13)])


def side_panel(m, side, outline, y, depth, mat):
    m.loft([[(x, side*d, z) for x, z in outline] for d in (y, y+depth)], mat)


def face_panel(m, outline, x, depth, mat, side=1):
    m.loft([[(d, side*y, z) for y, z in outline] for d in (x, x+depth)], mat)


def shell(m):
    # The inner floor stops inboard of the swept front tyre at full lock.
    sections = []
    for x in range(-103, 102):
        w, z = width(x), deck(x)
        lip = max(-45, HUB_Z + sqrt(max(0, 23**2 - (abs(x)-AXLE)**2)))
        shoulder = max(z-1, lip+3.5)
        section = [(0,z), (19,z-.1), (31,z-.45), (34,z-.75), (w-6,shoulder),
                   (w-3,shoulder-.45), (w-.65,shoulder-1.6), (w,shoulder-2.6)]
        for t, inset in [(.15,0), (.67,.45), (.94,1.9), (1,2.4)]:
            section.append((w-inset, (shoulder-2.6)*(1-t) + lip*t))
        section += [(22,lip), (21,lip-.6), (20,-46), (0,-46)]
        sections.append([(x,y,z) for y,z in section] + [(x,-y,z) for y,z in reversed(section[1:-1])])
    m.loft(sections, silver)

    for s in SIDES:
        for axle in (-AXLE, AXLE):
            for mat, profile in [
                    (black, [(22.65,-20), (22.65,.3), (23.3,.4), (23.3,-20)]),
                    (silver, [(22.9,-1), (22.9,1.25), (23.4,1.75), (24.6,1.6), (27,-1.7)])]:
                rings = []
                for i in range(57):
                    a = -.32 + (pi+.64)*i/56
                    rings.append([(axle+r*cos(a), s*(width(axle+r*cos(a))+over), HUB_Z+r*sin(a))
                                  for r, over in profile])
                m.loft(rings, mat)
        # Three gills behind the front wheel, door seams and a team-colour rocker.
        for x in (36, 31.4, 26.8):
            side_panel(m, s, [(x,-15.5), (x-2.4,-15.5), (x-5.2,-26), (x-2.8,-26)], 42.3, .95, black)
        side_panel(m, s, [(-41,-48.5), (41,-48.5), (39,-42.5), (-39,-42.5)], 36, 9, paint)
        side_panel(m, s, [(-41,-50.5), (41,-50.5), (41,-48.6), (-41,-48.6)], 35, 10.6, carbon)
        pipe(m, [(37,s*42.7,-9), (35,s*43,-23), (33,s*42.6,-41)], .22, trim)
        pipe(m, [(-20,s*42.8,-8), (-20,s*43.2,-26), (-25,s*43,-41)], .22, trim)
        block(m, (-14,s*43,-13.5), (7,1,1.1), black, .4, 1)


def cabin(m):
    def ring(a, b, w, z):
        return [((a+b)/2+x, y, z) for x, y in rect((b-a)/2, w, 4, 6)]

    def side_glass(s, spans, mat, proud):
        m.loft([[(x, s*(w+pad), z) for x, pad in [(a,-1), (a,proud), (b,proud), (b,-1)]]
                for (_, _, w, z), (a, b) in zip(CABIN, spans)], mat)

    m.loft([ring(*row) for row in CABIN], glass)
    for s in SIDES:
        for end, mat in ((-1, silver), (1, black)):
            frames = []
            for a, b, w, z in CABIN:
                x = b-4 if end > 0 else a+4
                frames.append([(x+end*r*cos(i*pi/16), s*(w-4+r*sin(i*pi/16)), z)
                               for r, seq in [(4.6,range(9)), (3,range(8,-1,-1))] for i in seq])
            m.loft(frames, mat)
        # A solid rear quarter ends the side windows well ahead of the boot.
        side_glass(s, [(-77,-41), (-71,-40.5), (-51,-39), (-43,-38.7), (-38,-37)], silver, .8)
        side_glass(s, [(-12,-9.5)]*5, black, .35)
        pipe(m, [(43,s*39.2,-8), (18,s*38.6,-6.3), (-40,s*38.6,-5.3)], .6, black)
        pipe(m, [(31,s*38,-6), (29,s*43,-4), (27,s*46,-3.4)], .8, black)
        block(m, (26.5,s*46.6,-2.6), (7.5,8.4,3.6), silver, 1.5, 2, -.3*s)
        block(m, (22.7,s*46.4,-2.6), (.5,6.6,2.6), steel, .8)
    a, b, w, z = CABIN[-1]
    m.loft([ring(*row) for row in [(a-5,b+5,w+1,z-1.1), (a-3.5,b+3.5,w+.9,z),
                                   (a,b,w-.7,z+1), (a+5,b-4,w-4.7,z+1.4)]], silver)


def stripe(m):
    # One centre band across bonnet, roof and boot.
    for first, last, height, lift in [(47,100,deck,.2), (-43.4,7.4,roof,.1), (-102.6,-82,deck,.25)]:
        m.loft([[(x, y, height(x)+z) for y, z in [(-13,-.6), (-13,lift), (13,lift), (13,-.6)]]
                for x in [first+(last-first)*i/40 for i in range(41)]], paint)
    for s in SIDES:
        for x in (64, 68.4, 72.8, 77.2):
            block(m, (x,s*23,deck(x)-.1), (1.5,11,1), black, .3, 2, .12*s)


def nose(m):
    block(m, (100.5,0,-27.5), (6,84,16), silver, 3.2)
    face_panel(m, [(-39.5,-23), (39.5,-23), (37.5,-32.5), (-37.5,-32.5)], 102.6, 1.1, black)
    block(m, (103.3,0,-27.7), (1.2,33,7.8), silver, 2)
    for s in SIDES:
        for y in (38.4, 32.8, 27.2):
            face_panel(m, [(y,-24), (y-2.5,-24), (y-6.6,-31.5), (y-4.1,-31.5)], 103.4, .55, lamp, s)
    block(m, (100.5,0,-39.5), (7,86,9), silver, 2.4)
    face_panel(m, [(-27,-36.5), (27,-36.5), (23,-43), (-23,-43)], 103.4, .9, black)
    for z in (-38.2, -40, -41.8):
        block(m, (104.2,0,z), (.5,44,.5), trim, .2)
    block(m, (100.5,0,-47), (12,90,4.4), paint, 2, 2)
    block(m, (100.5,0,-50), (13,91,1.4), carbon, .7, 2)


def tail(m):
    block(m, (-102.5,0,-12), (5,86,16), silver, 2)
    block(m, (-103,0,-25), (5.4,86,14.5), black, 2)
    block(m, (-105.5,0,-11), (.7,46,6), carbon, 1.2)
    for s in SIDES:
        for z, mat in ((-10,red), (-14.6,amber), (-19.2,red)):
            block(m, (-105.7,s*38.4,z), (.9,8,3.8), mat, .8)
        lathe(m, (-106.6,s*25,-22), 0, [(4,9.4), (-.6,9.4), (-1,9), (-1,8.3), (4,8.3)],
              gunmetal, 48, True)
        # Full-height side plates carry the wing clear of the boot.
        side_panel(m, s, [(-86,-4.6), (-99,-5), (-111.5,9), (-111.5,13.6), (-95,13.6)], 40.5, 1.7, silver)
    block(m, (-102,0,-37.5), (7,89,9.5), paint, 2)
    block(m, (-101,0,-45), (11,80,5), gunmetal, 1.3)
    for y in (-30,-18,-6,6,18,30):
        side_panel(m, 1, [(-108,-42), (-92,-44), (-92,-50), (-107,-47)], y-.5, 1, trim)
    profile = [(-111.5,13.9), (-96,10.6), (-95,10), (-96,9.3), (-111.5,11.4)]
    m.loft([[(x,y,z) for x, z in profile] for y in (-40.6,40.6)], paint)


def wheel():
    m = Mesh()
    def spin(profile, mat, n=80, hollow=True):
        lathe(m, (0,0,0), 1, profile, mat, n, hollow)

    spin([(-7.5,15),(-7.5,18),(-7,19),(-6,19.8),(-5,20),(-3,20),(-2.7,19.5),
          (-2.4,20),(0,20),(.3,19.5),(.6,20),(3,20),(3.3,19.5),(3.6,20),
          (5,20),(6,19.8),(7,19),(7.5,18),(7.5,15)], rubber)
    spin([(-7.4,15.6),(7.4,15.6),(7.4,14.2),(-7.4,14.2)], black)
    spin([(-6,14.3),(1.2,14.3),(1.2,1),(-6,1)], black, 64)
    spin([(1.2,11.5),(2.2,11.5),(2.2,5),(1.2,5)], alloy, 64)
    # Five broad blades, swept slightly towards the rim.
    for t in circular(5):
        rows = []
        for r, y, half in [(1.5,6.7,1.6), (6,6.95,2.9), (14.4,7.1,6.2)]:
            a = t + .25*r/14
            rows.append([(r*cos(a)-u*sin(a), y+v, r*sin(a)+u*cos(a)) for u, v in
                         [(-half,-1.4), (-half,0), (-half*.7,.35), (half*.7,.35), (half,0), (half,-1.4)]])
        m.loft(rows, bright)
    spin([(4.5,15.6),(7.5,15.6),(7.75,15.3),(7.7,14.1),(4.5,14)], bright)
    spin([(4,3.4),(7,3.1),(7.45,2.5)], bright, 40, False)
    spin([(7.3,1.9),(7.72,1.6)], paint, 32, False)
    m.export("SM_ArgentWheel")


def body():
    m = Mesh()
    for build in (shell, cabin, stripe, nose, tail):
        build(m)
    m.export("SM_Argent")


if __name__ == "__main__":
    body()
    wheel()

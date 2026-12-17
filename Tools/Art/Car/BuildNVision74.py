"""Hyundai N Vision 74 for the standard chassis. Run BuildMatchAssets.ps1 -NVision74."""
from math import cos, sin, pi, sqrt
from pathlib import Path
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildMatchMeshes import (Mesh, alloy, black, block, circular, curve, glass, lathe,
                              paint, pipe, rect, red, rubber, steel, surface, trim)

SIDES = (-1, 1)
silver = surface((.56, .59, .63), .28, .54)
bright = surface((.81, .82, .81), .24, .38)
carbon = surface((.015, .019, .026), .39, .29)
led = surface((1, .84, .52), .18, .16, 3.2)
scarlet = surface((.83, .018, .008), .25, .38)
# In mesh space the ground is at -57 and the 20 cm tyres turn around z = -37.
AXLE = 65
HUB_Z = -37


def width(x):
    return curve(x, [(-103, 44), (-97, 46), (-80, 48), (-57, 48), (-38, 46),
                     (-23, 42), (36, 42), (54, 47.6), (74, 47.6), (94, 44), (101, 42)])


def deck(x):
    return curve(x, [(-103, -6), (-93, -4.5), (-32, -5), (40, -7.5),
                     (70, -10.5), (93, -15), (101, -17.5)])


def side_panel(m, side, outline, y, depth, mat):
    m.loft([[(x, side * d, z) for x, z in outline] for d in (y, y + depth)], mat)


def shell(m):
    # The inner floor stops inboard of the swept front tyre at full lock.
    sections = []
    for x in range(-103, 102):
        w, z = width(x), deck(x)
        dx = abs(x) - AXLE
        lip = max(-45, HUB_Z + sqrt(max(0, 23**2 - dx**2)))
        shoulder = max(z - 1, lip + 3.5)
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
                    (silver, [(22.9,-1), (22.9,.75), (23.4,1.25), (24.3,1.1), (26,-1.7)])]:
                rings = []
                for i in range(57):
                    a = -.32 + (pi+.64)*i/56
                    ring = []
                    for r, over in profile:
                        x = axle + r*cos(a)
                        ring.append((x, s*(width(x)+over), HUB_Z+r*sin(a)))
                    rings.append(ring)
                m.loft(rings, mat)
        # Recessed channels running down the sides of the bonnet.
        for mat, offset, radius in [(trim,0,.92), (paint,-3.3,2.32)]:
            m.loft([[(x,s*(35+offset+u),deck(x)-.47-.08*u+v) for u,v in rect(radius,.27,.12,2)]
                    for x in (40,54,70,89,93,97)], mat)
        # Rockers rise into the large cooling duct behind each door.
        side_panel(m,s,[(-43,-49), (43,-49), (41,-40), (-11,-40), (-29,-31), (-42,-31)],
                   34,12,carbon)
        side_panel(m,s,[(-42,-50), (42,-50), (42,-47), (-42,-47)], 33,14,paint)
        side_panel(m,s,[(-42,-50.5), (42,-50.5), (42,-49.7), (-42,-49.7)], 33,14.2,scarlet)
        side_panel(m,s,[(-40,-31), (-40,-11), (-37,-9), (-22,-9), (-21,-36), (-36,-28)],
                   41,5.6,trim)
        side_panel(m,s,[(-38,-26), (-38,-11), (-23,-11), (-23,-34)], 46.5,.4,black)
        for i in range(5):
            block(m, (-36+i*2.7,s*46.94,-19-i*.75), (.45,.34,13+i*1.5), carbon, .12, 1)
        block(m, (-31,s*46,-40), (19,.55,9), black, .65, 1)
        for x in (-39,-35,-31,-27,-23):
            block(m, (x,s*46.35,-40), (.78,.8,8.5), alloy, .3, 1)
        for i in range(21):
            block(m, (-9+1.85*i,s*46.1,-43.5), (.7,.45,6.6), trim, .19, 1, -.62)
        n_badge(m, 35, s*46.25, -43.6, 1.1)
        # Door seams and the crease where the skirt meets the door.
        pipe(m, [(36,s*42,-9), (35,s*42,-23), (35,s*41,-34), (31,s*40,-40)], .24, trim)
        side_panel(m,s,[(-22,-36), (35,-36), (35,-40), (-13,-40)], 39,4,silver)
        block(m, (-15,s*42,-13), (8,1,1.1), alloy, .4, 1)


def cabin(m):
    # Raked windscreen and long fastback glass, with narrow silver A-pillars
    # and broad, upright B-pillars separating the triangular quarter lights.
    stations = [(-97,46,39,-9), (-88,40,38,-5), (-48,14,33,10),
                (-39,8,32,12.4), (-33,4,31.7,13)]
    def ring(a,b,w,z):
        return [((a+b)/2+x,y,z) for x,y in rect((b-a)/2,w,4,6)]

    m.loft([ring(*row) for row in stations], glass)
    for s in SIDES:
        for end in SIDES:
            frames = []
            for a,b,w,z in stations:
                cx = b-4 if end > 0 else a+4
                frames.append([(cx+end*r*cos(i*pi/16), s*(w-4+r*sin(i*pi/16)), z)
                               for r, seq in [(4.6,range(9)), (3,range(8,-1,-1))] for i in seq])
            m.loft(frames, silver)
        m.loft([[(x,s*(w+pad),z) for x,pad in [(x0,-1), (x0,.65), (-22,.75), (-22,-1)]]
                for x0,w,z in [(-34,39,-9), (-33,38,-5), (-32,33,10), (-32,31.7,13)]], silver)
        pipe(m, [(43,s*39,-8), (18,s*38,-6), (-21,s*38,-5), (-84,s*38,-5)], .68, silver)
        # Compact blade mirrors on black stalks.
        pipe(m, [(31,s*38,-6), (29,s*44,-3), (27,s*48,-3)], .9, black)
        block(m, (27,s*47,-2.5), (6,10,3.3), paint, 1, 2, -.24*s)
        block(m, (24.1,s*47,-2.6), (.5,8,2.5), steel, .6)
    m.loft([ring(*row) for row in [(-39,9,32.7,11.9), (-37,7,32.6,13),
                                     (-33,4,31,14), (-28,0,27,14.5)]], silver)


def n_badge(m, x, y, z, scale):
    facing = 1 if y > 0 else -1
    outline = [(-4,-1.9), (-2.4,1.9), (-.8,1.9), (1.3,-.25),
               (2.2,1.9), (3.9,1.9), (2.3,-1.9), (.7,-1.9), (-1.4,.25), (-2.3,-1.9)]
    side_panel(m, facing, [(x+facing*u*scale,z+v*scale) for u,v in outline], abs(y), .15, bright)


def emblem(m, x, z, facing):
    # Oval cast badge centred on the two light bands.
    pipe(m, [(x, facing*5.7*cos(t), z+2.9*sin(t)) for t in circular(40)], .29, bright, 6, True)
    for y in (-2.5,2.5):
        pipe(m, [(x,facing*(y-1.2),z-2.2), (x,facing*(y+1.2),z+2.2)], .49, bright)
    pipe(m, [(x,facing*-2.5,z-.8), (x,facing*2.5,z+.8)], .5, bright)


def pixel(m, x, y, z, size, mat):
    # Square lenses stay flat even under the shared mesh's smooth normals.
    m.loft([[(d,y+u*size/2,z+v*size/2) for u,v in [(-1,-1),(1,-1),(1,1),(-1,1)]]
            for d in (x-.14,x+.14)], mat)


def fascia(m):
    # Dark visor with two pairs of warm rectangular projectors per side.
    block(m, (101,0,-23), (5,85,11), silver, 2)
    block(m, (103.4,0,-23), (2,84,8.5), glass, 1.6)
    emblem(m,104.55,-23,-1)
    block(m, (101,0,-34), (6,86,11.5), carbon, 2)
    block(m, (102,0,-39.8), (6,85,1.9), silver, .8)
    block(m, (104,0,-33.5), (1,58,8), black, 1.4)
    for z in (-36,-34,-32,-30):
        block(m, (104.5,0,z), (.6,56,.5), trim, .24)
    block(m, (101,0,-49.6), (14,91,2.8), paint, 1.4, 2)
    block(m, (101,0,-51.3), (14,91.4,1), carbon, 1.2, 2)
    for s in SIDES:
        for i in range(10):
            for j in range(3):
                lit = i % 5 < 4 and j != 0
                pixel(m,104.46,s*(40-i*2.15),-24.9+j*2.05,1.76,led if lit else trim)
        for i in range(4):
            block(m, (104,s*(32+2.6*i),-34), (.75,1,8), trim, .3, 0, -.2*s)
        side_panel(m,s,[(90,-37), (103,-40), (97,-43), (107,-49), (89,-49)], 35,9,carbon)
        side_panel(m,s,[(95,-43), (98,-42), (108,-48.7), (104,-49)], 43.8,1,silver)
        side_panel(m,s,[(103,-38), (104,-38), (107,-49), (100,-49)], 18,1,trim)

    # Recessed rear grille leaves space for both boost outlets.
    block(m, (-103,0,-11), (4.5,89,13), silver, 1.6)
    block(m, (-105,0,-10.7), (2,88,9.3), glass, 1.1)
    emblem(m,-106.14,-10.7,1)
    block(m, (-103,0,-23), (5,89,16), black, 1.4)
    for s in SIDES:
        for i in range(13):
            for j in range(3):
                pixel(m,-106.06,s*(42-i*2.13),-13+j*2.28,1.78,red if j != 1 or i < 2 else trim)
    for z in (-18,-20,-22,-24,-26,-28):
        block(m, (-105.6,0,z), (.48,86,.55), trim, .22)
    block(m, (-102,0,-36), (9,90,11), paint, 2)
    block(m, (-100,0,-43), (13,88,6), carbon, 1.3)
    for y in (-40,-33,-18,-9,0,9,18,33,40):
        side_panel(m,1,[(-108,-40), (-90,-43), (-90,-50), (-108,-46)], y-.5,1,trim)
    block(m, (-106.7,0,-35), (1,23,7.5), black, 1)
    for i in range(7):
        pixel(m,-107.25,(i-3)*2.1,-35,1.6,red)


def wing(m):
    # Cantilevered pylons hold a single inverted aerofoil above the hatch.
    for s in SIDES:
        side_panel(m,s,[(-99,-6), (-88,-6), (-100,6), (-108,7)], 29,1.6,carbon)
        block(m, (-94,s*30,-4.6), (12,4,1.5), trim, .7, 2)
        side_panel(m,s,[(-112,11), (-93,8), (-96,5.5), (-108,2), (-112,2)], 45,1.4,carbon)
        block(m, (-111,s*46.5,6.6), (1,.45,8.5), bright, .22, 1)
    profile = [(-111,10), (-95,7.6), (-94,7.1), (-95,6.4), (-103,6.1), (-111,8)]
    m.loft([[(x,y,z) for x,z in profile] for y in (-45.5,45.5)], paint)
    block(m, (-111,0,9.7), (1,91,1.3), scarlet, .35)
    # Block lettering on the inclined top surface reads from the chase camera.
    letters = [
        [(0,0,0,8), (6,0,6,8), (0,4,6,4)],                       # H
        [(0,8,3,4), (6,8,3,4), (3,4,3,0)],                       # Y
        [(0,8,0,0), (0,0,6,0), (6,0,6,8)],                       # U
        [(0,0,0,8), (0,8,6,0), (6,0,6,8)],                       # N
        [(0,0,0,8), (0,8,5,8), (5,8,6,7), (6,7,6,1), (6,1,5,0), (5,0,0,0)],
        [(0,0,2.6,8), (3.4,8,6,0), (1,3,5,3)],                   # A
        [(2,0,2,8)]]
    for i, strokes in enumerate(letters):
        for layer, (a,b,c,d) in enumerate(strokes):
            length = sqrt((c-a)**2 + (d-b)**2)
            corners = []
            for u,v in [(-.45,-.76), (length+.45,-.76), (length+.45,.76), (-.45,.76)]:
                x = -106.7 + b + (u*(d-b)+v*(c-a))/length
                y = -32 + 9.8*i + a + (u*(c-a)-v*(d-b))/length
                corners.append((x,y,10-(x+111)*.15))
            m.loft([[(x,y,z+h) for x,y,z in corners] for h in (-.12,.08+.01*layer)], bright)


def wheel():
    m = Mesh()
    def spin(profile, mat, hollow=True):
        lathe(m, (0,0,0), 1, profile, mat, 80, hollow)

    spin([(-7.5,15),(-7.5,18),(-7,19),(-6,19.8),(-5,20),(-3,20),(-2.7,19.5),
          (-2.4,20),(0,20),(.3,19.5),(.6,20),(3,20),(3.3,19.5),(3.6,20),
          (5,20),(6,19.8),(7,19),(7.5,18),(7.5,15)], rubber)
    spin([(-7.4,15.6),(7.6,15.6),(7.6,13),(-7.4,13)], black)
    spin([(-6,13.2),(5,13.2),(5,1),(-6,1)], alloy)
    spin([(7.44,15.8),(7.63,15.9),(7.68,15.5),(7.44,15.4)], bright)
    # Vented ring, satin disc and recessed conical centre.
    for t in circular(48):
        m.loft([[(r*cos(a),y,r*sin(a)) for a,y in [(t,6),(t,7.65),(t+.033,7.65),(t+.033,6)]]
                for r in (13.7,15.6)], silver)
    spin([(5.3,14.4),(7.7,14.4),(7.94,14.1),(7.94,10.2),(5.3,10.2)], bright)
    spin([(5,10.3),(7.94,10.3),(7.9,10),(6,3),(5,3)], steel)
    spin([(5,3.2),(7.6,3.2),(7.85,2.86)], carbon, False)
    spin([(7.8,2.7),(8,2.6)], scarlet, False)
    n_badge(m, 0, 7.98, 0, .48)
    for t in circular(4):
        m.loft([[(r*cos(t+a),y,r*sin(t+a)) for r,y in
                 [(17,7.39),(17,7.63),(17.52,7.63),(17.52,7.39)]]
                for a in [.035+j*(pi/2-.07)/20 for j in range(21)]], bright)
    m.export("SM_NVision74Wheel")


body = Mesh()
shell(body)
cabin(body)
fascia(body)
wing(body)
body.export("SM_NVision74")
wheel()

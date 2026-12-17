"""Three bodies for the standard rectangular chassis. BuildMatchAssets.ps1 -Lineup."""
from math import cos, sin, pi
from pathlib import Path
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildMatchMeshes import (Mesh, HUB, block, bottom, circular, curve, lathe, pipe, rect, surface,
                              alloy, amber, black, glass, paint, red, rubber, steel, trim, white)

SIDES = (-1, 1)
ivory = surface((.84, .82, .72), .27, .32)
carbon = surface((.012, .016, .023), .42, .28)
smoke = surface((.12, .003, .005), .21, .36)
ice = surface((.36, .86, 1), .2, .15, 3.5)


class BodyMesh(Mesh):
    """Lengthen the cabin between the arches, keeping tyres and outlets round."""
    def __init__(self, stretch, width):
        super().__init__()
        self.stretch = stretch
        self.width = width

    def ring(self, points):
        # Beyond the door sills, each axle and its arch move together. Only 4%
        # longitudinal scaling reaches the wheel wells. See PaddleSkins::Models.
        return super().ring((1.04*x + self.stretch*max(-1, min(1, x/28)), self.width*y, z)
                            for x,y,z in points)


def chassis(m, widths, heights, shoulders, arch, sill):
    """Loft each car's own belt line and deck above the same swept tyre envelope."""
    def width(x):
        return curve(x, widths)

    rows = []
    for x in range(-86, 87):
        w, deck, lip = width(x), curve(x, heights), bottom(x)
        top = max(curve(x, shoulders), lip + 4)
        section = [(0, deck), (31, deck), (35, deck-.3), (w-15, top-1),
                   (w-9, top), (w-3, top-.35), (w-.6, top-1.6), (w, top-2.6)]
        for t, inset in [(.12, .1), (.2, .76), (.64, 1.8), (.74, 1.3), (.92, .4), (1, 1)]:
            section.append((w-inset, (top-2.6)*(1-t) + lip*t))
        section += [(26, lip), (25, lip-.6), (24, -28), (0, -28)]
        rows.append([(x, y, z) for y,z in section] + [(x, -y, z) for y,z in reversed(section[1:-1])])
    m.loft(rows, paint)

    for s in SIDES:
        for axle in (-HUB, HUB):
            for mat, profile in [
                    (black, [(28.1,-22), (28.1,.4), (28.6,.4), (28.6,-22)]),
                    (arch, [(28.4,-1), (28.45,1.34), (29,1.8), (30,1.7), (31.7,.3), (32,-3)])]:
                rings = []
                for i in range(49):
                    a = .17 + (pi-.34)*i/48
                    ring = []
                    for r, over in profile:
                        x = max(-86, min(86, axle+r*cos(a)))
                        ring.append((x, s*(width(x)+over), max(bottom(x, 27.9), -32+r*sin(a))))
                    rings.append(ring)
                m.loft(rings, mat)
        block(m, (0,s*58,-26), (55,10,6), carbon, 2, 1)
        block(m, (0,s*63,-26), (53,1.35,1.4), sill, .6, 1)
    # A recessed rear valance leaves the two standard boost outlets unobstructed.
    block(m, (-86.9,0,-15), (3.4,111,24), carbon, 4)
    for y in (-18,-9,0,9,18):
        block(m, (-87,y,-24.5), (7,1.4,9), trim, .6, 1)


def greenhouse(m, sections, radius, post, roof):
    # Sections give the rear and front screen, half-width and height at each station.
    def ring(a, b, w, z, pad=0):
        return [((a+b)/2+x,y,z) for x,y in rect((b-a)/2+pad,w+pad,radius+pad,8)]

    m.loft([ring(*row) for row in sections], glass)
    for s in SIDES:
        for end, span in [(-1, post), (1, 2.4)]:
            rows = []
            for a,b,w,z in sections:
                corner = min(radius, (b-a)*.495)
                cx, cy = (a if end < 0 else b)-end*corner, w-corner
                arc = [(cx+end*r*cos(i*pi/16),s*(cy+r*sin(i*pi/16)),z)
                       for r,indices in [(corner+.8, range(9)), (corner-1, range(8,-1,-1))]
                       for i in indices]
                arc[9:9] = [(cx-end*span,s*(w+pad),z) for pad in (.8,-1)]
                rows.append(arc)
            m.loft(rows, paint)
    a,b,w,z = sections[-1]
    m.loft([ring(a,b,w,z+dz,pad) for dz,pad in [(-1,1.2),(.4,1.4),(1.6,-.1),(2,-3)]], roof)


def vesper(m):
    # Long nose, quad halo lights, swept rear screen and twin ivory competition stripes.
    deck = [(-86,8),(-70,7),(-32,6),(26,5),(75,3),(86,1)]
    chassis(m, [(-86,56),(-72,63),(-49,63.5),(-22,59),(26,58),(51,63),(68,63),(86,55)],
            deck, [(-86,7),(-62,9),(-26,5),(26,4),(58,5),(86,1)], paint, steel)
    greenhouse(m, [(-76,38,50,4),(-67,32,48,10),(-46,19,44,21),(-33,11,41,26)], 9, 6, paint)
    for s in SIDES:
        for y, w in [(8,12), (16,1.2)]:
            for path in [[(x,z) for x,z in deck if x >= 26], [(-31,27.7),(-29,28),(7,28),(10,27.7)]]:
                m.loft([[(x,s*y+u,z+.08+v) for u,v in rect(w/2,.12,.06,2)] for x,z in path], ivory)
        # Recessed heat extractors and bright rocker stripe.
        for i in range(4):
            x = 45+4*i
            block(m, (x,s*25,curve(x,deck)), (2.5,10,.9), trim, .8, 2, -s*.16)
        block(m, (0,s*58.7,-19), (54,2.4,3.8), ivory, .7, 1)
        block(m, (-15,s*58,1), (10,2,1.6), steel, .6, 1)
        for i in range(3):
            block(m, (-85-i*.1,s*(43+5*i),-.3), (10,3.6,11), black, 1, 0, -.2*s)
            block(m, (-90.1-i*.1,s*(43+5*i),-.3), (.7,2.1,9), red, .8, 0, -.2*s)
    for i in range(5):
        block(m, (-69+7*i,0,9.4+3.5*i), (5,71,1.1), trim, .5, 2)
    block(m, (-85,0,1.5), (6,110,13), trim, 2)
    block(m, (-86,0,8.6), (8,112,3.8), paint, 1.5, 2)
    block(m, (-88.6,0,1.5), (2,39,6), black, 1.5)
    block(m, (-89.7,0,1.5), (.7,17,1.3), steel, .6)
    block(m, (86,0,-13), (6,114,28), paint, 4)
    block(m, (89,0,-6), (2,111,14), steel, 3)
    block(m, (90,0,-6), (1.3,108,12.4), black, 2)
    for z in (-10,-7.5,-5,-2.5):
        block(m, (90.76,0,z), (.6,66,.66), alloy)
    for s in SIDES:
        for y in (36,48):
            # Scale the lamp radii vertically too so the four halos stay circular.
            for x, mat, profile in [(90, steel, [(-1,5.9),(1,5.8),(1.5,5.3)]),
                                    (91, glass, [(0,5),(1,4.7)]),
                                    (92, white, [(-.2,4.4),(.28,4.1),(.26,3.2),(-.2,3.1)])]:
                m.loft([[(x+d, s*y+r*cos(t), -6+m.width*r*sin(t)) for t in circular(32)]
                        for d,r in profile], mat, mat == white)
        block(m, (89,s*46,-19), (1.6,12,2.8), amber, 1)
    block(m, (89,0,-19.7), (2.5,70,8.6), carbon, 2)
    block(m, (88,0,-27), (8,118,3), trim, 1.4, 2)


def rampart(m):
    # Short forward cab, a ribbed bed recessed between the arches, tubular sports bar.
    chassis(m, [(-86,59),(-76,63),(-36,63),(-22,60),(25,60),(46,63),(71,63),(86,58)],
            [(-86,9),(-81,-1),(-23,-1),(-20,10),(47,10),(86,6)],
            [(-86,10),(37,10),(68,9),(86,6)], carbon, amber)
    greenhouse(m, [(-23,56,52,8),(-22,51,51,15),(-20,39,47,26)], 6, 4, paint)
    block(m, (-52,0,-.55), (61,72,1.3), carbon, .6, 2)
    for y in range(-32,33,8):
        block(m, (-52,y,.4), (57,2.4,1.1), trim, .48, 2)
    block(m, (-85,0,3.8), (7,115,14), paint, 2)
    block(m, (-85,0,10.4), (6.6,112,1.7), carbon, .8, 2)
    block(m, (-88.6,0,6), (1.3,17,3.6), black, 1)
    block(m, (-89.3,0,6), (.6,12,1), alloy)
    block(m, (-87,0,-23), (9,117,8), trim, 2)
    block(m, (-90.7,0,-21), (2,39,6), black, 1)
    pipe(m, [(-28,y,z) for y,z in [(-46,7),(-42,23),(-40,25),(-36,26),
                                    (36,26),(40,25),(42,23),(46,7)]], 2.2, trim, 12)
    for s in SIDES:
        pipe(m, [(-28,s*41,23),(-31,s*41,22),(-66,s*49,9)], 2, alloy, 12)
        block(m, (-52,s*40,4.2), (61,11,11.4), carbon, 2, 1)
        block(m, (-53,s*51,10.1), (64,10,1.5), carbon, .65, 2)
        block(m, (-87,s*51,-1), (7,12,22), black, 2)
        block(m, (-90.4,s*51,-1), (.9,10,20), smoke, 1.5)
        for z in (-7,-2,3,7):
            block(m, (-90.9,s*51,z), (.7,8,2.5), red if z != -7 else amber, .8)
        block(m, (0,s*60,-17), (54,4,10), carbon, 2, 1)
        for x in (-17,19):
            pipe(m, [(x,s*y,z) for y,z in [(59.95,6),(59.9,3.2),(59.24,.4),(58.48,-11)]], .17, black)
        block(m, (-9,s*59.7,4), (10,2,2.4), trim, .7, 1)
        pipe(m, [(35,s*48,10),(35,s*58,14)], 1.5, black)
        block(m, (35,s*59,15), (7,11,7), trim, 2)
        block(m, (31.4,s*59,15), (.8,9,5), alloy, 1.4)
        block(m, (38.4,s*59,15), (.8,10,1.2), amber, .4)
    # Amber marker bar over the windscreen, square headlights and a skid plate.
    block(m, (31,0,28), (6,72,3.1), carbon, 1)
    for y in range(-30,31,6):
        block(m, (34, y,28), (.8,4.7,1.8), amber, .45)
    for s in SIDES:
        for i in range(3):
            block(m, (62+i*4,s*32,8.5-i*.45), (2.8,13,1.3), carbon, .6, 2)
    block(m, (86,0,-8), (6,116,29), paint, 3)
    block(m, (88.5,0,-4), (3,113,18), carbon, 3)
    for z in (-9,-5,-1,3):
        block(m, (90,0,z), (1,70,1.7), alloy, .6)
    for s in SIDES:
        block(m, (90,s*45,-4), (1.5,19,15), glass, 2)
        for z in (-9,1):
            block(m, (91,s*45,z), (1.1,16,2), white, .7)
        block(m, (91,s*52,-4), (1.1,2.1,11), white, .7)
        block(m, (91,s*41,-4), (1.1,6,3), amber, .65)
    block(m, (90.6,0,-3), (1.3,17,7), trim, 1.7)
    for y in (-4,0,4):
        block(m, (91.3,y,-3), (.5,2.4,4), steel, .44, 0, -.32)
    block(m, (87,0,-20), (9,120,12), trim, 3)
    block(m, (88,0,-25), (8,61,8), alloy, 2)
    for y in range(-21,22,7):
        block(m, (92,y,-24), (.7,4,4.8), black, 1.4)
    for s in SIDES:
        block(m, (91.5,s*44,-19), (1.3,15,5), black, 1.5)
        block(m, (92,s*44,-19), (1,10,1.8), white, .7)


def manta(m):
    # Low central prow, high wheel pods and deeply cut flanks under a narrow canopy.
    chassis(m, [(-86,56),(-72,63),(-50,63),(-28,56),(-11,51),(22,52),(47,63.4),(67,63),(86,54)],
            [(-86,1),(-60,6),(-25,7),(30,2),(57,-3),(86,-12)],
            [(-86,3),(-62,9),(-45,8),(0,1),(32,4),(58,6),(71,4),(86,-7)], paint, ice)
    greenhouse(m, [(-61,55,36,-4),(-54,46,35,6),(-39,24,32,17),(-28,8,27,23),
                   (-20,-3,23,25)], 13, 1, carbon)
    # Central intake and engine spine.
    m.loft([[(x,y,z+v) for y,v in rect(w,h,2)] for x,z,w,h in
            [(-80,3,3,2),(-56,12,7,5),(-29,21,10,6),(-17,26,10,3.3)]], paint)
    block(m, (-17,0,27.8), (1,17,3.4), black, 1.6)
    block(m, (86,0,-19), (6,108,14), paint, 3)
    block(m, (88,0,-26.8), (8,121,3.6), carbon, 1.6, 2)
    block(m, (89,0,-20), (2,51,9), black, 2)
    block(m, (-86,0,-.6), (6,113,7.6), carbon, 2)
    block(m, (-89,0,.4), (.8,104,1.25), red, .6)
    for s in SIDES:
        # Side intake blade joins the sill to the rear haunch.
        m.loft([[(x,s*(w+u),z) for u,z in shape] for x,w,shape in [
            (-33,59,[(-7,-13),(0,-12),(0,0),(-6,4)]),
            (-24,55,[(-7,-26),(6,-21),(5,-1),(-5,3)]),
            (17,51,[(-5,-26),(10,-24),(5,-12),(-4,-6)]),
            (27,54,[(-5,-23),(7,-23),(3,-15),(-5,-11)])]], carbon)
        m.loft([[(x,s*(w+u),z+v) for u,v in rect(2.2,1.5,1)] for x,w,z in
                [(-33,59,1),(-22,60,0),(15,56,-11),(26,58,-15)]], paint)
        for i in range(3):
            block(m, (-19+5*i,s*(60.3-.45*i),-13), (2,2,14-i*2), alloy, .65, 1, -.36)
        # Wing uprights and swept end plates.
        pipe(m, [(-65,s*32,3),(-73,s*32,17),(-80,s*32,23)], 1.8, trim)
        block(m, (-80,s*59,23), (22,2.3,11), paint, 1.7, 1, -.17)
        block(m, (-80,s*60.2,23), (16,.55,2), ivory, .7, 1, -.17)
        block(m, (-88.6,s*47,-6.4), (2,18,12.5), black, 2)
        for i in range(3):
            block(m, (-89.9,s*(42+i*5),-6), (1.2,2.2,10), red, .8, 0, -.33*s)
        # Rising headlight blades follow the front wheel pods.
        for mat, w, shift, dz in [(carbon,9,0,-1.5),(white,1.1,5,1.2),(ice,1,-1,1.2)]:
            section = rect(w, 2.5 if mat == carbon else 1, .6)
            m.loft([[(x,s*(y+shift+u),z+dz+v) for u,v in section]
                    for x,y,z in [(89,42,-12),(86,43,-7),(78,46,-.4),(71,48,3.7),(67,49,2)]], mat)
        block(m, (88,s*43,-18), (5,22,12), carbon, 2)
        for j in range(3):
            block(m, (90.5,s*(37+j*6),-18), (1.2,2,10), alloy, .6, 0, s*.24)
    m.loft([[(x,y,z) for x,z in [(-90,26),(-89,27),(-71,24),(-70,22),(-83,22)]]
            for y in (-59,59)], trim)
    block(m, (-90,0,26), (1,114,1.7), paint, .5)


def manta_wheel():
    # The original swept-spoke rim, sized for the 25 cm wheel wells.
    bright = surface((.49, .53, .58), .26, .77)
    shadow = surface((.001, .002, .004), .72)
    m = Mesh()
    def spin(profile, mat, hollow=True):
        lathe(m, (0,0,0), 1, profile, mat, 72, hollow)
    spin([(-9,19),(-9,22),(-8.1,24),(-6.5,25),(-2,25),(-1.6,24.5),(-1.2,25),
          (2.2,25),(2.6,24.5),(3,25),(6.5,25),(8.1,24),(9,22),(9,19)], rubber)
    spin([(-9,19.4),(9,19.4),(9.25,18.6),(8.7,17.9),(-9,17.9)], trim)
    spin([(9.15,19.1),(9.37,18.97),(9.34,18.6),(9.17,18.6)], steel)
    spin([(-6,18),(-5,18)], shadow, False)
    spin([(0,14),(1,14),(1,5),(0,5)], alloy)
    for a in circular(5):
        for mat,lo,hi,y in [(trim,-1,1,7.8),(bright,-.89,-.09,8.94)]:
            rows = []
            for r,offset,w in [(3,.1,1.94),(8,.16,3.1),(14,.35,4.35),(18.3,.49,4.65)]:
                t = a+offset
                rows.append([(r*cos(t)-w*q*sin(t),y+depth,r*sin(t)+w*q*cos(t))
                             for q,depth in [(lo,-1.35),(lo,0),(hi,.28),(hi,-1.35)]])
            m.loft(rows,mat)
    spin([(3,5),(8.72,4.6),(9.3,3.7)],trim,False)
    spin([(9.2,2.4),(9.42,2.35)],alloy,False)
    m.export("SM_MantaWheel")


manta_wheel()
for name, design, stretch, width in [("Vesper", vesper, 10, .81),
                                     ("Rampart", rampart, 5.5, .875),
                                     ("Manta", manta, 9, .835)]:
    mesh = BodyMesh(stretch, width)
    design(mesh)
    mesh.export("SM_" + name)

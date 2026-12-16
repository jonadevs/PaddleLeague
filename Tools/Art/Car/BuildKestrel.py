"""Kestrel EV playtest. BuildMatchAssets.ps1 -Kestrel. Same chassis space as Modern Rally."""
from math import cos, sin, sqrt, pi
from pathlib import Path
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildMatchMeshes import (Mesh, block, rect, lathe, curve, circular, surface, pipe,
                              steel, alloy, glass, black, trim, rubber, red, white, bpy, out)

AXLE = 65
paint = surface((.034, .038, .044), .235, .49, tint=.94)
roof = surface((.012, .018, .027), .20, .58)
bright = surface((.49, .53, .58), .26, .77)
shadow = surface((.001, .002, .004), .72)


def width(x):
    return curve(x, [(-113, 46), (-107, 50), (-93, 52), (-73, 54), (-59, 54),
                     (-32, 50), (6, 48.8), (36, 50), (59, 53.6), (72, 53.6),
                     (86, 51.5), (94, 47.8), (98, 41)])


def deck(x):
    return curve(x, [(-113, 5), (-105, 7.6), (-74, 9.2), (-32, 8),
                     (20, 6), (54, 4), (77, .35), (92, -4), (98, -6)])


def hull(m):
    # Section through the centre keel, shoulder and return into each wheel arch.
    # The front wheel sweeps a radius of 26.8 through steering. Keep a little extra air.
    rows = []
    seams = {-30: [], 32: []}
    for x in range(-110, 97):
        w, z = width(x), deck(x)
        dx = abs(abs(x)-AXLE)
        lip = -32 + sqrt(max(0, 28.1**2-dx**2))
        swell = max(0, 1-(dx/35)**2)**2
        shoulder = max(z-.75+3.1*swell, lip+5)
        waist = max(0, 1-(x/51)**2)
        half = [(0, z+.35), (22, z), (30, z+.16), (34, z+.25),
                (w-12, z+.5+1.6*swell), (w-7, shoulder+.42), (w-3, shoulder),
                (w-.55, shoulder-1.1), (w, shoulder-1.83)]
        for t, inset in [(.05,.4), (.44,1.2+waist*1.6), (.68,1.8+waist*2.7),
                         (.74,1.9+waist*2.5), (.94,.85), (1,1.25)]:
            half.append((w-inset, (shoulder-1.83)*(1-t) + lip*t))
        half += [(22, lip), (21.5, lip-.25), (21, -33), (0, -33)]
        if x in seams:
            seams[x] = half[5:14]
        rows.append([(x,y,h) for y,h in half] + [(x,-y,h) for y,h in reversed(half[1:-1])])
    m.loft(rows, paint)
    for s in (-1, 1):
        for x, edge in seams.items():
            pipe(m, [(x, s*(y+.04), h) for y,h in edge], .135, trim, 5)
        for axle in (-AXLE, AXLE):
            for mat, section in [
                (black, [(27.65,-22),(27.65,.1),(28.4,.15),(28.45,-22)]),
                (paint, [(28.2,-.5),(28.3,.52),(29,.62),(30.5,.23),(31.6,-1.7),(29,-3)])]:
                rings = []
                for i in range(57):
                    t = pi*i/56
                    ring = []
                    for r, over in section:
                        x = axle+r*cos(t)
                        ring.append((x, s*(width(x)+over), -32+r*sin(t)))
                    rings.append(ring)
                m.loft(rings, mat)
        # Rising blade along the lower edge of the door.
        m.loft([[(x,s*(w+dy),z) for dy,z in [(-5,-33),(0,-34),(.65,-32),(.6,h),(-5,h-2)]]
                for x,w,h in [(-36,50,-22),(-30,49.5,-24),(7,48,-29),(35,49,-29)]], trim)
        block(m, (-21, s*49.32, 2.5), (10,1.2,1.65), trim, .48, 1)
        block(m, (-21, s*49.83, 2.6), (9.1,.38,1.1), paint, .28, 1)


def canopy(m):
    # A single uninterrupted glass sweep. Rounded rectangular sections taper
    # towards the floating wing and lean forward into the bonnet.
    def section(t, pad=0):
        nose = 54-41*t-9*t*t
        tail = -105+33*t+12*t*t
        w = 43.5-8*t-2*t*t
        return [((nose+tail)/2+x, y, 4 + 22.7*t - .016*x*(1-t))
                for x,y in rect((nose-tail)/2+pad, w+pad, 16+pad, 8)]

    m.loft([section(t) for t in (0,.12,.27,.46,.66,.82,.94,1)], glass)
    m.loft([section(t,p) for t,p in [(0.064,.7),(.123,.77),(.14,.37)]], black)
    m.loft([section(t,p) for t,p in [(.963,.56),(1,.65),(1.034,.3),(1.067,-4),(1.084,-12)]], roof)
    for s in (-1,1):
        # The C pillar sweeps into the shoulder below the rear quarter glass.
        rings = []
        for t in (.1,.25,.43,.60,.75,.9,.98):
            x = -83+33*t+12*t*t
            y = s*(43.5-8*t-2*t*t)
            z = 4+22.7*t+.82*(1-t)
            rings.append([(x+u,y+s*v,z) for u,v in
                          [(-9,-5),(-8,1),(-2,1.4),(14-8*t,.65),(14-8*t,-2)]])
        m.loft(rings, paint)
        m.loft([[(x+dx,s*(w+dy),z) for dx,dy in rect(2.4,1.35,.4)]
                for x,w,z in [(-84,26,13),(-86,26,22),(-88,26,27)]], trim)
    m.loft([[(x,y,z) for x,z in [(-95+d,27.2),(-94+d,28.7),(-90+d,29),
                                  (-79+d,27.95),(-78+d,27),(-84+d,26.35)]]
            for y,d in [(-44,3),(-42,2),(-30,.5),(0,0),(30,.5),(42,2),(44,3)]], bright)


def ends(m):
    # Taper the nose and tail through a series of chamfered end sections.
    def cap(sections, mat):
        m.loft([[(x,y,z+v) for y,v in rect(w,h,r)] for x,w,z,h,r in sections], mat)
    cap([(-109,48.5,-13.1,19.45,4),(-111.8,47.6,-11.9,18,4.4),
         (-113,45.4,-9.4,14.4,3.8),(-113.4,41,-5,9.3,2.7)], paint)
    cap([(-110,48,-23.4,9.8,3),(-112.5,46.6,-23,10,3),
         (-114.2,42,-22,7.6,2.8)],trim)
    cap([(-112,42,-31.1,2.7,1.6),(-114,37,-31,1.9,1.6)],black)
    for y in (-14,-7,7,14):
        block(m,(-113.5,y,-29.4),(2.4,.95,7.4),trim,.32)
    cap([(95,45.9,-18.6,13.8,3),(97.25,43,-18.4,13.1,3),
         (98,40,-17,11,2.4)], paint)
    cap([(97,36,-28,4.4,2.4),(98.45,33,-28.6,3.4,1.5)],shadow)
    block(m, (95.3,0,-32.7), (7.2,87,2.4), trim, 2.25, 2)
    for s in (-1,1):
        for front in (False, True):
            x = 98 if front else -113.45
            outward = 1 if front else -1
            z = -9.3 if front else 2.1
            lamp = white if front else red
            def strip(points, mat):
                rings = []
                for y,h,r in points:
                    centre = x + outward*(.18 if mat == glass else .93)
                    rings.append([(centre+u,s*y,z+h+v) for u,v in rect(.78 if mat == glass else .25,r,.09,2)])
                m.loft(rings, mat)
            strip([(13,-.1,.15),(16,0,1.9),(32,0,2.45),(39,.42,2),(41,1.4,.24)], glass)
            strip([(25,0,.28),(30,0,.65),(38,.35,.95),(40,1.1,.18)], lamp)
            for i in range(3):
                block(m,(x+outward*1.06, s*(17.4+i*2.9), z),(.45,1.79,1.32),lamp,.15)
        block(m,(97.3,s*38.65,-18.7),(1.95,3.7,13.2),trim,.95,0,-s*.13)
        block(m,(98.24,s*38.65,-18.7),(.52,1.8,11.3),shadow,.6,0,-s*.13)


def outlet():
    m = Mesh()
    # Local zero is the boost origin. The lip sits just outside the diffuser.
    m.loft([[(x, y+.32*z, z) for y,z in rect(w,h,.88)]
            for x,w,h in [(2.6,10.45,3.7),(-.28,10.45,3.7),(-.55,9.95,3.32),
                          (-.46,9.42,2.94),(2.6,9.42,2.94)]], alloy, True)
    block(m,(.27,0,0),(.62,20,6.65),shadow,.8)
    m.export("SM_KestrelOutlet")


def wheel():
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
    m.export("SM_KestrelWheel")


body = Mesh()
hull(body)
canopy(body)
ends(body)
body.export("SM_Kestrel")
wheel()
outlet()
# Assemble linked copies only after export. FBX parts need local pivots at zero.
def place(name, x, y, z, yaw=0):
    part = bpy.data.objects[name].copy()
    bpy.context.scene.collection.objects.link(part)
    part.location = (x/100, -y/100, z/100)
    part.rotation_euler.z = yaw


for side in (-1, 1):
    place("SM_KestrelOutlet", -114.5, side*28, -22)
    for axle in (-AXLE, AXLE):
        place("SM_KestrelWheel", axle, side*45, -32, pi if side < 0 else 0)
for source in ("SM_KestrelWheel", "SM_KestrelOutlet"):
    bpy.data.objects.remove(bpy.data.objects[source], do_unlink=True)
bpy.ops.object.select_all(action="DESELECT")
bpy.ops.wm.save_as_mainfile(filepath=str(out / "Kestrel.blend"))

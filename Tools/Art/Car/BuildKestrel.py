"""Kestrel EV. BuildMatchAssets.ps1 -Kestrel. Same chassis space as Modern Rally."""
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
garnet = surface((.23, .002, .004), .17, .42, .65)
shadow = surface((.001, .002, .004), .72)


def width(x):
    return curve(x, [(-113, 46), (-107, 49), (-93, 52), (-73, 54), (-59, 54),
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
    for x in range(-107, 95):
        w, z = width(x), deck(x)
        dx = abs(abs(x)-AXLE)
        lip = -32 + sqrt(max(0, 28.1**2-dx**2))
        swell = max(0, 1-(dx/35)**2)**2
        shoulder = max(z-.75+3.1*swell, lip+5)
        waist = max(0, 1-(x/51)**2)
        half = [(0, z+.35), (22, z), (30, z+.16), (34, z+.25),
                (w-12, z+.5+1.6*swell), (w-7, shoulder+.42), (w-3, shoulder),
                (w-.55, shoulder-1.1), (w, shoulder-1.83)]
        for t, inset in [(.05,.4), (.35,1.06+waist*1.3), (.68,1.8+waist*3.1),
                         (.74,1.9+waist*2.6), (.94,.85), (1,1.25)]:
            half.append((w-inset, (shoulder-1.83)*(1-t) + lip*t))
        half += [(22, lip), (21.5, lip-.25), (21, -33), (0, -33)]
        if x in seams:
            seams[x] = half[4:15]
        rows.append([(x,y,h) for y,h in half] + [(x,-y,h) for y,h in reversed(half[1:-1])])
    m.loft(rows, paint)
    for s in (-1, 1):
        for x, edge in seams.items():
            pipe(m, [(x, s*(y+.04), h) for y,h in edge], .16, trim, 6)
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
        block(m, (-21, s*48.72, 2.5), (10,1.5,2.1), black, .56, 1, -.06)
        block(m, (-21, s*49.46, 2.6), (8.95,.38,1.32), paint, .32, 1, -.06)


def canopy(m):
    # Shared perimeter for the glass, gasket, roof cap and the pillars.
    def outline(t, pad=0):
        nose = 54-41*t-9*t*t
        tail = -105+33*t+12*t*t
        w = 43.5-8*t-2*t*t
        centre = (nose+tail)/2
        return [(centre+x, y, 4 + 22.7*t - .016*x*(1-t))
                for x,y in rect((nose-tail)/2+pad, w+pad, 16+pad, 12)]

    m.loft([outline(i/20) for i in range(21)], glass)
    m.loft([outline(t,p) for t,p in [(.063,.35),(.095,.82),(.124,.74),(.14,.28)]], black)
    m.loft([outline(t,p) for t,p in [(.12,.74),(.128,.79),(.137,.66)]], alloy)
    m.loft([outline(t,p) for t,p in [(.94,.18),(.966,.76),(.997,.85),(1.02,.45),
                                     (1.043,-1.2),(1.065,-4),(1.08,-10)]], roof)
    for s in (-1,1):
        for kind,mat in [('windshield',trim),('door',black),('sail',paint)]:
            rings = []
            for i in range(16):
                t = .09 + .89*i/15
                w = 43.5-8*t-2*t*t
                nose = 54-41*t-9*t*t
                tail = -105+33*t+12*t*t
                if kind == 'windshield':
                    x = nose-15
                    profile = [(-2,-2),(-2,.28),(-1,.54),(1.8,.38),(2.4,-2)]
                elif kind == 'door':
                    x = -30-6*t
                    profile = [(-2,-2),(-2,.2),(-1.6,.38),(1.6,.38),(2,.2),(2,-2)]
                else:
                    x = tail+18
                    profile = [(-12,-10),(-9,-1.8),(-5,1.1),(2,1.38),
                               (15-12*t,.84),(16-12*t,-3)]
                rings.append([(x+u,s*(w+v),4+22.7*t-.016*(x+u-(nose+tail)/2)*(1-t))
                              for u,v in profile])
            m.loft(rings,mat)
        # Black aerofoil pylons with a wider foot where they meet the rear glass.
        m.loft([[(x+dx,s*(w+dy),z) for dx,dy in rect(d,b,.5)]
                for x,w,z,d,b in [(-83,25,11,5,1.9),(-84,25,16,4,1.6),
                                  (-87,26,24,2.1,1.1),(-87,26,27,3.8,1.45)]], trim)

    # Rolled tips and a dark lower surface keep the silver trailing edge legible.
    wing = [(-95,27.7),(-94.9,28.6),(-93,29),(-89,28.72),(-82,28.28),
            (-78.4,27.65),(-78,27.15),(-79,26.8),(-86,26.46),(-92,27)]
    for mat,section in [(bright,wing),(black,[(-94.6,27.7),(-91,27.6),(-80,27.2),
                                              (-82,26.36),(-88,26.18),(-93,26.98)])]:
        m.loft([[(x+3*t**4,y,27.5+(z-27.5)*(1-.55*t**8)-1.2*t**6)
                 for x,z in section] for y in range(-44,45,2) for t in [y/44]],mat)


def nose_x(y):
    # The lamp cover wraps around the nose just ahead of the front wheel.
    return 97.9 - .0009*y*y - .01*max(0,abs(y)-35)**2


def tail_x(y):
    return -113.45 + .0007*y*y + .019*max(0,abs(y)-36)**2


def ends(m):
    # Shape the bumper faces across the car. Keep the centre of the tail recessed
    # beneath the lamp ledge, then flare it out again over the diffuser.
    nose, tail, diffuser = [], [], []
    for y in range(-46,47):
        a = abs(y)
        x = nose_x(y)
        z = -5.3+.0011*y*y
        edge = max(0,a-40)/7
        nose.append([(93.68,y,-5.05), (94.5,y,-4.59+.00011*y*y), (x-.52,y,z-.37),
                     (x+.12,y,z-1.25),(x-.24,y,-12.5),(x-.4,y,-22),
                     (x+.55,y,-26-edge*3),(x+.3,y,-30.8),(x-.35,y,-32),
                     (93.7,y,-32)])
        x = tail_x(y)
        kick = max(0,a-31)*.46
        tail.append([(-106.85,y,7.29), (x+2.9,y,6.42), (x+.5,y,5.25),
                     (x,y,4.35), (x,y,.45), (x+1.6,y,-1.4),
                     (x+2.3,y,-9-kick), (x+.05,y,-13.6-kick),
                     (x+.12,y,-15.5-kick), (x+2,y,-25-kick), (-106.8,y,-31)])
        diffuser.append([(-105,y,-14-kick),(x+.75,y,-14.5-kick),
                         (x-.7,y,-16-kick),(x-.75,y,-24-kick*.5),
                         (x+.15,y,-28-kick*.28),(x+3,y,-32),(x+6,y,-33),(-105,y,-33)])
    # Turn each end section back into the side panel instead of leaving a flat cut.
    for rows,centre,outer in [(nose,93.94,47.62),(tail,-106.98,48.76),(diffuser,-106.98,48.24)]:
        for t in (.42,.72,.92,1):
            section = [(centre+(x-centre)*sqrt(1-t*t*.998),46+(outer-46)*t,
                        z-(z+14)*.085*t**3) for x,_,z in rows[0]]
            rows.append(section)
        rows[:0] = [[(x,-y,z) for x,y,z in row] for row in reversed(rows[-4:])]
    m.loft(nose,paint)
    m.loft(tail,paint)
    m.loft(diffuser,trim)

    # Dark intake in a swept chin, with two recessed horizontal vanes.
    for mat,section in [(trim,[(94,-31),(98,-30.95),(98.9,-32.4),(98.2,-33.5),(94,-33.8)]),
                        (shadow,[(97,-31.6),(98.7,-31.6),(98.6,-25.5),(97,-25.5)])]:
        m.loft([[(x-.001*y*y,y,z-(max(0,abs(y)-27)*.62 if mat == shadow and z > -26 else 0))
                 for x,z in section] for y in range(-36 if mat == shadow else -44,
                                                    37 if mat == shadow else 45,2)],mat)
    for z in (-30,-27.9):
        m.loft([[(98.65-.001*y*y+u,y,z+v) for u,v in rect(.2,.23,.09,2)]
                for y in range(-30,31,2)],alloy)

    # Shallow venturi and vertical strakes between the two boost ports.
    m.loft([[(x,y,z+.011*y*y) for x,z in [(-114.38,-26),(-114.45,-29),(-112,-32.8),
                                           (-106,-33.7),(-106,-26)]]
            for y in range(-16,17,2)],black)
    for y in (-14,-7,7,14):
        m.loft([[(x,y+d,z) for x,z in [(-114.7,-26),(-114.7,-30.6),(-112,-33.7),
                                        (-87,-34),(-87,-32),(-112,-25)]]
                for d in (-.48,.48)],alloy)
    for s in (-1,1):
        # Air curtains wrap into the front corners.
        for mat,dx,w in [(trim,.25,2.65),(shadow,.62,1.65)]:
            m.loft([[(nose_x(y+u)+dx+v,s*(y+u),z) for u,v in
                     [(-r,-1),(-r,.05),(-r+.36,.28),(r-.36,.28),(r,.02),(r,-1)]]
                    for y,z,r in [(41,-9,.45),(40,-12,w*.88),(38,-21,w),(39,-25,w*.6),(41,-29,.32)]],mat)
        # A painted chamfer sweeps from the headlight towards the windshield.
        pipe(m,[(x,s*y,z) for x,y,z in [(96,23,-5.05),(94.5,23.5,-4.5),(94,23.6,-4.66),(92,24,-4),(77,26,.42),
                                          (54,29,4.14),(40,32,5.23),(32,34,5.78)]],.14,trim,6)
    lamps(m)
    badge(m)


def lamps(m):
    # Recessed smoked lenses, a coloured inner bezel and a single luminous edge.
    for s in (-1,1):
        for front in (False,True):
            outward = 1 if front else -1
            face = nose_x if front else tail_x
            lamp = white if front else red
            def strip(points, mat, offset, depth):
                rings = []
                for y,z,h in points:
                    x = face(y)+outward*offset
                    rings.append([(x+u,s*y,z+v) for u,v in rect(depth,h,.13,2)])
                m.loft(rings,mat)
            if front:
                lens = [(15,-7,.14),(19,-7,1.52),(31,-6.8,2.8),
                        (39,-6.45,3.28),(42,-5.4,2.7),(45,-4,.12)]
                beam = [(18,-7,.13),(24,-6.85,.58),(38,-5.5,.9),(42,-4.65,.62),(44,-4,.1)]
            else:
                lens = [(12,2.8,.12),(15,2.24,1.85),(33,1.98,2.56),
                        (38,1.68,3.05),(44,2.5,2.2),(47,4,.28)]
                beam = [(24.5,2.2,.23),(31,2.22,.61),(38,1.76,1.25),
                        (43,2.8,.69),(46,3.9,.13)]
            strip(lens,trim,.04,.65)
            strip([(y,z,h*.89) for y,z,h in lens],glass,.61,.26)
            strip([(y,z,h*1.35) for y,z,h in beam],steel if front else garnet,.9,.13)
            strip(beam,lamp,1.08,.12)
            for i in range(3):
                y = 31+i*3 if front else 16.8+i*2.88
                z = -8.37 if front else 2.12
                strip([(y-.92,z,.74),(y+.92,z,.74)],lamp,1.04,.18)


def badge(m):
    # Two swept facets and a keel form a tiny falcon on the hatch.
    for s in (-1,1):
        m.loft([[(x,s*y,z) for y,z in [(0,-5.85),(5.85,-5.32),(2.15,-6.6),
                                         (.22,-8.25),(0,-7.76)]]
                for x in (-111,-111.93)],bright)
        m.loft([[(x,s*y,z) for y,z in [(0,-6.37),(3.8,-5.94),(.22,-8.25)]]
                for x in (-111.88,-112.05)],alloy)


def floor_pan(m):
    # Recessed battery cover and longitudinal ribs visible during aerials.
    block(m,(-5,0,-33.16),(182,41.5,1.04),trim,1.2,2)
    for x in (-65,0,65):
        block(m,(x,0,-33.68),(47,34,.5),black,2,2)
        for y in (-10,-5,0,5,10):
            block(m,(x,y,-33.95),(40,1.1,.42),trim,.42,2)
    for s in (-1,1):
        block(m,(0,32*s,-32.75),(66,24,1.3),black,2,2)


def outlet():
    m = Mesh()
    # Local zero is the boost origin. The lip sits just outside the diffuser.
    def port(section, mat):
        m.loft([[(x,y+.32*z,z) for y,z in rect(w,h,.88)]
                for x,w,h in section],mat,True)
    port([(3.05,10.45,3.7),(-.28,10.45,3.7),(-.55,9.95,3.32),
          (-.46,9.42,2.94),(3.05,9.42,2.94)],alloy)
    port([(-.48,10.1,3.47),(-.57,9.97,3.34),(-.55,9.8,3.23),(-.4,9.8,3.23)],steel)
    block(m,(.27,0,0),(.62,20,6.65),shadow,.8)
    for z in (-1.35,0,1.35):
        block(m,(-.17,.32*z,z),(.3,18.3,.32),trim,.14)
    return m


def wheel():
    m = Mesh()
    def spin(profile, mat, hollow=True):
        lathe(m, (0,0,0), 1, profile, mat, 72, hollow)

    # Recessed circumferential grooves, two sidewall mouldings and shoulder cuts.
    tread = [(-9,19),(-9,22),(-8.6,23.2),(-7.45,24.45),(-6.5,25)]
    for y in (-4.65,0,4.65):
        tread += [(y-.43,25),(y-.25,24.32),(y+.25,24.32),(y+.43,25)]
    spin(tread+[(6.5,25),(7.45,24.45),(8.6,23.2),(9,22),(9,19)],rubber)
    for r in (19.9,22):
        spin([(8.94,r-.15),(9.08,r),(8.94,r+.15)],black)
    for t in circular(48):
        m.loft([[(r*cos(a),y,r*sin(a)) for a,r in [(t+da-.01,r-.28),(t+da-.01,r+.04),
                                                    (t+da+.01,r+.04),(t+da+.01,r-.28)]]
                for y,r,da in [(5.1,24.96,0),(6.5,24.96,.015),(7.45,24.45,.024),
                               (8.6,23.2,.039),(9,22.3,.05)]],shadow)
    spin([(-9,19.4),(9,19.4),(9.25,18.6),(8.7,17.9),(-9,17.9)],trim)
    spin([(9.15,19.1),(9.37,18.97),(9.34,18.6),(9.17,18.6)],steel)
    spin([(-6,18),(-5,18)],shadow,False)
    spin([(0,14.4),(1.2,14.4),(1.48,14),(1.48,6),(0,6)],alloy)
    spin([(1.46,13.8),(1.53,13.6),(1.53,13.44),(1.46,13.4)],steel)
    for t in circular(20):
        for r,a in [(12.5,t),(11.3,t+.09)]:
            lathe(m,(r*cos(a),1.5,r*sin(a)),1,[(-.07,.39),(.07,.39)],shadow,7)
    for a in circular(5):
        # A twisted graphite vane with a machined silver section and a bevel.
        for mat,lo,hi,y in [(trim,-1,1,7.8),(bright,-.89,-.09,8.94)]:
            rows = []
            for r,offset,w in [(3,.1,1.94),(5,.12,2.45),(8,.16,3.1),(11,.24,3.75),
                               (14,.35,4.35),(16,.43,4.54),(18.3,.49,4.65)]:
                t = a+offset
                rows.append([(r*cos(t)-w*q*sin(t),y+depth-.008*(r-13)**2,r*sin(t)+w*q*cos(t))
                             for q,depth in [(lo,-1.35),(lo,-.21),(lo+.085,0),(hi-.085,.28),
                                             (hi,.1),(hi,-1.35)]])
            m.loft(rows,mat)
        t = a+.69
        hub = (3.4*cos(t),9,3.4*sin(t))
        lathe(m,hub,1,[(-.9,1),(.26,.92),(.42,.79)],black,12)
        lathe(m,hub,1,[(.39,.6),(.57,.51)],alloy,6)
    spin([(3,5),(8.72,4.6),(9.3,3.7)],trim,False)
    spin([(9.2,2.4),(9.42,2.35)],alloy,False)
    spin([(9.4,2.12),(9.51,2),(9.51,1.8),(9.4,1.8)],bright)
    return m


body = Mesh()
hull(body)
canopy(body)
ends(body)
floor_pan(body)
# Give the editable Blender file named, selectable finishes in solid view.
# The game FBX keeps a single draw material with the same data in UV2..5.
finishes = {paint: "Team paint", roof: "Roof", glass: "Glass", bright: "Satin silver",
            alloy: "Alloy", steel: "Steel", rubber: "Tyre", red: "Tail LEDs",
            white: "Head LEDs", garnet: "Tail lens", black: "Black", trim: "Graphite",
            shadow: "Recess"}
for name, part in [("SM_Kestrel",body),("SM_KestrelWheel",wheel()),("SM_KestrelOutlet",outlet())]:
    part.export(name)
    mesh = bpy.data.objects[name].data
    slots = {}
    for face,finish in zip(mesh.polygons,part.data):
        if finish not in slots:
            label = finishes[finish]
            mat = bpy.data.materials.get(label) or bpy.data.materials.new(label)
            r,g,b,mat.roughness,mat.metallic,_,tint = finish
            mat.diffuse_color = (r+.018*tint,g+.22*tint,b+.82*tint,1)
            slots[finish] = len(mesh.materials)
            mesh.materials.append(mat)
        face.material_index = slots[finish]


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
for area in bpy.context.screen.areas:
    if area.type == "VIEW_3D":
        view = area.spaces.active
        view.shading.color_type = "MATERIAL"
        view.shading.studio_light = "paint.sl"
        view.overlay.show_overlays = False
        view.region_3d.view_distance = 3.6
        view.region_3d.view_location = (-.08,0,-.1)
bpy.ops.wm.save_as_mainfile(filepath=str(out / "Kestrel.blend"))

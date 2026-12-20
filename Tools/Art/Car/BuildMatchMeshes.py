"""Blender 5.3, background only. Author in chassis centimetres, +X nose, +Y right."""
from math import sin, cos, pi, sqrt, atan2, radians
from itertools import combinations
from pathlib import Path
import sys
import bpy
import bmesh
from mathutils import Vector

if not bpy.app.background:
    raise RuntimeError("Run via BuildMatchAssets.ps1, not in an open scene")
bpy.ops.wm.read_factory_settings(use_empty=True)
out = Path(sys.argv[sys.argv.index("--") + 1])
out.mkdir(parents=True, exist_ok=True)
TAU = 2 * pi
V = Vector


# Linear reflectance, roughness, metallic, emission, team paint weight.
def surface(rgb, rough=.35, metal=0, glow=0, tint=0):
    return (*rgb, rough, metal, glow, tint)


paint = surface((0, 0, 0), .22, .47, 0, 1)
glass = surface((.009, .017, .031), .115, .49)
black = surface((.006, .008, .012), .39, .16)
trim = surface((.026, .035, .049), .30, .58)
alloy = surface((.12, .15, .19), .25, .79)
steel = surface((.47, .52, .59), .19, .84)
rubber = surface((.014, .016, .019), .74)
white = surface((.8, .91, 1), .16, .15, 5)
red = surface((.65, .006, .003), .23, .12, 3.8)
amber = surface((1, .19, .004), .24, .12, 1.8)


class Mesh:
    def __init__(self):
        self.verts, self.faces, self.data = [], [], []

    def ring(self, points):
        start = len(self.verts)
        self.verts.extend((x / 100, -y / 100, z / 100) for x, y, z in points)
        return list(range(start, len(self.verts)))

    def face(self, ids, mat):
        self.faces.append(ids)
        self.data.append(mat)

    def join(self, a, b, mat, close=True):
        assert len(a) == len(b)
        for i in range(len(a) if close else len(a) - 1):
            j = (i + 1) % len(a)
            self.face([a[i], a[j], b[j], b[i]], mat)

    def loft(self, loops, mat, cycle=False):
        rows = [self.ring(loop) for loop in loops]
        for a, b in zip(rows, rows[1:]):
            self.join(a, b, mat)
        if cycle:
            self.join(rows[-1], rows[0], mat)
        else:
            self.face(rows[0][::-1], mat)
            self.face(rows[-1], mat)

    def export(self, name):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts, [], self.faces)
        mesh.update()
        # UV0 gives each face a non-degenerate tangent basis. UV1 reserved for UE lightmaps.
        # Constant per-face PBR values in UV2..5 allow a single material slot/draw per part.
        layers = [mesh.uv_layers.new(name=f"UV{i}") for i in range(6)]
        for face, data in zip(mesh.polygons, self.data):
            axis = max(range(3), key=lambda k: abs(face.normal[k]))
            for i in face.loop_indices:
                p = mesh.vertices[mesh.loops[i].vertex_index].co
                uv = (p[(axis + 1) % 3], p[(axis + 2) % 3])
                layers[0].data[i].uv = uv
                layers[1].data[i].uv = (uv[0] * .5, uv[1] * .5)
                for k, (u, v) in enumerate((data[0:2], data[2:4], data[4:6], (data[6], 0))):
                    # FBX import reverses V.
                    layers[2 + k].data[i].uv = (u, 1 - v)
        mesh.uv_layers.active_index = 0
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.to_mesh(mesh)
        bm.free()
        for f in mesh.polygons:
            f.use_smooth = True
        mesh.set_sharp_from_angle(angle=radians(39))
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        result = bpy.ops.export_scene.fbx(
            filepath=str(out / (name + ".fbx")), use_selection=True, object_types={"MESH"},
            apply_unit_scale=True, axis_forward="-Y", axis_up="Z", bake_anim=False,
            mesh_smooth_type="EDGE", add_leaf_bones=False, use_triangles=True)
        if result != {"FINISHED"}:
            raise RuntimeError(f"FBX export failed: {name}")
        print(f"Exported {name}, {len(mesh.loop_triangles)} triangles")


def circular(n):
    return [TAU * i / n for i in range(n)]


def lathe(mesh, centre, axis, profile, mat, n=48, hollow=False):
    # Profile points are (axial distance, radius).
    mesh.loft([[V(centre) + V((d, r*cos(t), r*sin(t)) if axis == 0 else
                             (r*cos(t), d, r*sin(t))) for t in circular(n)]
               for d, r in profile], mat, hollow)


def pipe(mesh, path, r, mat, n=8, closed=False):
    loops = []
    points = list(map(V, path))
    normal = (points[1] - points[0]).orthogonal().normalized()
    for i, p in enumerate(points):
        a = points[i-1] if i or closed else p
        b = points[(i+1) % len(points)] if closed or i+1 < len(points) else p
        tangent = (b-a).normalized()
        side = tangent.cross(normal).normalized()
        normal = side.cross(tangent).normalized()
        loops.append([p + r*(cos(t)*normal + sin(t)*side) for t in circular(n)])
    mesh.loft(loops, mat, closed)


def rect(w, h, radius, steps=4):
    radius = min(radius, w*.99, h*.99)
    return [(x*(w-radius)+radius*cos(t), y*(h-radius)+radius*sin(t))
            for j, (x, y) in enumerate([(1, 1), (-1, 1), (-1, -1), (1, -1)])
            for t in [(j+i/steps)*pi/2 for i in range(steps+1)]]


def block(mesh, centre, size, mat, radius=.3, axis=0, turn=0):
    # Rounded extrusion, optional rotation in the visible face.
    w, h = [v/2 for k, v in enumerate(size) if k != axis]
    d = size[axis]/2
    b = min(radius*.45, d*.8, w*.35, h*.35)
    loops = []
    for z, inset in [(-d, b), (-d+b, 0), (d-b, 0), (d, b)]:
        loop = []
        for u, v in rect(w-inset, h-inset, max(.02, radius-inset), 3):
            p = [u*cos(turn)-v*sin(turn), u*sin(turn)+v*cos(turn)]
            p.insert(axis, z)
            loop.append(V(centre)+V(p))
        loops.append(loop)
    mesh.loft(loops, mat)

def ball():
    mesh = Mesh()
    shell = surface((.49, .505, .525), .40, .045)
    seam = surface((.017, .024, .038), .43, .23)
    light = surface((0, 0, 0), .22, .18, 2.8, 1)
    # Dual of the icosahedron. Each normal owns one rounded pentagonal panel.
    phi = (1 + sqrt(5)) / 2
    axes = [V(p).normalized() for a in (-1, 1) for b in (-phi, phi)
            for p in [(0, a, b), (a, b, 0), (b, 0, a)]]
    corners = [[] for _ in axes]
    for tri in combinations(range(12), 3):
        if all(axes[i].dot(axes[j]) > .4 for i, j in combinations(tri, 2)):
            c = sum((axes[i] for i in tri), V()).normalized()
            for i in tri:
                corners[i].append(c)
    for i, normal in enumerate(axes):
        u = normal.orthogonal().normalized()
        v = normal.cross(u)
        pts = sorted(corners[i], key=lambda c: atan2(c.dot(v), c.dot(u)))
        border = []
        for j, a in enumerate(pts):
            b = pts[(j+1) % 5]
            p, q = a.lerp(pts[j-1], .16), a.lerp(b, .16)
            for k in range(7):
                t = k/7
                border.append(p.lerp(a, t).lerp(a.lerp(q, t), t).normalized())
            for k in range(14):
                border.append(q.lerp(b.lerp(a, .16), k/14).normalized())
            if i < next(n for n, face in enumerate(corners) if n != i and a in face and b in face):
                path = [a.lerp(b, .32 + .36*k/16).normalized() for k in range(17)]
                pipe(mesh, [d*135.24 for d in path], 1.55, black)
                pipe(mesh, [d*135.96 for d in path], 1.04, light)
        # Rounded lip runs into the dark, recessed core.
        last = None
        for frac, radius in [(k/16, 137) for k in range(1, 16)] + [
                (.942, 136.96), (.956, 136.71), (.965, 136.15), (.969, 135.20), (.970, 134.0)]:
            row = mesh.ring([normal.lerp(d, frac).normalized()*radius for d in border])
            if last:
                mesh.join(last, row, shell)
            else:
                center = mesh.ring([137*normal])[0]
                for k, point in enumerate(row):
                    mesh.face([center, row[k-1], point], shell)
            last = row
        # A recessed back cap gives the panel a consistent outside normal.
        mesh.face(last[::-1], shell)
    # Continuous dark sphere behind the gaps.
    mesh.loft([[(135.42*cos(lat)*cos(t), 135.42*cos(lat)*sin(t), 135.42*sin(lat))
                for t in circular(112)] for lat in [(j-28)*pi/56 for j in range(1,56)]], seam)
    mesh.export("SM_Orbit")

def wheel(lod=0):
    mesh = Mesh()
    # Lower levels keep every circle exactly round with fewer segments and drop the
    # finest grooves. Automatic reduction pushed the tread up to 2.5 cm out of round.
    keep = (1, .5, .3)[lod]
    # Outboard face at +Y. Left wheels are yawed 180 degrees at runtime.
    def spin(points, mat, n=64, centre=(0, 0), solid=False):
        lathe(mesh, (centre[0], 0, centre[1]), 1, points, mat, max(6, round(n * keep)), not solid)

    tread = [(-8.9, 17), (-9.1, 21), (-8.7, 23), (-7.8, 24.3), (-6.7, 24.93)]
    for y in (-4.2, 0, 4.2):
        tread += [(y-.4, 25), (y-.32, 24.42), (y+.32, 24.42), (y+.4, 25)]
    tread += [(6.7, 24.93), (7.8, 24.3), (8.7, 23), (9.1, 21), (8.9, 17)]
    spin(tread, rubber, 96)
    if lod < 2:
        for r in (18.7, 21.7, 22.2):
            spin([(8.96, r-.16), (9.18, r), (9.0, r+.16)], black)
        for t in circular(56 // (lod + 1)):
            for side in (-1, 1):
                # Inset sipe across the shoulder.
                pipe(mesh, [(r*cos(t+u), side*y, r*sin(t+u)) for y, r, u in [
                    (4.7, 24.88, 0), (6.6, 24.86, .03), (7.76, 24.25, .048), (8.5, 23.3, .054)]], .11, black,
                    5 - 2 * lod)
    spin([(-9, 18.1), (8.96, 18.1), (9.22, 17.7), (9.18, 16.8),
          (8.85, 16.5), (-9, 16.5)], trim)
    spin([(9.1, 17.68), (9.32, 17.65), (9.33, 17.31), (9.08, 17.2)], alloy)
    spin([(-5, 16.6), (-4, 16.6)], black, solid=True)
    spin([(1, 13.95), (2, 14), (2.12, 6), (1, 6)], alloy)
    if lod < 2:
        for r in (9, 10.5, 12.5, 13.8):
            spin([(2, r-.12), (2.16, r), (2, r+.12)], trim)
    block(mesh, (-11.6, 3.1, 0), (4.8, 3.1, 12.1), surface((.97, .175, .007), .31, .19), 1.4, 1)
    # Five split spokes, polished highlights along each leading edge.
    for a in circular(5):
        def polar(x, y, z):
            return (x*cos(a)-z*sin(a), y, x*sin(a)+z*cos(a))
        for side in (-1, 1):
            mesh.loft([[polar(r, y+dy, side*(s+dz)) for dy, dz in rect(1.05, w, .29, 2 - lod // 2)]
                       for r, y, s, w in [(3, 5.85, .85, 1.14), (7, 7.68, 1.3, 1.1),
                                           (13, 8.0, 3.65, .78), (16.9, 7.52, 4.65, .95)]], alloy)
            if lod < 2:
                pipe(mesh, [polar(r, y, side*s) for r, y, s in
                            [(4.6, 7.66, 1.53), (7, 8.74, 1.86), (13, 9.05, 4.0), (16, 8.65, 4.96)]], .115, steel,
                     5 - 2 * lod)
        if lod < 2:
            spin([(7.2, .65), (8.0, .61)], steel, 8, (3.3*cos(a), 3.3*sin(a)), True)
    spin([(1, 5.6), (6.9, 5.1), (7.58, 4.1)], trim, solid=True)
    spin([(7.28, 2.4), (7.9, 2.3)], steel, 32, solid=True)
    spin([(7.9, 2), (8.12, 1.8)], black, 32, solid=True)
    mesh.export("SM_RallyWheel" + (f"_LOD{lod}" if lod else ""))


def outlet():
    mesh = Mesh()
    # Local zero is the plume origin at the lip of the tailpipe.
    lathe(mesh, (0, 0, 0), 0, [(8, 7.5), (-.91, 7.55), (-1.28, 7.28), (-1.38, 6.37),
                              (.18, 5.98), (9, 5.98)], steel, 48, True)
    lathe(mesh, (0, 0, 0), 0, [(6, 6.1), (-1.18, 6.1), (-1.18, 5.75), (6, 5.75)], black, 48, True)
    lathe(mesh, (0, 0, 0), 0, [(-.13, 6.15), (.48, 6.15)], surface((.0008,.001,.002),.88))
    lathe(mesh, (0, 0, 0), 0, [(2, 7.61), (4.1, 7.61), (4.1, 7.43), (2, 7.43)],
          surface((.07, .117, .26), .24, .81), 48, True)
    mesh.export("SM_RallyOutlet")

HUB = 78 * 90.5 / 126


def curve(x, keys):
    for (a, v), (b, w) in zip(keys, keys[1:]):
        if x <= b:
            return v + (w-v) * max(0, (x-a)/(b-a))
    return keys[-1][1]


def width(x):
    return curve(x, [(-87, 52), (-86, 56), (-82, 59), (-75, 61), (-62, 63.6),
                     (-51, 63.8), (-39, 61), (-25, 57.8), (17, 57.3), (37, 60.7),
                     (53, 63.4), (64, 63.1), (76, 61.5), (83, 58), (86, 55), (87, 50)])


def deck(x):
    return curve(x, [(-87, 4), (-86, 6), (-82, 7.4), (-72, 8), (-32, 7.5),
                     (28, 6.6), (44, 5.3), (63, 3.2), (80, 1.0), (85, -.2), (87, -2.3)])


def bottom(x, radius=28.45):
    # Every point swept by a 25 cm tyre including its shoulder lies inside this arch.
    d = abs(abs(x)-HUB)
    return max(-27.5, -32+sqrt(max(0, radius*radius-d*d)))


def coachwork(m):
    # Shoulder, hood ribs, rocker crease, arch barrels and undertray in one continuous hull.
    loops = []
    xs = sorted(set(list(range(-87, 88)) + [s*(HUB+q*d) for s in (-1, 1) for q in (-1, 1)
                                         for d in (27.55, 27.8, 28.18)]))
    for x in xs:
        w, z, low = width(x), deck(x), bottom(x)
        hump = max(0, min(1, (x-29)/13, (87-x)/9))
        # A low bonnet between the two wheel arches.
        outer = max(z-.57, low+5.25)
        half = [(0, z+.26), (24, z+.14), (31, z+.04), (34, z+.37*hump),
                (38, z+1.48*hump), (42, z+.98*hump), (w-6.0, outer),
                (w-3, outer-.75), (w-1.25, outer-1.77), (w-.39, outer-2.85),
                (w, outer-3.85)]
        top = outer-3.85
        for frac, inset in [(.09,.07), (.17,.48), (.25,1.15), (.61,2.1),
                            (.68,2), (.77,.7), (.88,.2), (.97,.75), (1,1.5)]:
            half.append((w-inset, top+(low-top)*frac))
        half += [(26, low), (25, low-.65), (24.5, -28), (0, -28)]
        loops.append([(x, y, h) for y,h in half] + [(x, -y, h) for y,h in reversed(half[1:-1])])
    m.loft(loops, paint)

    for s in (-1, 1):
        for axle in (-HUB, HUB):
            # Layered arch flare with a dark return into the wheel well.
            for mat, shape in [
                    (paint, [(28.5,-2.3),(28.45,.9),(28.78,1.65),(29.45,1.8),
                             (30.4,1.55),(32,.25),(33.15,-1.34),(32,-3.3)]),
                    (trim, [(28.41,-3.4),(28.35,1.46),(28.43,1.81),(29.08,1.81),
                            (29.22,1.33),(29.0,-2.8)]),
                    (black, [(28.11,-23),(28.1,-.4),(28.55,-.4),(28.6,-23)])]:
                rings = []
                for i in range(49):
                    theta = .175+(pi-.35)*i/48
                    ring = []
                    for r, over in shape:
                        x = max(-87.25, min(87.25, axle+r*cos(theta)))
                        # Clipping the very end of a flare must still leave the tyre clear.
                        h = max(-32+r*sin(theta), bottom(x, 27.8))
                        ring.append((x, s*(width(x)+over), h))
                    rings.append(ring)
                m.loft(rings, mat)
        block(m, (0,s*56.1,-26.4), (56,6,5.2), trim, 1.18, 1)
        block(m, (0,s*59.4,-27.65), (56.2,1.35,1.05), alloy, .37, 1)
        # Recessed door pulls and scribed shut lines.
        block(m, (-18,s*57.64,-2.0), (10.4,1.35,2.5), black, 1.2, 1)
        block(m, (-18,s*58.31,-1.63), (9.1,1.24,1.39), alloy, .64, 1)
        for end in (-1,1):
            path = []
            for x, z, inset in [(22.3,-24.3,.14),(24,-20.4,.53),(24.5,-17,1.2),
                                (25,-14,1.79),(25.8,-8,1.73),(26,-3,.5),
                                (26.45,1,-.07),(26.55,3,.6)]:
                x *= end
                path.append((x,s*(width(x)-inset),z))
            pipe(m, path, .18, black, 6)
        # Heat extractors and the bonnet perimeter.
        for j in range(4):
            x = 56+2.35*j
            block(m, (x,s*23,deck(x)+.27), (1.69,13-j*.88,.87), black, .69, 2, s*-.077)
        pipe(m, [(x,s*(33-.045*(x-39)),deck(x)+.22) for x in range(38,85,2)], .16, black, 6)

def cabin(m):
    # The raked glasshouse narrows towards the crown. Each arc carries a painted pillar.
    def point(z, front, side, angle, extra=0):
        t = (z-5)/21
        r = 9-2*t
        cx = (43-26*t) if front > 0 else (-77+14*t)
        cy = 51-9*t
        return (cx+front*((r+extra)*cos(angle)-r),
                side*(cy+(r+extra)*sin(angle)-r), z)

    def ring(z, extra):
        return [point(z, a, b, (k if a*b > 0 else 8-k)*pi/16, extra)
                for a,b in [(1,1),(-1,1),(-1,-1),(1,-1)] for k in range(9)]

    m.loft([ring(z, 0) for z in [4.1, 7, 11, 16, 21, 24.9, 26.1]], glass)
    for z, h, extra, mat in [(6.45, 1.65, .56, black), (7.4, .45, .68, alloy),
                              (25.35, 1.45, .69, black), (26.3, 1.45, .77, paint)]:
        m.loft([ring(z-h/2, extra),ring(z+h/2, extra)], mat)
    for s in (-1, 1):
        for end in (-1, 1):
            start = .26 if end == 1 else .018
            for extra, mat, gap in [(.57,black,.135), (.91, paint, 0)]:
                stack = []
                for z in [5, 7.8, 11, 16, 21, 24.3, 26.6]:
                    angles = [start-gap + (pi/2-start+gap)*i/7 for i in range(8)]
                    foot = (1-((z-5)/22))**4
                    span = (2.35 if end == 1 else 9)+foot*5+gap*13
                    stack.append([point(z,end,s,t,extra) for t in angles] +
                                 [V(point(z,end,s,pi/2,extra))+V((-end*span,0,0)),
                                  V(point(z,end,s,pi/2,-1))+V((-end*span,0,0))] +
                                 [point(z,end,s,t,-1) for t in reversed(angles)])
                m.loft(stack,mat)
        def divider(z):
            t = (z-5)/21
            return V((-23-5*t, s*(51-9*t+.31), z))
        m.loft([[divider(z)+V((u,s*v,0)) for u,v in rect(2.85,.49,.43)] for z in (6.6,25.9)], black)
        for x in (-2.42, 2.42):
            pipe(m,[divider(z)+V((x,s*.49,0)) for z in (7.3,24.8)],.12,trim)
        # Compact wing mirrors, with the stems on the foot of the A pillar.
        pipe(m, [(28,s*49,8),(26,s*54,9.3),(25,s*59,11.4)],1.26,black)
        block(m,(24,s*59.4,12.7),(6.1,11,5.15),trim,2.4)
        block(m,(21,s*59.4,12.7),(.75,9.2,3.8),alloy,1.65)
        block(m,(26.94,s*59.7,12.8),(.74,9.7,.52),white,.24)
    # A shallow crown and low, cantilevered roof spoiler.
    m.loft([ring(26.55,.65),ring(27.5,.6),ring(28.24,-.63), ring(28.93,-3.85)],paint)
    block(m,(-65,0,26.35),(17.2,84.8,3.6),black,5,2)
    block(m,(-66,0,28.17),(17.7,86.6,2.1),paint,5.3,2)
    block(m,(-73.6,0,26.52),(.98,34,.97),red,.42)
    # Black end plates on the spoiler and the two return edges of the side skirts.
    for s in (-1, 1):
        block(m,(-68,s*42.1,26.64),(12.3,1.42,3.54),trim,.55,2)
        pipe(m,[(-26,s*59.4,-26.2),(-21,s*59.9,-25.1),(19,s*59.9,-25.1),
                (25,s*59.4,-23.7)],.43,paint,8)
    # Rear screen defroster and wiper.
    for z in (11,14,17,20,23):
        x = -77+14*(z-5)/21-.08
        pipe(m,[(x,-34,z),(x,34,z)],.066,trim,5)
    pipe(m,[(-74.8,8,9),(-73.3,-4,11.8),(-73.3,-25,11.8)],.48,black)

def fascia(m):
    # Recessed honeycomb, lower splitter and a pair of white diagonal running lights.
    block(m,(87.15,0,-15.86),(5.5,118.5,15.7),paint,5.1)
    block(m,(88.75,0,-18.48),(4.5,82.8,16.9),trim,5.3)
    block(m,(90.97,0,-18.0),(.71,78.4,13.55),black,4.0)
    for row in range(-1,2):
        for k in range(-8,9):
            y = k*4.27+(row%2)*2.12
            if abs(y) > 36: continue
            path = [(91.43,y+2.35*sin(t),-18.0+2.26*cos(t)) for t in circular(6)]
            pipe(m,path,.15,trim,4,True)
    block(m,(87.1,0,-27.19),(9,120.4,2.77),trim,3.8,2)
    block(m,(90.7,0,-27.86),(3.1,70.6,.84),alloy,.34,2)
    block(m,(87.22,0,-5.1),(1.2,69.6,4.55),black,1.87)
    for s in (-1,1):
        block(m,(88.8,s*49.45,-17.8),(3.67,15.95,15.9),black,3.56)
        for z in (-22,-18.4,-14.8):
            block(m,(90.6,s*49.8,z),(2.2,14.55,.94),trim,.42,turn=s*.055)
        block(m,(87,s*42,-5.24),(4.06,29.3,9.3),black,2.34,turn=s*.08)
        block(m,(89.03,s*42,-5.19),(.9,26.5,7.31),glass,1.91,turn=s*.08)
        for y in (37.2,45.85):
            block(m,(89.55,s*y,-5.18),(.86,3.16,6.43),white,.73,turn=-s*.60)
        block(m,(89.4,s*53.91,-4.58),(.85,1.06,4.25),amber,.51,turn=-s*.18)
        for x,r,mat in [(90.33,5.38,black),(91.0,4.15,alloy),(91.21,3.32,glass),(91.32,1.83,white)]:
            lathe(m,(x,s*28,-18.07),0,[(-.95,r),(.12,r),(.51,r*.81)],mat,24)
        block(m,(91.85,s*26,-25.1),(.72,2.2,3.5),trim,.46,turn=-s*.63)
    # Hatch pressing, dark lamp buckets and red vertical light guides.
    block(m,(-87.25,0,-6.8),(2.65,114.6,21.1),paint,4.8)
    block(m,(-88.52,0,-11.65),(1.4,107,14),black,4.5)
    block(m,(-89.5,0,-10.83),(1.4,41.5,12.85),trim,4.0)
    block(m,(-90.22,0,-10.5),(.34,38,10.05),black,3.4)
    block(m,(-90.48,0,-7.18),(.42,33,.77),red,.38)
    for s in (-1,1):
        # The pipe tips sit at X=-89.5. Keep all rear trim behind the bores.
        block(m,(-86.9,s*49,-2.5),(6.37,14.6,19.5),black,3.2)
        block(m,(-90.02,s*49,-2.24),(.64,11.3,16.05),surface((.2,.001,.005),.19,.3),2.6)
        for y in (46.8,51.25):
            block(m,(-90.41,s*y,-1.85),(.69,1.93,13.44),red,.87)
        block(m,(-90.53,s*49,4.25),(.62,6.3,1.29),red,.59)
        block(m,(-87.31,s*50.5,-18.68),(4.1,17.4,6.7),paint,2)
        block(m,(-89.45,s*49,-17.61),(.71,10,1.29),red,.63)
        pipe(m,[(-87.16,s*40,4.6),(-89.19,s*40,1.6),(-89.19,s*40,-3.7)],.21,black,6)
    block(m,(-85.8,0,-23.3),(8,115,8.65),trim,3.1)
    block(m,(-89.72,0,-22.3),(1.54,48,9.8),black,2.7)
    for y in (-20,-10,0,10,20):
        block(m,(-87.62,y,-23.93),(7,1.16,10.13),alloy,1.17,1,turn=.15)
    block(m,(-86,0,-28.64),(6.8,117,1.39),black,2.8,2)
    block(m,(-90.5,0,-2.18),(.65,22.0,1.76),trim,.83)
    for y in (-3.5,0,3.5):
        block(m,(-90.88,y,-2.18),(.24,1.21,1.38),alloy,.26,turn=.41)


def body():
    mesh = Mesh()
    coachwork(mesh)
    cabin(mesh)
    fascia(mesh)
    mesh.export("SM_ModernRally")


if __name__ == "__main__":
    body()
    for level in range(3):
        wheel(level)
    outlet()
    ball()

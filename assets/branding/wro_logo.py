"""World Reborn Online logo and icon. blender -b --factory-startup -P wro_logo.py -- <logo|icon> <out.png> <percent> <samples> <fontdir>"""
import bpy, math, sys
from mathutils import Vector

kind, out, percent, samples, fonts = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
coll = sc.collection


def mat(name, color, metal=0.0, rough=0.5, emit=0.0, noise=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if emit or rough >= 0.9:
        b.inputs["Specular IOR Level"].default_value = 0
    if emit:
        b.inputs["Base Color"].default_value = (0, 0, 0, 1)
        b.inputs["Emission Color"].default_value = (*color, 1)
        b.inputs["Emission Strength"].default_value = emit
    if noise:
        n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 5; n.inputs["Detail"].default_value = 8
        bump = nt.nodes.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = noise; bump.inputs["Distance"].default_value = 0.05
        nt.links.new(n.outputs["Fac"] if "Fac" in n.outputs else n.outputs[0], bump.inputs["Height"])
        nt.links.new(bump.outputs["Normal"], b.inputs["Normal"])
    return m


def ramp_mat(name, y0, y1, stops, emit=0.75):
    """A vertical gradient that glows by itself, over world heights y0..y1."""
    m = mat(name, (0, 0, 0), rough=0.9)
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry"); sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    mr = nt.nodes.new("ShaderNodeMapRange"); cr = nt.nodes.new("ShaderNodeValToRGB")
    mr.inputs["From Min"].default_value = y0; mr.inputs["From Max"].default_value = y1
    e = cr.color_ramp.elements
    while len(e) < len(stops): e.new(0.5)
    for el, (p, c) in zip(e, stops): el.position = p; el.color = (*c, 1)
    nt.links.new(geo.outputs["Position"], sep.inputs[0]); nt.links.new(sep.outputs["Y"], mr.inputs["Value"])
    nt.links.new(mr.outputs[0], cr.inputs[0]); nt.links.new(cr.outputs[0], b.inputs["Emission Color"])
    b.inputs["Emission Strength"].default_value = emit
    return m


def poly(name, pts, z, m):
    me = bpy.data.meshes.new(name); me.from_pydata([(x, y, z) for x, y in pts], [], [list(range(len(pts)))]); me.update()
    o = bpy.data.objects.new(name, me); coll.objects.link(o); me.materials.append(m); return o


GOLD = mat("Gold", (1.0, 0.56, 0.13), 1.0, 0.2)
GOLD_DK = mat("GoldDark", (0.78, 0.36, 0.07), 1.0, 0.3)
IVORY = mat("Ivory", (0.90, 0.70, 0.40), 0.30, 0.38, noise=0.22)
SUN = mat("Sun", (1.0, 0.80, 0.36), emit=0.95)
RAY = mat("Ray", (1.0, 0.80, 0.36), emit=1.0)


def text(body, font, width, y, z, extrude, bevel, spacing=1.0, face=IVORY):
    cu = bpy.data.curves.new(body, "FONT"); cu.body = body; cu.font = bpy.data.fonts.load(f"{fonts}/{font}")
    cu.align_x = "CENTER"; cu.space_character = spacing; cu.resolution_u = 10
    o = bpy.data.objects.new(body, cu); coll.objects.link(o)
    bpy.context.view_layer.update(); cu.size = width / o.dimensions.x
    cu.extrude = extrude; cu.bevel_depth = bevel; cu.bevel_resolution = 2; cu.offset = -bevel * 0.2
    bpy.context.view_layer.update()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(o)
    n = bpy.data.objects.new(body, me); coll.objects.link(n)
    xs = [v.co.x for v in me.vertices]; ys = [v.co.y for v in me.vertices]
    n.location = (-(min(xs) + max(xs)) / 2, y - (min(ys) + max(ys)) / 2, z)
    me.materials.clear(); me.materials.append(GOLD); me.materials.append(face)
    for p in me.polygons:
        p.use_smooth = False
        p.material_index = 1 if p.normal.z > 0.98 else 0
    return n


def ring(cx, cy, r, minor, z, m, flat=0.7):
    bpy.ops.mesh.primitive_torus_add(location=(cx, cy, z), major_radius=r, minor_radius=minor, major_segments=192, minor_segments=20)
    o = bpy.context.object; o.scale.z = flat; o.data.materials.append(m); bpy.ops.object.shade_smooth()


def scene_disc(cx, cy, R, sun_y, sun_r, base):
    """The rising sun over mountains, cut to a circle."""
    N = 160
    sky = ramp_mat("Sky", base - 0.2, cy + R, [(0, (1.0, 0.50, 0.14)), (0.28, (0.72, 0.42, 0.14)), (0.6, (0.05, 0.30, 0.24)), (1, (0.008, 0.075, 0.075))])
    poly("Sky", [(cx + R * math.cos(2 * math.pi * i / N), cy + R * math.sin(2 * math.pi * i / N)) for i in range(N)], -1.2, sky)
    # rays, fading into the sky through transparency
    m = RAY; nt = m.node_tree; b = nt.nodes["Principled BSDF"]; b.inputs["Alpha"].default_value = 0.20
    for k in range(17):
        a = math.pi * (k + 0.5) / 17; w = 0.045; far = []
        for s in (-w, w):
            d = Vector((math.cos(a + s), math.sin(a + s))); p = Vector((0, sun_y - cy))
            t = -p.dot(d) + math.sqrt(max(0, p.dot(d) ** 2 - p.length_squared + (R * 0.985) ** 2)); far.append((cx + p.x + d.x * t, cy + p.y + d.y * t))
        poly("Ray", [(cx, sun_y), *far], -1.15 + k * 0.001, m)
    poly("SunHalo", [(cx + sun_r * 1.28 * math.cos(2 * math.pi * i / 96), sun_y + sun_r * 1.28 * math.sin(2 * math.pi * i / 96)) for i in range(96)], -1.1, mat("Halo", (1.0, 0.62, 0.2), emit=0.9))
    poly("SunDisc", [(cx + sun_r * math.cos(2 * math.pi * i / 96), sun_y + sun_r * math.sin(2 * math.pi * i / 96)) for i in range(96)], -1.05, SUN)
    layers = [
        ([(-1, .30), (-.78, .62), (-.62, .42), (-.44, .78), (-.27, .36), (-.1, .18), (.08, .16), (.26, .40), (.42, .70), (.58, .44), (.76, .66), (1, .3)], (0.10, 0.34, 0.27), (0.42, 0.40, 0.17)),
        ([(-1, .20), (-.86, .40), (-.66, .16), (-.5, .34), (-.3, .06), (0, -.06), (.3, .08), (.52, .36), (.68, .18), (.88, .42), (1, .2)], (0.012, 0.13, 0.11), (0.05, 0.25, 0.18)),
        ([(-1, .02), (-.7, .10), (-.35, -.12), (0, -.24), (.35, -.10), (.72, .12), (1, .02)], (0.004, 0.045, 0.04), (0.012, 0.11, 0.08)),
    ]
    for i, (prof, lo, hi) in enumerate(layers):
        m = ramp_mat(f"Hill{i}", base - 0.3, base + 0.8 * R * 0.6, [(0, lo), (1, hi)], 0.9)
        def h(u):
            for (x0, y0), (x1, y1) in zip(prof, prof[1:]):
                if x0 <= u <= x1: return y0 + (y1 - y0) * (u - x0) / (x1 - x0)
            return 0
        top, bot = [], []
        for k in range(1, 400):
            u = -1 + 2 * k / 400; edge = math.sqrt(1 - u * u) * R
            y = min(cy + edge, base + h(u) * R * 0.62)
            if y <= cy - edge: continue
            top.append((cx + u * R, y)); bot.append((cx + u * R, cy - edge))
        poly(f"Hill{i}", top + bot[::-1], -1.0 + i * 0.05, m)


def spikes(cx, cy, r, count, a0, a1, long, short):
    """Gold sun points around the ring: faceted, long and short in turn."""
    for k in range(count):
        a = math.radians(a0 + (a1 - a0) * k / (count - 1)); L = long if k % 2 == 0 else short; w = 0.13 if k % 2 == 0 else 0.09
        d = Vector((math.cos(a), math.sin(a), 0)); s = Vector((-d.y, d.x, 0)); c = Vector((cx, cy, -0.95))
        v = [c + d * r + s * w, c + d * r - s * w, c + d * (r + L), c + d * (r + L * 0.25) + Vector((0, 0, 0.13)), c + d * (r - 0.05)]
        me = bpy.data.meshes.new("Spike"); me.from_pydata(v, [], [(0, 3, 2), (3, 1, 2), (4, 3, 0), (4, 1, 3)]); me.update()
        o = bpy.data.objects.new("Spike", me); coll.objects.link(o); me.materials.append(GOLD)


if kind == "logo":
    W, H, span = 2048, 1444, 10.24
    cx, cy, R = 0, 0.80, 2.28
    scene_disc(cx, cy, R, 1.80, 0.50, 1.22)
    ring(cx, cy, R + 0.03, 0.12, -0.9, GOLD); ring(cx, cy, R - 0.13, 0.035, -0.88, GOLD_DK)
    spikes(cx, cy, R + 0.10, 15, 8, 172, 0.42, 0.24)
    text("WORLD", "Cinzel-Black.ttf", 6.9, 0.42, 0.25, 0.16, 0.036, 1.07)
    text("REBORN", "Cinzel-Black.ttf", 9.6, -1.25, 0.45, 0.18, 0.040, 1.09)
    text("ONLINE", "Cinzel-Bold.ttf", 4.3, -2.86, 0.2, 0.06, 0.022, 1.45, GOLD)
    for s in (-1, 1):   # a tapering rule with a diamond on each side of ONLINE
        poly("Rule", [(s * 2.75, -2.835), (s * 4.45, -2.86), (s * 2.75, -2.885)][::s], 0.2, GOLD)
        poly("Gem", [(s * 2.60, -2.77), (s * 2.51, -2.86), (s * 2.60, -2.95), (s * 2.69, -2.86)][::s], 0.22, GOLD)
else:
    W = H = 1024; span = 5.3
    scene_disc(0, 0, 2.2, 0.72, 0.55, 0.0)
    ring(0, 0, 2.23, 0.15, -0.9, GOLD); ring(0, 0, 2.03, 0.04, -0.88, GOLD_DK)
    spikes(0, 0, 2.33, 24, 0, 345, 0.27, 0.16)
    text("WR", "Cinzel-Black.ttf", 3.35, -0.62, 0.3, 0.16, 0.045, 1.05)

# light: warm key above left, cool-green rim, and a sky the gold can reflect
def area(loc, size, power, color):
    l = bpy.data.lights.new("A", "AREA"); l.size = size; l.energy = power; l.color = color
    o = bpy.data.objects.new("A", l); o.location = loc; o.rotation_euler = (Vector((0, 0, 0)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler(); coll.objects.link(o)
area((-4, 6, 7), 3, 620, (1, 0.93, 0.8)); area((6, -3, 6), 3, 170, (0.6, 1.0, 0.85)); area((3, 7, 4), 2, 260, (1, 0.85, 0.6))
w = bpy.data.worlds.new("W"); sc.world = w; w.use_nodes = True; nt = w.node_tree
tc = nt.nodes.new("ShaderNodeTexCoord"); sp = nt.nodes.new("ShaderNodeSeparateXYZ"); mr = nt.nodes.new("ShaderNodeMapRange"); cr = nt.nodes.new("ShaderNodeValToRGB")
mr.inputs["From Min"].default_value = -1; e = cr.color_ramp.elements; e.new(0.5); e.new(0.62)
for el, (p, c) in zip(e, [(0, (0.03, 0.02, 0.01)), (0.45, (0.16, 0.08, 0.03)), (0.6, (0.95, 0.75, 0.5)), (1, (0.45, 0.5, 0.5))]): el.position = p; el.color = (*c, 1)
nt.links.new(tc.outputs["Generated"], sp.inputs[0]); nt.links.new(sp.outputs["Y"], mr.inputs["Value"]); nt.links.new(mr.outputs[0], cr.inputs[0])
bg = next(n for n in nt.nodes if n.type == "BACKGROUND"); nt.links.new(cr.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = 0.9

cam = bpy.data.cameras.new("C"); cam.type = "ORTHO"; cam.ortho_scale = span
co = bpy.data.objects.new("C", cam); co.location = (0, 0, 12); coll.objects.link(co); sc.camera = co
r = sc.render; r.engine = "CYCLES"; r.resolution_x = W; r.resolution_y = H; r.resolution_percentage = int(percent); r.film_transparent = True
r.threads_mode = "FIXED"; r.threads = 6
sc.cycles.device = "CPU"; sc.cycles.samples = int(samples); sc.cycles.use_denoising = True; sc.cycles.max_bounces = 5
sc.view_settings.view_transform = "Standard"
r.image_settings.file_format = "PNG"; r.image_settings.color_mode = "RGBA"; r.filepath = out
bpy.ops.render.render(write_still=True)

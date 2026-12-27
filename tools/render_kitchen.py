"""Render original 3D props into Cocos sprite sheets. Run with Blender bpy 4.3."""
from functools import lru_cache
from math import cos, sin, radians, pi
from pathlib import Path

# Keep Blender scratch files in a private directory even on restricted desktops.
import os
import tempfile

scratch = tempfile.mkdtemp(prefix="stove-render-")
os.environ.update(TMP=scratch, TEMP=scratch, TMPDIR=scratch)

import bpy
import bmesh
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[1]
WHITE, INK, GOLD = "fffbe9", "182947", "ffb52d"
STEEL, SILVER = "526781", "b3d1dc"


@lru_cache(None)
def paint(color):
    mat = bpy.data.materials.new(color)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    rgba = [pow(c / 255, 2.2) for c in bytes.fromhex(color)] + [1]
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = .38
    if color in (GOLD, SILVER, STEEL):
        bsdf.inputs["Metallic"].default_value = .45
    return mat


@lru_cache(None)
def mesh(kind, size, bevel, color):
    geo = bpy.data.meshes.new(kind)
    bm = bmesh.new()
    if kind == "ball":
        bmesh.ops.create_uvsphere(bm, u_segments=32, v_segments=18, radius=1)
    elif kind == "drum":
        bmesh.ops.create_cone(bm,
                              cap_ends=True,
                              cap_tris=False,
                              segments=48,
                              radius1=1,
                              radius2=1,
                              depth=2)
    else:
        bmesh.ops.create_cube(bm, size=2)
    bmesh.ops.scale(bm, vec=size, verts=list(bm.verts))
    if bevel:
        bmesh.ops.bevel(bm,
                        geom=list(bm.edges),
                        offset=bevel,
                        segments=4,
                        affect="EDGES")
    for face in bm.faces:
        face.smooth = kind == "ball" or (kind == "drum" and
                                         abs(face.normal.z) < .2)
    bm.to_mesh(geo)
    bm.free()
    geo.materials.append(paint(color))
    return geo


def part(kind, color, pos, size, bevel=0, tilt=0):
    obj = bpy.data.objects.new(kind, mesh(kind, size, bevel, color))
    bpy.context.collection.objects.link(obj)
    obj.matrix_world = origin @ Matrix.Translation(pos) @ Matrix.Rotation(
        radians(tilt), 4, 'Z')
    return obj


def ball(color, x, y, z, a, b, c):
    return part("ball", color, (x, y, z), (a, b, c))


def box(color, x, y, z, a, b, c, edge=.04, angle=0):
    return part("box", color, (x, y, z), (a, b, c), edge, angle)


def disk(color, x, y, z, r, h, edge=.025):
    return part("drum", color, (x, y, z), (r, r, h), edge)


def studio(angle, cell):
    global up
    bpy.ops.wm.read_factory_settings(use_empty=True)
    paint.cache_clear()
    mesh.cache_clear()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 12
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 3
    scene.view_settings.view_transform = "Khronos PBR Neutral"
    scene.render.resolution_x = scene.render.resolution_y = 1024
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.world = bpy.data.worlds.new("Studio")
    scene.world.color = (.48, .54, .70)
    a = radians(angle)
    up = Vector((0, sin(a), cos(a)))
    bpy.ops.object.camera_add(location=(0, -50 * cos(a), 50 * sin(a)),
                              rotation=(pi / 2 - a, 0, 0))
    scene.camera = bpy.context.object
    scene.camera.data.type = 'ORTHO'
    scene.camera.data.ortho_scale = cell * 4
    for pos, power, size, color in [((-13, -16, 25), 9500, 11, (1, .89, .76)),
                                    ((13, 4, 12), 5500, 8, (.75, .89, 1)),
                                    ((1, -19, 5), 1750, 10, (1, .95, .85))]:
        bpy.ops.object.light_add(type='AREA', location=pos)
        light = bpy.context.object
        light.rotation_euler = (-light.location).to_track_quat('-Z',
                                                               'Y').to_euler()
        light.data.energy, light.data.size, light.data.color = power, size, color


def render(filename):
    bpy.context.scene.render.filepath = str(ROOT / "Resources" / filename)
    bpy.ops.render.render(write_still=True)


def chef(team, step):
    coat, trim, scarf, hair, skin = (("087cce", "0c376c", "f93d31", "482335",
                                      "ffbb87"), ("ff601f", "992746", "08bda4",
                                                  "352135", "be6846"))[team]
    for s in (-1, 1):
        ball(INK, s * .32, -.10 + s * step * .32, .21, .29, .4, .20)
        ball(trim, s * .31, s * step * .26, .39, .24, .27, .28)
    ball(coat, 0, 0, .84, .72, .61, .67)
    ball(WHITE, 0, -.14, .91, .58, .54, .57)
    ball(coat, 0, -.57, .66, .46, .14, .28)
    ball(scarf, 0, -.13, 1.25, .69, .62, .22)
    ball(scarf, -.18, -.69, 1.13, .17, .14, .21)
    for s in (-1, 1):
        ball(GOLD, s * .2, -.669, .99, .054, .044, .054)
        ball(WHITE, s * .68, -.04 - s * step * .23, .96, .29, .33, .35)
        ball(trim, s * .73, -.20 - s * step * .28, .83, .245, .25, .20)
        ball(skin, s * .75, -.32 - s * step * .29, .77, .22, .24, .23)
    ball(hair, 0, .10, 1.93, .948, .863, .855)
    ball(skin, 0, -.22, 1.87, .874, .82, .755)
    for s in (-1, 1):
        ball(skin, s * .859, -.134, 1.80, .21, .20, .245)
        ball(hair, s * .755, -.39, 2.08, .16, .233, .32)
        ball("321f30", s * .332, -.986, 1.94, .107, .076, .17)
        ball(WHITE, s * .332 - .023, -1.047, 2.0, .039, .032, .043)
        ball("ff7960", s * .508, -.866, 1.749, .145, .05, .077)
        ball(hair, s * .323, -.919, 2.18, .133, .055, .047)
        ball(hair, s * .6, .47, 1.58, .25, .27, .26)
    ball("ff965e", 0, -1.047, 1.794, .12, .105, .091)
    ball("612231", 0, -.994, 1.618, .119, .044, .084)
    ball("f05457", 0, -1.025, 1.593, .069, .019, .036)
    if team:
        ball(hair, 0, .87, 1.56, .43, .42, .46)
        ball(scarf, 0, .82, 1.84, .36, .35, .16)
    for i in range(3):
        ball(hair, -.46 + i * .26, -.731, 2.36 + abs(i - 1) * .05, .27, .20,
             .19)
    disk(WHITE, 0, 0, 2.56, .927, .235, .09)
    disk(coat, 0, 0, 2.47, .937, .085, .033)
    ball(GOLD, 0, -.94, 2.50, .138, .057, .138)
    ball(WHITE, 0, 0, 2.866, 1.08, .99, .484)
    for i in range(7):
        a = 2 * pi * i / 7
        ball(WHITE, .63 * sin(a), -.61 * cos(a), 2.904 + .08 * cos(a), .52, .48,
             .426 + .07 * cos(a))


def chefs():
    global origin
    cell = 4.05
    studio(22, cell)
    for row in range(4):
        for col in range(4):
            offset = up * ((1.5 - row) * cell - 1.61) + Vector(
                ((col - 1.5) * cell, 0, 0))
            origin = Matrix.Translation(offset) @ Matrix.Rotation(
                pi / 2 * col, 4, 'Z')
            chef(row // 2, row % 2)
    render("chefs.png")


def counter(i):
    # The first ten tiles correspond to StationType. Props sit on the same
    # surface as the dynamic sprites. The last tiles are interchangeable inserts.
    wood, edge, light = "cf7238", "773821", "ffb755"
    if i in (5, 14):
        wood, edge, light = "a72b24", "622233", "d74a32"
    elif i in (3, 6, 8, 12, 13):
        wood, edge, light = "288480", "1b485b", "70c9b6"
    box(edge, 0, 0, -.55, 1.47, 1.15, .58, .08)
    box(wood, 0, 0, -.50, 1.52, 1.19, .49, .085)
    box(edge, 0, 0, -.05, 1.57, 1.21, .16, .07)
    box(light, 0, 0, .093, 1.58, 1.23, .16, .08)
    for side in [-1, 1]:
        ball(GOLD, 1.35 * side, -1.19, -.59, .064, .044, .064)
    if i in (0, 1, 2):
        box(edge, 0, 0, .26, 1.36, 1.04, .045)
        for x in range(-2, 3):
            box("a6532e", x * .495, 0, .31, .238, .93, .04)
        disk("f3c976", 0, 0, .36, .94, .04)
        disk(WHITE, 0, 0, .41, .86, .04)
    elif i == 3:
        for x in (-.48, .48):
            for n in range(3 if x > 0 else 1):
                z = .3 + n * .122
                disk(SILVER, x, -.17 if x < 0 else .12, z, .71, .067)
                disk(WHITE, x, -.17 if x < 0 else .12, z + .07, .71, .056)
                disk("c5e2f2", x, -.17 if x < 0 else .12, z + .123, .58, .012,
                     .006)
                disk(WHITE, x, -.17 if x < 0 else .12, z + .134, .52, .012,
                     .006)
    elif i in (4, 10):
        box("ac5630", 0, 0, .33, 1.26, .91, .10, .09)
        box("ffdf94", 0, 0, .432, 1.26, .91, .085, .077)
        box("9e4c26", -1, 0, .52, .055, .29, .018, .01)
        for n in range(4):
            box("dda054", n * .12 - .56, -.20, .52, .014, .3, .012, .005, -22)
        if i == 4:
            box(STEEL, -.11, .18, .56, .36, .57, .056, .043, 34)
            box(SILVER, -.11, .18, .615, .32, .54, .022, .018, 34)
            box("61212d", .60, -.47, .59, .13, .46, .10, .075, 34)
            ball(GOLD, .65, -.58, .69, .049, .049, .021)
    elif i in (5, 14):
        box(INK, 0, 0, .28, 1.22, 1.05, .10, .085)
        disk("fa5411" if i == 14 else STEEL, 0, 0, .385, 1.03, .06)
        for s in (-1, 1):
            box(STEEL, 1.02 * s, 0, .55, .32, .18, .09)
            box(INK, 1.18 * s, 0, .59, .2, .24, .105, .07)
        disk(STEEL, 0, 0, .508, .9, .125)
        disk(SILVER, 0, 0, .64, .94, .073, .046)
        disk("172030", 0, 0, .701, .83, .033)
        disk("30364e", 0, 0, .734, .64, .012, .009)
        for x in [-1.35, 1.35]:
            disk(GOLD, x, -.83, .3, .119, .059)
    elif i == 7:
        box("812833", 0, 0, .32, 1.34, 1, .084)
        box(INK, 0, 0, .39, 1.16, .945, .07)
        for n in range(-2, 3):
            box(STEEL, n * .405, 0, .47, .186, .87, .043)
        for y in [-.38, .24]:
            for s in [-1, 1]:
                box(WHITE, s * .264, y, .535, .39, .112, .037, .028, -38 * s)
        for s in [-1, 1]:
            disk(GOLD, s * 1.2, .66, .47, .27, .097)
            ball("f33721", s * 1.2, .66, .59, .235, .235, .244)
    elif i == 8:
        box(STEEL, 0, 0, .35, 1.09, .94, .125, .095)
        box(SILVER, 0, 0, .45, 1.15, .95, .091, .087)
        box("142238", 0, 0, .54, .94, .744, .044)
        for x in [-1.32, 1.32]:
            box("f9d132", x, 0, .33, .136, .88, .064)
            for y in [-.59, 0, .59]:
                box(INK, x, y, .404, .14, .128, .026, .01, 24)
    elif i in (6, 12, 13):
        box("236277", 0, 0, .28, 1.24, .97, .051)
        box("b5ebe0", 0, 0, .345, 1.15, .88, .05)
        if i == 6:
            disk("5ca5a1", 0, 0, .4, .77, .03)
            disk("b5ebe0", 0, 0, .43, .68, .03)
            for angle in (0, 90):
                box("268881", 0, 0, .48, .41, .106, .03, .023, angle)
    else:
        for y in [-.92, -.31, .31, .92]:
            box("e79a50", 0, y, .268, 1.41, .30, .038, .022)
        for s in (-1, 1):
            for t in (-1, 1):
                box("fff2b5", s * .88, t * .79, .328, .25, .055, .024, .02)
                box("fff2b5", s * 1.07, t * .60, .328, .055, .2, .024, .02)


def counters():
    global origin
    cell = 3.25
    studio(50, cell)
    for i in range(16):
        origin = Matrix.Translation(up * ((1.5 - i // 4) * cell + .24) +
                                    Vector(((i % 4 - 1.5) * cell, 0, 0)))
        counter(i)
    render("counters.png")


def garnish(i):
    if i < 9:  # rows: cut, cooked, burnt • columns: pork, greens, dough
        stage, food = divmod(i, 3)
        if food == 0:
            top = ("ff665d", "c84618", "462822")[stage]
            fat = ("ffd5b6", "f88b28", "180f1c")[stage]
            for j in range(4):
                x = (j - 1.5) * .58
                y = x * .21
                length = 1.26 if j in (1, 2) else .95
                box(fat, x, y, 0, .273, length, .23, .16, -9)
                box(top, x, y, .14, .244, length - .13, .14, .128, -9)
                for z in [-.4, .05, .5]:
                    box(
                        "ffe0c8"
                        if not stage else "65211b" if stage == 1 else INK,
                        x + z * .15, y + z, .277, .195, .056, .018, .01, 13)
        elif food == 1:
            for j in range(12):
                a = j * 2.4
                col = (("58af26", "b4e945"), ("128541", "6ecb23"),
                       ("292430", "533820"))[stage]
                leaf = ball(col[j % 2],
                            sin(a) * (.95 - j * .055),
                            cos(a) * (.95 - j * .055), .045 * j, .32, .56, .23)
                leaf.rotation_euler.z = a
                if j % 2 == 0:
                    box("dcee84" if stage < 2 else INK,
                        sin(a) * .83,
                        cos(a) * .83, .045 * j + .13, .14, .37, .14, .12,
                        -j * 137)
        elif stage == 0:
            for j in range(7):
                box("ffcd66", (j - 3) * .32,
                    sin(j) * .1, .14, .142, 1.21, .16, .126, 12)
        else:
            for j in range(5):
                for k in range(19):
                    a = k * 2 * pi / 19
                    r = 1.09 - j * .175
                    ball(("ffbe2d" if j %
                          2 else "f98b19") if stage == 1 else "392532",
                         sin(a) * r,
                         cos(a) * r, .12 * j + .05 * sin(4 * a), .205, .205,
                         .15)
        if stage == 1:
            for j in range(4):
                box("36a620" if food != 1 else "f33520", -.5 + j * .36,
                    .42 * sin(j * 3.8), .6, .084, .17, .07, .04, 30 * j)
    elif i in (9, 10):
        disk("ab4e2c", 0, 0, -.5, 1.03, .37)
        disk("ea7c43", 0, 0, -.21, 1.14, .18)
        disk("56302b", 0, 0, -.05, 1.01, .09)
        for j in range(16):
            a = j * 2.4
            r = 1 - .043 * j
            leaf = ball(("86c336", "259341", "39852c")[j % 3],
                        sin(a) * r,
                        cos(a) * r, .05 * j, .34, .62, .21)
            leaf.rotation_euler.z = -a
        for j in range(4):
            a = j * pi / 2
            ball("ff6698" if i == 9 else "ff8a24",
                 sin(a) * .63,
                 cos(a) * .63, .63, .245, .25, .22)
    elif i == 11:
        box("79594d", 0, 0, 0, 1.39, 1.22, .055)
        box(STEEL, 0, 0, .05, 1.31, 1.15, .043)
        for j in range(6):
            box(INK, 0, (j - 2.5) * .346, .10, 1.08, .102, .019, .01)
    elif i == 12:
        disk(INK, 0, 0, 0, 1.31, .12)
        disk(SILVER, 0, 0, .14, 1.26, .13)
        disk(WHITE, 0, 0, .25, 1.14, .10)
        for j in range(7):
            ball("56ad28" if j % 2 else "208340",
                 sin(j) * .53,
                 cos(j) * .53, .45, .34, .44, .24)


def ingredients():
    global origin
    cell = 3.55
    studio(53, cell)
    for i in range(13):
        origin = Matrix.Translation(up * ((1.5 - i // 4) * cell - .14) +
                                    Vector(((i % 4 - 1.5) * cell, 0, 0)))
        garnish(i)
    render("ingredients.png")


if __name__ == "__main__":
    chefs()
    counters()
    ingredients()

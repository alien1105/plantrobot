"""
PlantPet 車殼 v5（方案 A＋殼包住盆栽）— Blender 4.x / 5.x 參數化腳本

產生兩個物件、兩個 STL：
  PlantPet_Shell_v5  → plantpet_shell_v5.stl   車殼（含集水盤底、中心軸、螺旋盤座、包住盆栽的上殼、遮光筒座）
  PlantPet_Cover_v5  → plantpet_cover_v5.stl   夾盤蓋板（取代 C-03，改用 3 顆 M2 鎖中心軸）
不用改的零件：C-02 螺旋盤、C-04 爪 ×3、P-06b 遮光筒。C-01 底盤不再需要。

高度（殼內 z，0 = 殼底 = 離地 16）：
  0–8 車底板（塞在殼內）｜8–74 控制艙（淨高 66）｜74 集水盤底面
  78 集水盤面（中心；往車頭斜 2.5°）｜85 螺旋盤座｜85–92 螺旋盤｜92–98 蓋板
  98–158 盆（高 60）｜160 殼口（比盆口高 2）＝ 離地 176
遮光筒座在殼口，走線沿殼外 4 條肋裡的線槽往下，從集水盤下方進控制艙（線不經過盆區與濕區）。
組裝（全部由上往下放）：螺旋盤 → 爪 ×3 → 蓋板 → M2 ×3 鎖進中心軸。
座標：+X = 車頭。單位 mm。STL 存在 .blend 同資料夾；未存檔則存到家目錄。
"""

import bpy
import bmesh
import math
import os
from mathutils import Vector, Matrix, Euler

# ======================= 參數（mm） =======================
OD = 100.0
WALL = 3.0
SEG = 128

BASE_T = 8.0                    # 車底板厚
BAY_H = 66.0                    # 控制艙淨高
FLOOR_UNDER = BASE_T + BAY_H    # 74：集水盤底面
FLOOR_TOP = FLOOR_UNDER + 4.0   # 78：集水盤面（中心）
FLOOR_SLOPE = 2.5               # 往車頭（+X）下斜角度
SEAT_Z = 85.0                   # 螺旋盤底面
SCROLL_T = 7.0
COVER_T = 6.0
SCROLL_Z1 = SEAT_Z + SCROLL_T   # 92：螺旋盤頂 = 中心軸頂 = 蓋板底
H = SCROLL_Z1 + COVER_T         # 98：蓋板頂（盆底）
POT_H = 60.0                    # 盆高
RIM_ABOVE_POT = 2.0             # 殼口比盆口高
TOP = H + POT_H + RIM_ABOVE_POT # 160：殼口

SCROLL_OD = 96.22               # C-02 實測
SCROLL_GAP = 0.3                # 螺旋盤外緣單邊間隙
HUB_OD = 39.6                   # 中心軸（C-02 內孔 φ40）
HUB_ID = 32.0
SHOULDER_OD = 46.0              # 中心軸底部台肩：托住螺旋盤內緣
HUB_SCREW_R = 18.2              # 蓋板 M2 ×3（避開爪槽）
HUB_SCREW_ANG = [60, 180, 300]
HUB_PILOT_D = 1.8
HUB_PILOT_DEPTH = 9.0
NOTCH_ANG = [0, 40, -40]        # 中心軸底部排水缺口（朝車頭）
NOTCH_W = 8.0
NOTCH_H = 4.0

CABLE_POS = (-9.0, 0.0)         # 土壤感測線煙囪（在中心軸內，偏車尾）
CABLE_ID = 8.0
CABLE_OD = 12.0
CABLE_TOP = SEAT_Z + 1.0        # 煙囪頂高於水面；穿線後用矽利康／防水接頭封口

SPOUT_Z = None                  # 排水嘴中心高（None = 自動對齊集水盤最低點）
SPOUT_OD = 7.0                  # 套 φ6 內徑矽膠管
SPOUT_ID = 4.0
SPOUT_OUT = 10.0                # 外突長度

WINDOW_ANG = [90, -90]          # 撥螺旋盤的窗口（左右各一）
WINDOW_W = 30.0

BASE_HOLE_D = 3.4
BASE_HOLE_ANG = [45, 135, 225, 315]

WHEEL_SLOT = True
WHEEL_SLOT_W = 47.0
WHEEL_SLOT_TOP = 30.0

# 遮光筒安裝座（P-06b）
LDR_ANG = [45, 135, 225, 315]
PAD_TILT = 45.0
PAD_W = 32.0
PAD_LEN = 27.0
CAP_AXIS_S = 8.0
CAP_HOLE_S = 9.0
CAP_HOLE_T = 11.5
CAP_HOLE_D = 1.8
CAP_HOLE_DEPTH = 8.0
WIRE_S = 22.0
WIRE_D = 5.0                    # 走線孔：斜面 → 肋內垂直線槽 → 控制艙
RIB_W = 10.0                    # 殼外走線肋寬（切線方向）
RIB_R = 59.0                    # 肋外緣半徑
DUCT_R = 54.5                   # 線槽中心半徑
DUCT_ENTRY_Z = 63.5             # 線槽轉進控制艙的高度（集水盤底面 74 以下）

# 蓋板（取代 C-03）
COVER_OD = SCROLL_OD + 2 * SCROLL_GAP - 0.4
COVER_ID = HUB_ID
SLOT_W = 7.8
SLOT_ANG = [0, 120, 240]
COVER_HOLE_D = 2.2
CBORE_D = 4.2
CBORE_DEPTH = 2.0

EXPORT_STL = True
# ==========================================================

R_OUT = OD / 2
R_IN = R_OUT - WALL
R_SCROLL = SCROLL_OD / 2 + SCROLL_GAP
TAN = math.tan(math.radians(FLOOR_SLOPE))


def floor_z(x):
    return FLOOR_TOP - x * TAN


def setup_scene():
    if bpy.context.object and bpy.context.object.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')
    us = bpy.context.scene.unit_settings
    us.system = 'METRIC'
    us.scale_length = 0.001
    us.length_unit = 'MILLIMETERS'


def fresh_collection(name):
    old = bpy.data.collections.get(name)
    if old:
        for o in list(old.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(old)
    coll = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(coll)
    return coll


def activate(coll):
    def find(lc):
        if lc.collection == coll:
            return lc
        for c in lc.children:
            r = find(c)
            if r:
                return r
        return None
    bpy.context.view_layer.active_layer_collection = find(
        bpy.context.view_layer.layer_collection)


def make_active(o):
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active = o


def apply_mods(o):
    make_active(o)
    for m in list(o.modifiers):
        bpy.ops.object.modifier_apply(modifier=m.name)


def boolean(target, tool, op):
    m = target.modifiers.new("bool", 'BOOLEAN')
    m.operation = op
    m.object = tool
    m.solver = 'EXACT'
    m.use_hole_tolerant = True
    apply_mods(target)
    bpy.data.objects.remove(tool, do_unlink=True)


def cyl(name, r, z0, z1, xy=(0, 0), n=SEG):
    bpy.ops.mesh.primitive_cylinder_add(vertices=n, radius=r, depth=z1 - z0,
                                        location=(xy[0], xy[1], (z0 + z1) / 2))
    o = bpy.context.active_object
    o.name = name
    return o


def tube(name, r_out, r_in, z0, z1, xy=(0, 0), n=SEG):
    o = cyl(name, r_out, z0, z1, xy, n)
    boolean(o, cyl(name + "_in", r_in, z0 - 0.5, z1 + 0.5, xy, n), 'DIFFERENCE')
    return o


def cyl_between(name, r, p0, p1, n=32):
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    rot = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_euler()
    bpy.ops.mesh.primitive_cylinder_add(vertices=n, radius=r, depth=d.length,
                                        location=(p0 + p1) / 2, rotation=rot)
    o = bpy.context.active_object
    o.name = name
    return o


def box(name, size, loc, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc, rotation=rot)
    o = bpy.context.active_object
    o.name = name
    o.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return o


def radial_box(name, ang, r0, r1, w, z0, z1):
    """沿方位角 ang 的徑向長方塊：半徑 r0→r1、寬 w、高 z0→z1。"""
    a = math.radians(ang)
    rm = (r0 + r1) / 2
    return box(name, (r1 - r0, w, z1 - z0),
               (rm * math.cos(a), rm * math.sin(a), (z0 + z1) / 2), (0, 0, a))


def prism(name, profile, width, ang_deg):
    a = math.radians(ang_deg)
    radial = Vector((math.cos(a), math.sin(a), 0))
    tang = Vector((-math.sin(a), math.cos(a), 0))
    verts = []
    for side in (-width / 2, width / 2):
        for r, z in profile:
            verts.append(radial * r + tang * side + Vector((0, 0, z)))
    n = len(profile)
    faces = [list(range(n))[::-1], list(range(n, 2 * n))]
    for i in range(n):
        j = (i + 1) % n
        faces.append([i, j, n + j, n + i])
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], faces)
    me.update()
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.view_layer.active_layer_collection.collection.objects.link(o)
    return o


def pad_frame(ang_deg):
    a = math.radians(ang_deg)
    t = math.radians(PAD_TILT)
    radial = Vector((math.cos(a), math.sin(a), 0))
    tang = Vector((-math.sin(a), math.cos(a), 0))
    up = Vector((0, 0, 1))
    en = radial * math.sin(t) + up * math.cos(t)
    es = radial * math.cos(t) - up * math.sin(t)
    A = radial * (R_OUT + 0.5) + up * TOP
    return A, es, tang, en, radial


def pad_profile():
    t = math.radians(PAD_TILT)
    r0, z0 = R_OUT + 0.5, TOP
    r1 = r0 + PAD_LEN * math.cos(t)
    z1 = z0 - PAD_LEN * math.sin(t)
    rw = R_IN + 0.5
    z2 = z1 - (r1 - rw)
    return [(rw, z0), (r0, z0), (r1, z1), (rw, z2)]


def rib_profile():
    """殼外走線肋截面 (r, z)：上端埋進遮光筒座，下端 45° 收回殼壁（直立列印免支撐）。"""
    t = math.radians(PAD_TILT)
    r1 = R_OUT + 0.5 + PAD_LEN * math.cos(t)
    z1 = TOP - PAD_LEN * math.sin(t)
    z_top = z1 - (r1 - RIB_R) + 3.0          # 伸進遮光筒座底面 3 mm
    rw = R_IN + 0.5
    zb = DUCT_ENTRY_Z - 3.5
    return [(rw, z_top), (RIB_R, z_top), (RIB_R, zb), (rw, zb - (RIB_R - rw))]


def cleanup(o):
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.001)
    bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary], sides=0)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(o.data)
    bm.free()
    o.data.transform(Matrix.Translation(o.location))
    o.location = (0, 0, 0)


def material(o, name, rgba):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    o.data.materials.clear()
    o.data.materials.append(mat)


def build_shell():
    spout_z = SPOUT_Z if SPOUT_Z is not None else floor_z(R_IN) + SPOUT_ID / 2

    # 1) 實心外筒 + 遮光筒座 + 排水嘴外管
    shell = cyl("PlantPet_Shell_v5", R_OUT, 0, TOP)
    for ang in LDR_ANG:
        boolean(shell, prism("pad", pad_profile(), PAD_W, ang), 'UNION')
        boolean(shell, prism("rib", rib_profile(), RIB_W, ang), 'UNION')
    boolean(shell, cyl_between("spout", SPOUT_OD / 2, (R_IN - 2, 0, spout_z),
                               (R_OUT + SPOUT_OUT, 0, spout_z), n=32), 'UNION')

    # 2) 挖空：控制艙＋集水盤區（φ94），螺旋盤＋蓋板區（φ96.8）
    boolean(shell, cyl("cav_low", R_IN, -1, SEAT_Z), 'DIFFERENCE')
    boolean(shell, cyl("cav_up", R_SCROLL, SEAT_Z, TOP + 1), 'DIFFERENCE')

    # 3) 集水盤底：上表面往車頭斜 2.5°
    fl = cyl("floor", R_IN + 0.3, FLOOR_UNDER, FLOOR_TOP + 6)
    t = math.radians(FLOOR_SLOPE)
    n = Vector((math.sin(t), 0, math.cos(t)))
    cut = box("floor_cut", (200, 200, 40), Vector((0, 0, FLOOR_TOP)) + n * 20, (0, t, 0))
    boolean(fl, cut, 'DIFFERENCE')
    boolean(shell, fl, 'UNION')

    # 4) 中心軸 + 台肩（托螺旋盤內緣）
    hub = tube("hub", HUB_OD / 2, HUB_ID / 2, FLOOR_UNDER + 1, SCROLL_Z1)
    boolean(hub, tube("shoulder", SHOULDER_OD / 2, HUB_OD / 2 - 0.5, FLOOR_UNDER + 1, SEAT_Z),
            'UNION')
    boolean(shell, hub, 'UNION')
    # 中心軸底部排水缺口（中心落下的水往車頭流）
    for ang in NOTCH_ANG:
        a = math.radians(ang)
        zf = floor_z(19.0 * math.cos(a)) - 0.1
        boolean(shell, radial_box("notch", ang, HUB_ID / 2 - 2, SHOULDER_OD / 2 + 1,
                                  NOTCH_W, zf, zf + NOTCH_H), 'DIFFERENCE')
    # 蓋板 M2 導孔
    for ang in HUB_SCREW_ANG:
        a = math.radians(ang)
        xy = (HUB_SCREW_R * math.cos(a), HUB_SCREW_R * math.sin(a))
        boolean(shell, cyl("hub_pilot", HUB_PILOT_D / 2, SCROLL_Z1 - HUB_PILOT_DEPTH,
                           SCROLL_Z1 + 1, xy, n=24), 'DIFFERENCE')

    # 5) 土壤感測線煙囪（穿過集水盤底，管口高於水面）
    boolean(shell, tube("chimney", CABLE_OD / 2, CABLE_ID / 2 - 0.5, FLOOR_UNDER + 1,
                        CABLE_TOP, CABLE_POS, n=48), 'UNION')
    boolean(shell, cyl("chimney_bore", CABLE_ID / 2, FLOOR_UNDER - 1, CABLE_TOP + 1,
                       CABLE_POS, n=48), 'DIFFERENCE')

    # 6) 排水嘴內孔（孔底貼齊集水盤最低點）
    boolean(shell, cyl_between("spout_bore", SPOUT_ID / 2, (R_IN - 3, 0, spout_z),
                               (R_OUT + SPOUT_OUT + 1, 0, spout_z), n=32), 'DIFFERENCE')

    # 7) 撥螺旋盤的窗口
    for ang in WINDOW_ANG:
        boolean(shell, radial_box("window", ang, R_IN, R_OUT + 2, WINDOW_W,
                                  SEAT_Z + 0.5, SCROLL_Z1 - 0.5), 'DIFFERENCE')

    # 8) 遮光筒：M2 自攻孔 ×2；走線：斜面 → 肋內垂直線槽 → 控制艙
    for ang in LDR_ANG:
        A, es, et, en, radial = pad_frame(ang)
        for side in (-1, 1):
            p = A + es * CAP_HOLE_S + et * (side * CAP_HOLE_T)
            boolean(shell, cyl_between("m2", CAP_HOLE_D / 2, p + en * 1.0,
                                       p - en * CAP_HOLE_DEPTH, n=24), 'DIFFERENCE')
        pw = A + es * WIRE_S
        r_pw = pw.dot(radial)
        L = (r_pw - (DUCT_R - 1.0)) / math.sin(math.radians(PAD_TILT))
        p_end = pw - en * L
        # 斜孔＋垂直線槽＋方形橫槽先合成一個刀具，再一次挖掉（多段重疊的布林容易失敗）
        cutter = cyl_between("wire", WIRE_D / 2, pw + en * 2, p_end, n=32)
        top = radial * DUCT_R + Vector((0, 0, p_end.z + WIRE_D))
        bot = radial * DUCT_R + Vector((0, 0, DUCT_ENTRY_Z))
        boolean(cutter, cyl_between("duct", WIRE_D / 2 + 0.3, top, bot, n=40), 'UNION')
        boolean(cutter, radial_box("duct_in", ang, R_IN - 3, DUCT_R + 3.0, WIRE_D + 1,
                                   DUCT_ENTRY_Z - (WIRE_D + 1) / 2,
                                   DUCT_ENTRY_Z + (WIRE_D + 1) / 2), 'UNION')
        boolean(shell, cutter, 'DIFFERENCE')

    # 9) 車底板固定孔、驅動輪開槽
    for ang in BASE_HOLE_ANG:
        a = math.radians(ang)
        d = Vector((math.cos(a), math.sin(a), 0))
        z = Vector((0, 0, BASE_T / 2))
        boolean(shell, cyl_between("base_m3", BASE_HOLE_D / 2, d * (R_IN - 2) + z,
                                   d * (R_OUT + 2) + z, n=24), 'DIFFERENCE')
    if WHEEL_SLOT:
        for sy in (1, -1):
            boolean(shell, box("wheel", (WHEEL_SLOT_W, 20, WHEEL_SLOT_TOP + 1),
                               (0, sy * R_OUT, (WHEEL_SLOT_TOP - 1) / 2)), 'DIFFERENCE')

    cleanup(shell)
    material(shell, "PlantPet_Green", (0.35, 0.65, 0.35, 1.0))
    return shell


def build_cover():
    cov = tube("PlantPet_Cover_v5", COVER_OD / 2, COVER_ID / 2, SCROLL_Z1, H)
    for ang in SLOT_ANG:
        boolean(cov, radial_box("slot", ang, COVER_ID / 2 - 1, COVER_OD / 2 + 2, SLOT_W,
                                SCROLL_Z1 - 1, H + 1), 'DIFFERENCE')
    for ang in HUB_SCREW_ANG:
        a = math.radians(ang)
        xy = (HUB_SCREW_R * math.cos(a), HUB_SCREW_R * math.sin(a))
        boolean(cov, cyl("hole", COVER_HOLE_D / 2, SCROLL_Z1 - 1, H + 1, xy, n=24), 'DIFFERENCE')
        boolean(cov, cyl("cbore", CBORE_D / 2, H - CBORE_DEPTH, H + 1, xy, n=32), 'DIFFERENCE')
    cleanup(cov)
    material(cov, "PlantPet_Cover", (0.85, 0.75, 0.45, 1.0))
    return cov


def build_refs():
    """參考線框（不匯出）：螺旋盤、盆 φ64×60、遮光筒軸線。"""
    o = tube("ref_scroll_C-02", SCROLL_OD / 2, 20.0, SEAT_Z, SCROLL_Z1, n=64)
    o.display_type = 'WIRE'
    o.hide_render = True
    bpy.ops.mesh.primitive_cone_add(vertices=48, radius1=25.0, radius2=32.0, depth=POT_H,
                                    location=(0, 0, H + POT_H / 2))
    o = bpy.context.active_object
    o.name = "ref_pot_64"
    o.display_type = 'WIRE'
    o.hide_render = True
    for ang in LDR_ANG:
        A, es, et, en, radial = pad_frame(ang)
        p = A + es * CAP_AXIS_S
        o = cyl_between("ref_ldr_axis", 4.0, p, p + en * 25, n=24)
        o.display_type = 'WIRE'
        o.hide_render = True


def export_stl(obj, fname):
    folder = bpy.path.abspath("//") if bpy.data.filepath else os.path.expanduser("~")
    path = os.path.join(folder, fname)
    make_active(obj)
    try:
        bpy.ops.wm.stl_export(filepath=path, export_selected_objects=True)
    except (AttributeError, RuntimeError):
        bpy.ops.export_mesh.stl(filepath=path, use_selection=True)
    print("STL 已匯出：", path)


def main():
    setup_scene()
    cube = bpy.data.objects.get("Cube")
    if cube and cube.type == 'MESH' and len(cube.data.vertices) == 8:
        bpy.data.objects.remove(cube, do_unlink=True)
    for c in list(bpy.data.collections):          # 清掉舊版本
        if c.name.startswith("PlantPet_"):
            for o in list(c.objects):
                bpy.data.objects.remove(o, do_unlink=True)
            bpy.data.collections.remove(c)
    coll = fresh_collection("PlantPet_Shell_v5")
    ref = fresh_collection("PlantPet_Ref_v5")
    activate(coll)
    shell = build_shell()
    cover = build_cover()
    activate(ref)
    build_refs()
    if EXPORT_STL:
        export_stl(shell, "plantpet_shell_v5.stl")
        export_stl(cover, "plantpet_cover_v5.stl")
    make_active(shell)
    print("PlantPet v5 完成：殼 φ%.0f × %.0f mm" % (OD, TOP))


main()

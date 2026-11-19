# -*- coding: utf-8 -*-
"""
PlantPet 三爪同動夾盤 — Blender 參數化建模腳本
================================================
用法：Blender 開啟 → 上方 Scripting 分頁 → 新增 → 貼上 → 執行腳本
      （或命令列：blender --background --python plantpet_chuck.py）

1 Blender 單位 = 1 mm。匯出的 STL 數字就是 mm，切片軟體直接吃。
改上面的 P 字典就能改尺寸，整組零件會一起跟著變。

測試環境：Blender 3.6 / 4.x。語法檢查過，但尚未實機執行，
若某一步報錯，多半是 Blender 版本的 API 差異，錯誤訊息會指到該行。
"""

import bpy, bmesh, math, os
from mathutils import Vector

# ======================== 參數 ========================
P = dict(
    # 螺旋
    r_start      = 25.0,   # 螺旋起點半徑（＝最小夾持半徑）
    stroke       = 15.0,   # 徑向行程 → 夾持範圍 φ50–80
    lead         = 20.0,   # 導程 mm/轉
    groove_w     = 4.0,    # 螺旋槽寬
    groove_d     = 3.0,    # 螺旋槽深
    # 盤
    scroll_od    = 96.0,   # 螺旋盤外徑（外緣凸出外殼開窗）
    scroll_bore  = 40.0,   # 螺旋盤內孔
    scroll_t     = 7.0,    # 螺旋盤厚
    plate_od     = 94.0,   # 底盤／蓋板外徑
    base_t       = 8.0,    # 底盤厚
    cover_t      = 6.0,    # 蓋板厚
    boss_od      = 39.6,   # 底盤凸台外徑（給螺旋盤內孔套上去定心）
    boss_h       = 7.0,
    water_hole   = 32.0,   # 底盤中央排水孔
    # 蓋板長槽
    slot_w       = 7.8,
    slot_r0      = 20.0,
    slot_r1      = 45.0,
    screw_r      = 43.0,   # 螺絲孔分佈半徑
    screw_clear  = 3.4,    # 蓋板過孔
    screw_tap    = 2.6,    # 底盤自攻孔
    # 爪
    jaw_w        = 7.5,    # 切線方向寬
    jaw_len      = 14.0,   # 徑向長
    jaw_guide_t  = 6.0,    # 導軌厚（卡在蓋板槽裡）
    jaw_grip_h   = 25.0,   # 夾持面高
    jaw_grip_t   = 6.0,    # 夾持面厚
    jaw_draft    = 5.0,    # 夾持面錐度（度）
    pin_d        = 3.6,
    pin_h        = 2.5,
    # 其他
    seg          = 128,    # 圓的分段數
    knurl        = True,   # 螺旋盤外緣滾花
    knurl_n      = 72,
    spacing      = 120.0,  # 零件擺放間距
)
EXPORT_DIR = r"C:\Users\allen\Desktop\plant_bot_3dp"   # 自動匯出 STL

# ======================== 工具 ========================
def clean_scene():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    for blk in (bpy.data.meshes, bpy.data.objects):
        for d in list(blk):
            if d.users == 0:
                blk.remove(d)

def activate(ob):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob

def cyl(d, h, z=0.0, loc=(0, 0), seg=None, name="cyl"):
    """以 z 為底面建立圓柱"""
    bpy.ops.mesh.primitive_cylinder_add(
        vertices=seg or P["seg"], radius=d / 2.0, depth=h,
        location=(loc[0], loc[1], z + h / 2.0))
    ob = bpy.context.active_object
    ob.name = name
    return ob

def box(sx, sy, sz, loc=(0, 0, 0), rot_z=0.0, name="box"):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
    ob = bpy.context.active_object
    ob.name = name
    ob.scale = (sx, sy, sz)
    ob.rotation_euler = (0, 0, rot_z)
    activate(ob)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    return ob

LOG = []

def boolean(target, cutter, op='DIFFERENCE', tag=""):
    before = len(target.data.vertices)
    activate(target)
    m = target.modifiers.new(name="bool", type='BOOLEAN')
    m.operation = op
    m.object = cutter
    try:
        m.solver = 'EXACT'
        m.use_self = True            # 保險：運算元萬一自交也不會整個爆掉
        m.use_hole_tolerant = True
    except Exception:
        pass
    bpy.ops.object.modifier_apply(modifier=m.name)
    bpy.data.objects.remove(cutter, do_unlink=True)
    after = len(target.data.vertices)
    line = "  %-22s %-14s %5d -> %5d" % (target.name, op + (":" + tag if tag else ""), before, after)
    LOG.append(line)
    print(line)
    if after < 8:
        print("  !! 這一步把網格清空了:", target.name, op, tag)
    return target

def recalc_normals(ob):
    activate(ob)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode='OBJECT')
    return ob

def join(objs, name="joined"):
    activate(objs[0])
    for o in objs[1:]:
        o.select_set(True)
    bpy.ops.object.join()
    ob = bpy.context.active_object
    ob.name = name
    return ob

# ======================== 螺旋 ========================
def spiral_params():
    k = P["lead"] / (2 * math.pi)             # r = r0 + k·θ
    turns = P["stroke"] / P["lead"]
    return k, turns * 2 * math.pi

def spiral_cutter(phase, z_bottom, height, steps=160):
    """單一流形實體的螺旋槽刀具。
    注意：絕對不要用「一串重疊方塊 join 起來」當刀具——那是自交實體，
    EXACT 解算器預設 use_self=False，結果未定義，常常把目標整個清空。"""
    k, th_max = spiral_params()
    hw = P["groove_w"] / 2.0
    z0, z1 = z_bottom, z_bottom + height
    N = steps
    vs = []
    for z in (z0, z1):
        for side in (+1.0, -1.0):
            for i in range(N + 1):
                t = th_max * i / N
                r = P["r_start"] + k * t + side * hw
                a = t + phase
                vs.append((r * math.cos(a), r * math.sin(a), z))
    M = N + 1
    OB, NB, OT, NT = 0, M, 2 * M, 3 * M
    fs = []
    for i in range(N):
        fs.append((OB + i, OB + i + 1, NB + i + 1, NB + i))   # 底
        fs.append((OT + i, NT + i, NT + i + 1, OT + i + 1))   # 頂
        fs.append((OB + i, OT + i, OT + i + 1, OB + i + 1))   # 外壁
        fs.append((NB + i, NB + i + 1, NT + i + 1, NT + i))   # 內壁
    fs.append((OB, NB, NT, OT))                               # 起點封蓋
    fs.append((OB + N, OT + N, NT + N, NB + N))               # 終點封蓋
    me = bpy.data.meshes.new("spiral_cutter")
    me.from_pydata(vs, [], fs)
    me.update()
    ob = bpy.data.objects.new("spiral_cutter", me)
    bpy.context.collection.objects.link(ob)
    recalc_normals(ob)
    return ob

# ======================== 零件 ========================
def make_scroll_plate():
    t = P["scroll_t"]
    ob = cyl(P["scroll_od"], t, name="C-02_scroll-plate")
    boolean(ob, cyl(P["scroll_bore"], t * 3, z=-t, name="bore"), tag="bore")
    for i in range(3):
        boolean(ob, spiral_cutter(i * 2 * math.pi / 3,
                                  t - P["groove_d"], P["groove_d"] + 1.0), tag="groove%d" % i)
    if P["knurl"]:
        rr = P["scroll_od"] / 2.0 - 0.4
        ribs = [box(1.0, 1.6, t, loc=(rr * math.cos(2 * math.pi * i / P["knurl_n"]),
                                      rr * math.sin(2 * math.pi * i / P["knurl_n"]), t / 2),
                    rot_z=2 * math.pi * i / P["knurl_n"], name="rib")
                for i in range(P["knurl_n"])]
        boolean(ob, join(ribs, "knurl"), op='UNION')
    return ob

def make_base_plate():
    ob = cyl(P["plate_od"], P["base_t"], name="C-01_base-plate")
    boss = cyl(P["boss_od"], P["boss_h"], z=P["base_t"], name="boss")
    boolean(ob, boss, op='UNION')
    boolean(ob, cyl(P["water_hole"], P["base_t"] + P["boss_h"] + 4, z=-2, name="hole"))
    for i in range(3):
        a = math.radians(60 + 120 * i)
        boolean(ob, cyl(P["screw_tap"], P["base_t"] + 4, z=-2,
                        loc=(P["screw_r"] * math.cos(a), P["screw_r"] * math.sin(a)),
                        seg=32, name="tap"))
    return ob

def make_cover_plate():
    t = P["cover_t"]
    ob = cyl(P["plate_od"], t, name="C-03_cover-plate")
    boolean(ob, cyl(P["scroll_bore"], t * 3, z=-t, name="bore"), tag="bore")
    r0 = P["slot_r0"] - 2.0        # 往內多疊 2，不要跟內孔邊緣相切
    r1 = P["slot_r1"]
    for i in range(3):
        a = 2 * math.pi * i / 3
        rm = (r0 + r1) / 2.0
        boolean(ob, box(r1 - r0, P["slot_w"], t * 3,
                        loc=(rm * math.cos(a), rm * math.sin(a), 0), rot_z=a, name="slot"),
                tag="slot%d" % i)
        boolean(ob, cyl(P["slot_w"], t * 3, z=-t,
                        loc=(r1 * math.cos(a), r1 * math.sin(a)), seg=32, name="end"),
                tag="end%d" % i)
    for i in range(3):
        a = math.radians(60 + 120 * i)
        boolean(ob, cyl(P["screw_clear"], t * 3, z=-t,
                        loc=(P["screw_r"] * math.cos(a), P["screw_r"] * math.sin(a)),
                        seg=32, name="clear"))
    return ob

def make_jaw():
    """原點＝銷的中心；+Y 為徑向朝外"""
    guide = box(P["jaw_w"], P["jaw_len"], P["jaw_guide_t"],
                loc=(0, 0, P["jaw_guide_t"] / 2), name="C-04_jaw")   # 腳以銷為中心，前後各 7
    pin = cyl(P["pin_d"], P["pin_h"], z=-P["pin_h"], seg=32, name="pin")
    boolean(guide, pin, op='UNION')
    # 夾持面：內側帶 5° 拔模的梯形柱
    t = math.tan(math.radians(P["jaw_draft"]))
    z0, z1 = P["jaw_guide_t"], P["jaw_guide_t"] + P["jaw_grip_h"]
    x = P["jaw_w"] / 2.0
    # 夾持面必須正好落在「銷的中心線」上（y=0），夾持半徑才等於銷的半徑，
    # 範圍才會是文件上的 φ50–80。放在腳的內端會整整差 7 mm。
    yi_b, yi_t = 0.0, P["jaw_grip_h"] * t
    yo_b, yo_t = P["jaw_grip_t"], P["jaw_grip_t"] + P["jaw_grip_h"] * t
    vs = [(-x, yi_b, z0), (x, yi_b, z0), (x, yo_b, z0), (-x, yo_b, z0),
          (-x, yi_t, z1), (x, yi_t, z1), (x, yo_t, z1), (-x, yo_t, z1)]
    fs = [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2),
          (2, 6, 7, 3), (3, 7, 4, 0)]
    me = bpy.data.meshes.new("grip")
    me.from_pydata(vs, [], fs)
    me.update()
    grip = bpy.data.objects.new("grip", me)
    bpy.context.collection.objects.link(grip)
    recalc_normals(grip)                      # 手刻的面一定要重算法線
    boolean(guide, grip, op='UNION')
    return guide

def make_spiral_test():
    t = P["scroll_t"]
    ob = cyl(P["scroll_od"], t, name="C-05_spiral-test")
    boolean(ob, cyl(P["scroll_bore"], t * 3, z=-t, name="bore"), tag="bore")
    boolean(ob, spiral_cutter(0.0, t - P["groove_d"], P["groove_d"] + 1.0), tag="groove")
    # 只留 -10°～130° 的扇形：用兩個半空間各切一刀（比自交的 INTERSECT 穩）
    for a_deg, rm_deg in ((-10.0, -100.0), (130.0, 220.0)):
        a, rm = math.radians(a_deg), math.radians(rm_deg)
        d = 150.0 - 0.02          # 切面偏離原點 0.02，避開共面退化
        boolean(ob, box(300, 300, t * 4,
                        loc=(d * math.cos(rm), d * math.sin(rm), t / 2),
                        rot_z=a, name="halfspace"),
                tag="sector%d" % int(a_deg))
    return ob

# ======================== 主程序 ========================
def main():
    clean_scene()
    sc = bpy.context.scene
    sc.unit_settings.system = 'METRIC'
    try:
        sc.unit_settings.length_unit = 'MILLIMETERS'
        sc.unit_settings.scale_length = 0.001
    except Exception:
        pass

    parts = [make_base_plate(), make_scroll_plate(), make_cover_plate(),
             make_jaw(), make_spiral_test()]
    for i, ob in enumerate(parts):          # 排開，方便檢查
        ob.location.x = (i - 2) * P["spacing"]

    if EXPORT_DIR:
        os.makedirs(EXPORT_DIR, exist_ok=True)
        for ob in parts:
            activate(ob)
            path = os.path.join(EXPORT_DIR, ob.name + ".stl")
            try:                              # Blender 4.2+
                bpy.ops.wm.stl_export(filepath=path, export_selected_objects=True,
                                      global_scale=1.0)
            except AttributeError:            # Blender 3.x / 4.0
                bpy.ops.export_mesh.stl(filepath=path, use_selection=True,
                                        global_scale=1.0, use_scene_unit=False)
            print("exported:", path)
    print("\n===== 逐步頂點數 =====")
    for l in LOG:
        print(l)
    print("\n===== 結果 =====")
    for ob in parts:
        n = len(ob.data.vertices)
        print("  %-22s %6d 頂點   %s" % (ob.name, n, "OK" if n > 50 else "<<< 空的!"))

main()

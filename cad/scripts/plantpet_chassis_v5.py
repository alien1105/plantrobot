# PlantPet 下方底盤 (Chassis) v5 — 電子底板與底盤一體、前門洞補牆、後門洞改電池門（組起來看不到內部）
# 單位：1 Blender unit = 1 mm。z=0 為底盤頂面 = 圓筒車殼 shell_v5 底面。
# 前方 = -Y（前擋板那側），左右輪在 ±X，車殼側面排水口在 +X。
import bpy, bmesh, math
from mathutils import Matrix

# ---------------- 參數 ----------------
PLATE_R      = 50.0   # 底盤半徑（= shell_v5 底部外半徑）
PLATE_T      = 4.0    # 底盤厚
RING_RO      = 46.6   # 定位環外徑（shell 內徑 47，留 0.4 間隙）
RING_W       = 2.0
RING_H       = 6.0
# 凸榫（你的 凸榫.STL：底寬 42.2、尖端寬 13.8、長 30.4、高 35）裝在車頭，尖端朝前插進水站 V 型導軌
TENON_BASE_Y = -41.0  # 凸榫寬面的位置（在 shell 前方門洞裡，門洞 47 寬 × 30 高、y -40.7 ~ -50）
TENON_TOP_Z  = 29.5   # 凸榫頂面高度（門洞頂 30，留 0.5）
# 前擋板（你的 前擋板.STL：80×30×20）壓水站限位開關：放底板下方車頭
FB_W, FB_D, FB_H = 80.0, 30.0, 20.0
FB_FRONT_Y   = -72.0  # 前擋板前緣 y（凸榫尖端在 TENON_BASE_Y-30.4 = -71.4）；依水站開關位置調整
WIRE_HOLE_R  = 4.0    # 馬達走線孔 ×2（在 (±10,-6)）
MOTOR_W, MOTOR_H = 12.0, 10.0      # N20 斷面
MOTOR_CLR    = 0.2
MOTOR_X0, MOTOR_X1 = 16.0, 46.0    # 馬達座 x 範圍
WHEEL_R, WHEEL_W = 21.5, 18.0      # φ43 輪
WHEEL_XC     = 61.0
BATT_R, BATT_L = 9.25, 65.0        # 18650
BATT_FRONT   = -22.0               # 電池改成前後放（沿 Y），從後門洞滑進去；這是電池前端位置
# 環島科技 牛眼萬向輪：鋼球 φ15.8、凸緣 50×32、孔距 40、總高 21
CASTER_H, CASTER_L, CASTER_W = 21.0, 50.0, 32.0
CASTER_HOLE  = 40.0
CASTER_HOLE_D= 4.4                 # 鎖孔徑（M4 間隙孔；拿到實品量過再改）
CASTER_YF, CASTER_YB = -26.0, 28.0 # 前／後萬向輪中心 y
SEG          = 128

# ---- 與上方車殼 shell_v5 結合：4 顆 M2 從殼外徑向鎖進底盤的凸台 ----
M2_ANG       = [45, 135, 225, 315]   # 避開前後門洞（±Y）
M2_Z         = 5.0                   # 螺絲中心高度
BOSS_W, BOSS_H, BOSS_R0 = 8.0, 10.0, 40.0
M2_PILOT     = 1.7                   # M2 自攻導孔
SHELL_HOLE   = 2.4                   # 車殼上的 M2 過孔
# ---- 電子底板（ESP32-S3 / TB6612 / XL6009 等，自行配置）----
DECK_Z, DECK_T, DECK_R = 20.0, 3.0, 43.5   # 底面高度 20（電池頂約 18.8）
DECK_FRONT_CUT = -39.0                     # 前方讓開凸榫
POSTS        = [(-38, -14), (38, -14), (-24, 30), (24, 30)]
POST_R       = 3.5
DECK_HOLE    = 2.4                         # 底板 M2 過孔，鎖進柱子的 1.7 導孔
SHELL_STL    = r"C:\Users\allen\Desktop\chuck_stl\plantpet_shell_v5.stl"
OUT_DIR      = r"C:\Users\allen\Desktop\chuck_stl"

AXLE_Z  = -PLATE_T - MOTOR_CLR - MOTOR_H/2          # 輪軸高度
GROUND  = AXLE_Z - WHEEL_R                          # 地面
CASTER_Z = GROUND + CASTER_H                        # 萬向輪凸緣面高度
PAD_T    = -PLATE_T - CASTER_Z                      # 鎖附座厚度
assert PAD_T >= 0, "萬向輪太高：輪軸要再降低或換大輪"

# ---------------- 清理舊結果 ----------------
_c = bpy.data.objects.get("Cube")
if _c and _c.type == "MESH" and len(_c.data.vertices) == 8:
    bpy.data.objects.remove(_c, do_unlink=True)
if bpy.context.object and bpy.context.object.mode != 'OBJECT':
    bpy.ops.object.mode_set(mode='OBJECT')
for cname in ("PlantPet_Chassis", "PlantPet_Ref"):
    c = bpy.data.collections.get(cname)
    if c:
        for o in list(c.objects):
            bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.collections.remove(c)
col_main = bpy.data.collections.new("PlantPet_Chassis")
col_ref  = bpy.data.collections.new("PlantPet_Ref")
bpy.context.scene.collection.children.link(col_main)
bpy.context.scene.collection.children.link(col_ref)

us = bpy.context.scene.unit_settings
us.system = 'METRIC'; us.scale_length = 0.001; us.length_unit = 'MILLIMETERS'

def mat(name, rgba, alpha=1.0):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = (*rgba, alpha)
    return m
M_MAIN = mat("PP_chassis", (0.45, 0.70, 0.55))
M_REF  = mat("PP_ref",     (0.25, 0.25, 0.28))
M_GHOST= mat("PP_ghost",   (0.80, 0.80, 0.85), 0.25)

# ---------------- 幾何工具 ----------------
def to_obj(bm, name, col, m=None):
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new(name, me); col.objects.link(ob)
    if m: me.materials.append(m)
    return ob

def box(name, x0, x1, y0, y1, z0, z1, col=None, m=None):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.transform(bm, verts=bm.verts, matrix=
        Matrix.Translation(((x0+x1)/2, (y0+y1)/2, (z0+z1)/2)) @
        Matrix.Diagonal((x1-x0, y1-y0, z1-z0, 1)))
    return to_obj(bm, name, col or col_main, m)

def cyl(name, r, h, center, axis='Z', col=None, m=None, seg=SEG):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=seg,
                          radius1=r, radius2=r, depth=h)
    rot = Matrix.Identity(4)
    if axis == 'X': rot = Matrix.Rotation(math.radians(90), 4, 'Y')
    if axis == 'Y': rot = Matrix.Rotation(math.radians(90), 4, 'X')
    bmesh.ops.transform(bm, verts=bm.verts, matrix=Matrix.Translation(center) @ rot)
    return to_obj(bm, name, col or col_main, m)

def sphere(name, r, center, col=None, m=None):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=48, v_segments=24, radius=r)
    bmesh.ops.translate(bm, verts=bm.verts, vec=center)
    return to_obj(bm, name, col or col_main, m)

def prism(name, pts, z0, z1, col=None, m=None):
    """平面多邊形 pts(逆時針) 沿 z 擠出"""
    n = len(pts)
    verts = [(x, y, z0) for x, y in pts] + [(x, y, z1) for x, y in pts]
    faces = [list(range(n))[::-1], list(range(n, 2*n))]
    faces += [[i, (i+1) % n, n+(i+1) % n, n+i] for i in range(n)]
    me = bpy.data.meshes.new(name); me.from_pydata(verts, [], faces); me.update()
    ob = bpy.data.objects.new(name, me); (col or col_main).objects.link(ob)
    if m: me.materials.append(m)
    return ob

def boolean(target, tool, op):
    mod = target.modifiers.new("bool", 'BOOLEAN')
    mod.operation = op
    mod.object = tool
    for s in ('EXACT', 'MANIFOLD', 'FLOAT', 'FAST'):
        try:
            mod.solver = s; break
        except Exception:
            pass
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(target.evaluated_get(dg))
    old = target.data
    target.modifiers.remove(mod)
    target.data = me
    bpy.data.meshes.remove(old)
    bpy.data.objects.remove(tool, do_unlink=True)
    return target

U, D, I = 'UNION', 'DIFFERENCE', 'INTERSECT'

# ================= 主體：底盤 =================
body = cyl("Chassis_Lower", PLATE_R, PLATE_T, (0, 0, -PLATE_T/2), m=M_MAIN)

# 定位環（插進 shell 底部內側）
ring = cyl("ring", RING_RO, RING_H, (0, 0, RING_H/2))
boolean(ring, cyl("ring_in", RING_RO-RING_W, RING_H+2, (0, 0, RING_H/2)), D)
boolean(ring, box("ring_rear", -23.6, 23.6, 30, 60, -1, RING_H+1), D)   # 後門洞讓電池滑進來
boolean(body, ring, U)

# 凸榫（車頭，直接用你 STL 的網格，含 R3 圓角）
TENON_V = [0,0,3,0,0,32,0.041,0,2.531,0.041,0,32.469,0.162,0,2.073,0.162,0,32.927,0.361,0,1.638,0.361,0,33.362,0.632,0,1.237,0.632,0,33.763,0.97,0,0.879,0.97,0,34.121,1.364,0,0.573,1.364,0,34.427,1.807,0,0.327,1.807,0,34.673,2.287,0,0.147,2.287,0,34.853,2.792,0,0.037,2.792,0,34.963,3.31,0,0,3.31,0,35,14.174,30.397,3,14.174,30.397,32,14.215,30.397,2.531,14.215,30.397,32.469,14.336,30.397,2.073,14.336,30.397,32.927,14.535,30.397,1.638,14.535,30.397,33.362,14.806,30.397,1.237,14.806,30.397,33.763,15.144,30.397,0.879,15.144,30.397,34.121,15.539,30.397,0.573,15.539,30.397,34.427,15.982,30.397,0.327,15.982,30.397,34.673,16.462,30.397,0.147,16.462,30.397,34.853,16.967,30.397,0.037,16.967,30.397,34.963,17.484,30.397,0,17.484,30.397,35,24.743,30.397,0,24.743,30.397,35,25.261,30.397,0.037,25.261,30.397,34.963,25.766,30.397,0.147,25.766,30.397,34.853,26.246,30.397,0.327,26.246,30.397,34.673,26.689,30.397,0.573,26.689,30.397,34.427,27.083,30.397,0.879,27.083,30.397,34.121,27.421,30.397,1.237,27.421,30.397,33.763,27.692,30.397,1.638,27.692,30.397,33.362,27.891,30.397,2.073,27.891,30.397,32.927,28.012,30.397,2.531,28.012,30.397,32.469,28.053,30.397,3,28.053,30.397,32,38.917,0,0,38.917,0,35,39.435,0,0.037,39.435,0,34.963,39.94,0,0.147,39.94,0,34.853,40.42,0,0.327,40.42,0,34.673,40.863,0,0.573,40.863,0,34.427,41.258,0,0.879,41.258,0,34.121,41.595,0,1.237,41.595,0,33.763,41.866,0,1.638,41.866,0,33.362,42.065,0,2.073,42.065,0,32.927,42.186,0,2.531,42.186,0,32.469,42.227,0,3,42.227,0,32]
TENON_F = [1,0,20,21,1,20,0,18,20,67,21,20,66,67,20,42,44,20,44,66,20,86,67,66,68,86,66,18,42,20,46,68,66,44,46,66,0,16,18,16,40,18,40,42,18,70,86,68,48,70,68,46,48,68,0,14,16,14,38,16,38,40,16,72,86,70,50,72,70,48,50,70,0,12,14,12,36,14,36,38,14,74,86,72,52,74,72,50,52,72,0,10,12,10,34,12,34,36,12,76,86,74,54,76,74,52,54,74,0,8,10,8,32,10,32,34,10,78,86,76,56,78,76,54,56,76,0,6,8,6,30,8,30,32,8,80,86,78,58,80,78,56,58,78,0,4,6,4,28,6,28,30,6,82,86,80,60,82,80,58,60,80,0,2,4,2,26,4,26,28,4,84,86,82,62,84,82,60,62,82,0,24,2,24,26,2,64,86,84,62,64,84,1,22,0,22,24,0,87,67,86,64,65,86,65,87,86,23,22,1,21,19,1,19,17,1,17,15,1,15,13,1,13,11,1,11,9,1,9,7,1,7,5,1,5,3,1,3,23,1,73,71,87,71,69,87,69,67,87,79,77,87,77,75,87,75,73,87,85,83,87,83,81,87,81,79,87,63,85,87,65,63,87,5,25,3,25,23,3,61,83,85,63,61,85,7,27,5,27,25,5,59,81,83,61,59,83,9,29,7,29,27,7,57,79,81,59,57,81,11,31,9,31,29,9,55,77,79,57,55,79,13,33,11,33,31,11,53,75,77,55,53,77,15,35,13,35,33,13,51,73,75,53,51,75,17,37,15,37,35,15,49,71,73,51,49,73,19,39,17,39,37,17,47,69,71,49,47,71,21,41,19,41,39,19,45,67,69,47,45,69,67,43,21,43,41,21,45,43,67,43,44,42,22,43,42,40,22,42,43,45,44,45,65,44,65,64,44,64,46,44,38,22,40,64,48,46,36,22,38,64,50,48,34,22,36,64,52,50,32,22,34,64,54,52,30,22,32,64,56,54,28,22,30,64,58,56,26,22,28,64,60,58,24,22,26,64,62,60,23,43,22,37,39,23,39,41,23,41,43,23,31,33,23,33,35,23,35,37,23,25,27,23,27,29,23,29,31,23,45,47,65,47,49,65,49,51,65,51,53,65,53,55,65,55,57,65,57,59,65,59,61,65,61,63,65]
me = bpy.data.meshes.new("tenon")
vs = [(TENON_V[i]-21.1, TENON_BASE_Y-TENON_V[i+1], TENON_V[i+2] + TENON_TOP_Z-35.0)
      for i in range(0, len(TENON_V), 3)]
fs = [(TENON_F[i], TENON_F[i+2], TENON_F[i+1]) for i in range(0, len(TENON_F), 3)]  # y 鏡射 → 反轉面向
me.from_pydata(vs, [], fs); me.update()
t = bpy.data.objects.new("tenon", me); col_main.objects.link(t)
boolean(body, t, U)
# 凸榫底下補一塊舌板，跟底板接得更牢
boolean(body, box("tongue", -21.1, 21.1, TENON_BASE_Y-8, TENON_BASE_Y+6, TENON_TOP_Z-35.0, 0.0), U)

# 前門洞補牆：把 shell 前方 47×30 門洞剩下的縫補滿，外面切齊車殼，只露出凸榫
NOTCH_HALF, NOTCH_TOP = 23.3, 29.8   # 門洞 ±23.5 × 30，留 0.2 間隙
def notch_wall(name, ysign, r_in, z0, z1, col=None):
    w = cyl(name, PLATE_R-0.05, z1-z0, (0, 0, (z0+z1)/2), col=col)
    boolean(w, cyl("nw_in", r_in, z1-z0+2, (0, 0, (z0+z1)/2)), D)
    y0, y1 = (30, 60) if ysign > 0 else (-60, -30)
    boolean(w, box("nw_clip", -NOTCH_HALF, NOTCH_HALF, y0, y1, z0-1, z1+1), I)
    return w
boolean(body, notch_wall("front_fill", -1, 44.0, -0.5, NOTCH_TOP), U)

# 馬達座 ×2（底盤下方，N20 沿 X 軸由內側滑入）
mz0 = -PLATE_T - MOTOR_H - 2*MOTOR_CLR - 2.5
for s in (-1, 1):
    xa, xb = sorted((s*MOTOR_X0, s*MOTOR_X1))
    blk = box("mmount", xa, xb, -MOTOR_W/2-2.5, MOTOR_W/2+2.5, mz0, -PLATE_T+0.01)
    slot = box("mslot", xa-1, xb+1, -MOTOR_W/2-MOTOR_CLR, MOTOR_W/2+MOTOR_CLR,
               -PLATE_T-MOTOR_H-2*MOTOR_CLR, -PLATE_T+0.5)
    boolean(blk, slot, D)
    boolean(body, blk, U)

# 18650 電池槽（前後放，從後門洞滑進去，前端有擋牆；上方被電子底板蓋住）
bz = BATT_R + 0.5   # 槽底比底板高 0.2，避免圓柱跟底板相切產生非流形邊
cr = box("bcradle", -BATT_R-2.2, BATT_R+2.2, BATT_FRONT-2.0, 44.0, -0.01, bz)
boolean(cr, cyl("bcut", BATT_R+0.3, 52.0-BATT_FRONT, (0, (52.0+BATT_FRONT)/2, bz), axis='Y'), D)
boolean(body, cr, U)

# 前擋板 80×30×20（底板下方車頭，壓水站限位開關）
fb = box("front_plate", -FB_W/2, FB_W/2, FB_FRONT_Y, FB_FRONT_Y+FB_D, -PLATE_T-FB_H, -PLATE_T+0.01)
boolean(body, fb, U)

# 萬向輪鎖附座 ×2（底板下方，凸緣面在 CASTER_Z），2 孔沿 X、孔距 40
for name, y in (("caster_pad_F", CASTER_YF), ("caster_pad_B", CASTER_YB)):
    if PAD_T > 0.2:
        pad = box(name, -CASTER_L/2, CASTER_L/2, y-CASTER_W/2, y+CASTER_W/2, CASTER_Z, -PLATE_T+0.01)
        boolean(pad, cyl("padclip", PLATE_R-0.05, 60, (0, 0, -20), seg=97), I)
        boolean(body, pad, U)
    for x in (-CASTER_HOLE/2, CASTER_HOLE/2):
        boolean(body, cyl("chole", CASTER_HOLE_D/2, 60, (x, y, -10), seg=32), D)

# 馬達走線孔
WIRE_POS = [(-28, -15), (28, -15)]
for x, y in WIRE_POS:
    boolean(body, cyl("wire", WIRE_HOLE_R, 40, (x, y, 0), seg=48), D)

def rotz(ob, ang):
    ob.data.transform(Matrix.Rotation(math.radians(ang), 4, 'Z')); return ob

# M2 凸台 ×4（貼著車殼內壁），徑向導孔
for a in M2_ANG:
    boolean(body, rotz(box("boss", BOSS_R0, RING_RO, -BOSS_W/2, BOSS_W/2, -0.5, BOSS_H), a), U)
    boolean(body, rotz(cyl("m2p", M2_PILOT/2, RING_RO+1-(BOSS_R0+0.5), ((RING_RO+1+BOSS_R0+0.5)/2, 0, M2_Z), axis='X', seg=32), a), D)

# ================= 電子底板（跟底盤一體） =================
DOOR_SCREWS = [(-16, 38), (16, 38)]
for x, y in POSTS:
    boolean(body, cyl("post", POST_R, DECK_Z+0.5, (x, y, (DECK_Z-0.5)/2), seg=48), U)
for x, y in DOOR_SCREWS:   # 電池門螺絲的凸台（在底板下方）
    boolean(body, cyl("dboss", 3.0, 6.5, (x, y, DECK_Z-3.0), seg=48), U)
deck = cyl("deck", DECK_R, DECK_T, (0, 0, DECK_Z+DECK_T/2))
boolean(deck, box("dcut", -60, 60, -60, DECK_FRONT_CUT, DECK_Z-1, DECK_Z+DECK_T+1), D)
boolean(body, deck, U)
for x, y in WIRE_POS:   # 走線孔正上方開缺口，線可以上到電子底板
    boolean(body, box("dslot", x-6, x+6, y-6, y+6, DECK_Z-1, DECK_Z+DECK_T+1), D)
for x, y in DOOR_SCREWS:
    boolean(body, cyl("dpilot", M2_PILOT/2, 10, (x, y, DECK_Z-1.5), seg=32), D)

# ================= 電池門（獨立零件，補後門洞） =================
door = notch_wall("battery_door", +1, 47.0, 0.2, NOTCH_TOP)
door.data.materials.append(M_MAIN)
tab_z0 = DECK_Z + DECK_T + 0.2
boolean(door, box("tab", -20, 20, 34.5, 47.5, tab_z0, tab_z0+3.0), U)
for x, y in DOOR_SCREWS:
    boolean(door, cyl("tabh", DECK_HOLE/2, 10, (x, y, tab_z0+1.5), seg=32), D)

# ================= 參考件（不列印） =================
for s in (-1, 1):
    cyl("ref_N20_motor", 6, 24, (s*(MOTOR_X1-12), 0, AXLE_Z), axis='X', col=col_ref, m=M_REF)
    cyl("ref_shaft", 1.5, 10, (s*(MOTOR_X1+5), 0, AXLE_Z), axis='X', col=col_ref, m=M_REF, seg=24)
    cyl("ref_wheel_43", WHEEL_R, WHEEL_W, (s*WHEEL_XC, 0, AXLE_Z), axis='X', col=col_ref, m=M_REF)
cyl("ref_18650", BATT_R, BATT_L, (0, BATT_FRONT+BATT_L/2, bz), axis='Y', col=col_ref, m=M_REF)
for y in (CASTER_YF, CASTER_YB):
    box("ref_caster_flange", -CASTER_L/2, CASTER_L/2, y-CASTER_W/2, y+CASTER_W/2, CASTER_Z-2.5, CASTER_Z, col=col_ref, m=M_REF)
    cyl("ref_caster_body", 11.5, CASTER_H-2.5-6, (0, y, (CASTER_Z-2.5 + GROUND+6)/2), col=col_ref, m=M_REF)
    sphere("ref_caster_ball", 7.9, (0, y, GROUND+7.9), col=col_ref, m=M_REF)
# shell_v5 下半部外型（半透明，只用來看配合）
g = cyl("ref_shell_v5_skirt", 50, 75, (0, 0, 37.5), col=col_ref, m=M_GHOST)
boolean(g, cyl("gin", 47, 77, (0, 0, 37.5), col=col_ref), D)
for s in (-1, 1):
    boolean(g, box("notch", -23.5, 23.5, min(s*44, s*56), max(s*44, s*56), -1, 30, col=col_ref), D)
g.display_type = 'SOLID'
g.show_transparent = True
plane = box("ref_ground", -90, 90, -90, 90, GROUND-0.5, GROUND, col=col_ref, m=M_GHOST)

# ================= 上方車殼加 M2 過孔、匯出 =================
import os
shell = None
if os.path.exists(SHELL_STL):
    before = set(bpy.data.objects)
    bpy.ops.wm.stl_import(filepath=SHELL_STL)
    shell = [o for o in bpy.data.objects if o not in before][0]
    for c in shell.users_collection: c.objects.unlink(shell)
    col_ref.objects.link(shell); shell.name = "plantpet_shell_v5_m2"
    bm = bmesh.new(); bm.from_mesh(shell.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4); bm.to_mesh(shell.data); bm.free()
    for a in M2_ANG:
        boolean(shell, rotz(cyl("sh", SHELL_HOLE/2, 8, (48.5, 0, M2_Z), axis='X', seg=32), a), D)
    shell.hide_set(True)
    if bpy.data.objects.get("ref_shell_v5_skirt"): pass

os.makedirs(OUT_DIR, exist_ok=True)
for ob, fn in ((body, "plantpet_chassis_v5.stl"), (door, "plantpet_battery_door.stl"), (shell, "plantpet_shell_v5_m2.stl")):
    if ob is None: continue
    hidden = ob.hide_get(); ob.hide_set(False)
    for o in bpy.context.view_layer.objects: o.select_set(False)
    ob.select_set(True)
    bpy.ops.wm.stl_export(filepath=os.path.join(OUT_DIR, fn), export_selected_objects=True, global_scale=1.0)
    ob.hide_set(hidden)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT_DIR, "plantpet_chassis_v5.blend"))
print(f"PlantPet chassis done: axle z={AXLE_Z:.1f}, ground z={GROUND:.1f}, caster pad={PAD_T:.1f} mm")

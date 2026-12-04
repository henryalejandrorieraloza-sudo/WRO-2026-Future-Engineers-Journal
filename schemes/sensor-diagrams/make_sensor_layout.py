"""Sensor layout over the field geometry - Team X67 "Enner Valencia" (WRO 2026 Future Engineers).

Field distances are to scale (mm). Values come from README §6.3 and the constants in
open_challenge.ino / obstacle_challenge.ino. Sensor positions on the car are approximate.
Run:  python3 make_sensor_layout.py   ->  sensor_layout.png + sensor_layout.svg
"""
import math
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon, Wedge, Rectangle, FancyArrowPatch

WALL = "#222222"; FREE = "#f4f1ea"; BLOCK = "#9a9a9a"
CAR = "#2b6cb0"; TOF = "#e07b00"; TOF_FAR = "#f2c38a"; CAM = "#2f9e44"; LINE_C = "#d9480f"
FS = 8.5

# ---------- car (local frame: origin = rear axle, x forward, mm) ----------
REAR, BASE_FRONT, PROTR_END = -15, 105, 160          # 12 cm base + front protrusion = 17.5 cm
HALF_W = 35                                          # base 70 mm wide (90 mm over the wheels)
SENS = {"left": (20, HALF_W, 90), "right": (20, -HALF_W, -90),     # (x, y, direction deg) approx.
        "front": (BASE_FRONT, 0, 0), "rear": (REAR, 0, 180), "cam": (117, 0, 0)}  # CAM_FWD_CM = 11.7

def tf(p, x0, y0, h):
    c, s = math.cos(math.radians(h)), math.sin(math.radians(h))
    return (x0 + p[0] * c - p[1] * s, y0 + p[0] * s + p[1] * c)

def rect(x1, y1, x2, y2):
    return [(x1, y1), (x2, y1), (x2, y2), (x1, y2)]

def draw_car(ax, x0, y0, h, alpha=1.0, label=None):
    parts = [(rect(REAR, -HALF_W, BASE_FRONT, HALF_W), CAR),
             (rect(BASE_FRONT, -15.5, PROTR_END, 15.5), "#5b8fd0")]
    for wx in (0, 90):
        for sy in (1, -1):
            parts.append((rect(wx - 20.5, sy * 33, wx + 20.5, sy * 45), "#333333"))
    for pts, col in parts:
        ax.add_patch(Polygon([tf(p, x0, y0, h) for p in pts], closed=True, fc=col, ec="none",
                             alpha=alpha, zorder=6))
    if label:
        cx, cy = tf((45, 0), x0, y0, h)
        ax.text(cx, cy, label, color="white", ha="center", va="center", fontsize=FS,
                fontweight="bold", zorder=7, rotation=h if abs(h) < 1 else 0)

def sensor(name, x0, y0, h):
    sx, sy, d = SENS[name]
    px, py = tf((sx, sy), x0, y0, h)
    return px, py, h + d

def cone(ax, clip, px, py, d, half, r, col, alpha, ls="-", r0=0):
    w = Wedge((px, py), r, d - half, d + half, width=(r - r0) if r0 else None,
              fc=col, ec=col, alpha=alpha, lw=0.8, ls=ls, zorder=4)
    ax.add_patch(w); w.set_clip_path(clip)
    return w

def field(ax, free_pts, block_pts, walls):
    ax.add_patch(Polygon(free_pts, closed=True, fc=FREE, ec="none", zorder=1))
    ax.add_patch(Polygon(block_pts, closed=True, fc=BLOCK, ec="none", zorder=1))
    clip = Polygon(free_pts, closed=True, transform=ax.transData, fc="none", ec="none")
    ax.add_patch(clip)
    for (x1, y1), (x2, y2) in walls:
        ax.plot([x1, x2], [y1, y2], color=WALL, lw=3, solid_capstyle="butt", zorder=8)
    return clip

def dim(ax, p1, p2, text, col="black", off=(0, 0), fs=FS, rot=0):
    ax.add_patch(FancyArrowPatch(p1, p2, arrowstyle="<|-|>", mutation_scale=8, color=col,
                                 lw=0.9, zorder=9, shrinkA=0, shrinkB=0))
    mx, my = (p1[0] + p2[0]) / 2 + off[0], (p1[1] + p2[1]) / 2 + off[1]
    ax.text(mx, my, text, fontsize=fs, color=col, ha="center", va="center", rotation=rot,
            zorder=10, bbox=dict(fc="white", ec="none", alpha=0.85, pad=1.2))

def note(ax, x, y, text, col="black", ha="left", fs=FS):
    ax.text(x, y, text, fontsize=fs, color=col, ha=ha, va="center", zorder=10,
            bbox=dict(fc="white", ec=col, lw=0.6, alpha=0.95, boxstyle="round,pad=0.3"))

def arrow(ax, p1, p2, col="black", rad=0.0, lw=1.2):
    ax.add_patch(FancyArrowPatch(p1, p2, arrowstyle="-|>", mutation_scale=12, color=col, lw=lw,
                                 connectionstyle=f"arc3,rad={rad}", zorder=9))

HALF_FOV = 13.5        # VL53L1X: 27 deg full field of view (horizontal, 16 SPAD columns)
RELIABLE = 450         # measured reliable range on the black wall with ROI 16 x 8 (README §11.2)

fig = plt.figure(figsize=(16.5, 11.7))
gs = fig.add_gridspec(2, 2, height_ratios=[2.15, 1], hspace=0.16, wspace=0.08,
                      left=0.03, right=0.985, top=0.93, bottom=0.04)
fig.suptitle("Team X67 \"Enner Valencia\" - sensor placement over the field geometry (top views to scale, mm)",
             fontsize=15, fontweight="bold")

# ======================= A) OPEN CHALLENGE (600 mm corridor) =======================
ax = fig.add_subplot(gs[0, 0])
ax.set_title("A. Open Challenge - side ToF sensors, lane on the inner wall (LANE_MODE 1)",
             fontsize=11, fontweight="bold", loc="left")
free = [(-1150, -600), (600, -600), (600, 900), (0, 900), (0, 0), (-1150, 0)]
block = [(-1150, 0), (0, 0), (0, 900), (-1150, 900)]
clip = field(ax, free, block, [((-1150, -600), (600, -600)), ((600, -600), (600, 900)),
                               ((-1150, 0), (0, 0)), ((0, 0), (0, 900))])
ax.text(-575, 450, "inner walls\n(random: 600 or 1000 mm corridor)", ha="center", va="center",
        fontsize=FS + 1, color="white", fontweight="bold", zorder=3)

# car 1: on the straight, 100 mm from the inner wall
c1 = (-820, -(100 + HALF_W), 0)
for n in ("left", "right"):
    px, py, d = sensor(n, *c1)
    cone(ax, clip, px, py, d, HALF_FOV, 2000, TOF_FAR, 0.35, ls="--")
    cone(ax, clip, px, py, d, HALF_FOV, RELIABLE, TOF, 0.45)
draw_car(ax, *c1, label="1")
lx, ly, _ = sensor("left", *c1); rx, ry, _ = sensor("right", *c1)
dim(ax, (lx + 120, ly), (lx + 120, 0), "100 mm\nINNER_TARGET_MM", off=(150, 0))
dim(ax, (rx + 140, ry), (rx + 140, -600), "≈ 430 mm\n(inside the\nreliable 450 mm)", off=(125, 0))
dim(ax, (-1100, 0), (-1100, -600), "600 mm", rot=90, off=(-25, 0))
note(ax, -1130, -790, "Narrow corridor (600 mm): both walls are inside the reliable range.\n"
     "Wide corridor (1000 mm): the outer wall is ≈ 830 mm away, beyond 450 mm,\n"
     "so the lane follows only the INNER wall at 100 mm (LANE_MODE 1).", col=TOF)

# car 2: side sensor just passed the end of the inner wall -> corner
c2 = (-10, -(100 + HALF_W), 0)
px, py, d = sensor("left", *c2)
cone(ax, clip, px, py, d, HALF_FOV, 2000, TOF_FAR, 0.35, ls="--")
cone(ax, clip, px, py, d, HALF_FOV, RELIABLE, TOF, 0.45)
draw_car(ax, *c2, label="2")
note(ax, 70, 620, "Corner: the inner reading jumps\n> 250 mm above its normal value\n"
     "or > 1200 mm (JUMP_DELTA_MM /\nJUMP_ABS_MM) -> 90° gyro turn", col=TOF)
arrow(ax, (-300, -380), (-80, -380), col=CAR)
ax.text(-190, -410, "driving direction", fontsize=FS, color=CAR, ha="center", va="top", zorder=10)
ax.set_xlim(-1180, 640); ax.set_ylim(-930, 900)

# ======================= B) OBSTACLE CHALLENGE (1000 mm corridor) =======================
ax = fig.add_subplot(gs[0, 1])
ax.set_title("B. Obstacle Challenge - camera, front and rear ToF in a corner",
             fontsize=11, fontweight="bold", loc="left")
free = [(-1250, -1000), (1000, -1000), (1000, 900), (0, 900), (0, 0), (-1250, 0)]
block = [(-1250, 0), (0, 0), (0, 900), (-1250, 900)]
clip = field(ax, free, block, [((-1250, -1000), (1000, -1000)), ((1000, -1000), (1000, 900)),
                               ((-1250, 0), (0, 0)), ((0, 0), (0, 900))])
ax.text(-625, 450, "inner wall\n(1000 mm corridor)", ha="center", va="center", fontsize=FS + 1,
        color="white", fontweight="bold", zorder=3)
dim(ax, (-1200, 0), (-1200, -1000), "1000 mm", rot=90, off=(-25, 0))

# corner line (schematic position)
ax.plot([0, 260], [0, -1000], color=LINE_C, lw=4, zorder=2, solid_capstyle="butt")
ax.text(70, -560, "corner line\n(schematic)", color=LINE_C, fontsize=FS, rotation=-75,
        ha="center", va="center", zorder=3)

# P1: camera zones
p1 = (-900, -500, 0)
cx, cy, d = sensor("cam", *p1)
cone(ax, clip, cx, cy, d, 80, 400, CAM, 0.20, r0=50)
cone(ax, clip, cx, cy, d, 80, 230, CAM, 0.45, r0=160)
draw_car(ax, *p1, label="1")
ax.add_patch(Rectangle((-555, -475), 50, 50, fc="#e03131", ec="black", lw=0.6, zorder=6))
ax.plot([-1050, -620, -530, -440, -300], [-500, -500, -585, -585, -520], ls=":", color=CAR, lw=1.2,
        zorder=5)
dim(ax, (-530, -450), (-530, -585), "135 mm\nPIL_TARGET_CM", off=(85, 0), fs=FS - 0.5)
note(ax, -1230, -870, "Camera, 11.7 cm ahead of the rear axle (CAM_FWD_CM):\n"
     "light green = pillar search 5-40 cm ahead (rows 58-119)\n"
     "dark green = floor-line band 16-23 cm ahead (rows 70-119)\n"
     "160° wide-angle lens. Each pillar is passed at 13.5 cm (centre to centre).", col=CAM)

# P2: front ToF stops the approach at 15 cm (car parallel by gyro)
p2 = (1000 - 150 - BASE_FRONT, -500, 0)
px, py, d = sensor("front", *p2)
cone(ax, clip, px, py, d, HALF_FOV, 2000, TOF_FAR, 0.35, ls="--")
cone(ax, clip, px, py, d, HALF_FOV, RELIABLE, TOF, 0.45)
draw_car(ax, *p2, label="2")
dim(ax, (px, py - 95), (1000, py - 95), "150 mm\nFRONT_TURN_CM", off=(0, -75), fs=FS - 0.5)

# P3: after the reverse turn, rear ToF ends the back-up at 45 cm
p3 = (430, -1000 + 450 - REAR, 90)
px, py, d = sensor("rear", *p3)
cone(ax, clip, px, py, d, HALF_FOV, 2000, TOF_FAR, 0.35, ls="--")
cone(ax, clip, px, py, d, HALF_FOV, RELIABLE, TOF, 0.45)
draw_car(ax, *p3, label="3")
dim(ax, (px + 90, py), (px + 90, -1000), "450 mm\nREAR_STOP_CM", off=(105, 0), fs=FS - 0.5)
arrow(ax, (735, -470), (485, -430), col="black", rad=0.5)
ax.text(700, -330, "reverse 90° turn\n(gyro, PWM 70)", fontsize=FS, ha="center", zorder=10)
arrow(ax, (430, -340), (430, -60), col=CAR)
ax.text(470, -200, "next straight", fontsize=FS, color=CAR, rotation=90, va="center", zorder=10)
note(ax, -100, 620, "1 line seen after the window -> 2 parallel by gyro,\nfront ToF reads 15 cm -> reverse turn -> "
     "3 back up until\nthe rear ToF reads 45 cm -> next straight", col=TOF)
ax.set_xlim(-1280, 1040); ax.set_ylim(-1130, 900)

for a in fig.axes:
    a.set_aspect("equal"); a.set_xticks([]); a.set_yticks([])
    for s in a.spines.values():
        s.set_visible(False)

# ======================= C) SIDE VIEW - why ROI 16 x 8 =======================
ax = fig.add_subplot(gs[1, :])
ax.set_title("C. Side view of a side ToF - why ROI 16 x 8 (vertical scale x2)",
             fontsize=11, fontweight="bold", loc="left")
VS = 2.0                                     # vertical exaggeration for readability
H, WALL_D, WALL_H = 50, 450, 100
ax.add_patch(Rectangle((-60, -40 * VS), 640, 40 * VS, fc="#d8d2c4", ec="none", zorder=1))
ax.add_patch(Rectangle((WALL_D, 0), 18, WALL_H * VS, fc=WALL, zorder=5))
ax.text(WALL_D + 30, WALL_H * VS * 0.5, "black wall\n100 mm high", fontsize=FS, va="center", zorder=6)
ax.text(10, -20 * VS, "floor", fontsize=FS, va="center")

def side_cone(half, col, alpha, ls, lw):
    t = math.tan(math.radians(half))
    up = (WALL_D, H + WALL_D * t); dn = (WALL_D, H - WALL_D * t)
    pts = [(0, H * VS), (up[0], up[1] * VS), (dn[0], dn[1] * VS)]
    ax.add_patch(Polygon(pts, closed=True, fc=col if alpha else "none", ec=col, alpha=alpha or 1,
                         ls=ls, lw=lw, zorder=3 if alpha else 4))
    return H - WALL_D * t, H + WALL_D * t, H / t

lo16, hi16, floor16 = side_cone(13.5, "#868e96", 0, "--", 1.3)
lo8, hi8, floor8 = side_cone(6.75, TOF, 0.45, "-", 0.8)
ax.add_patch(Rectangle((-30, H * VS - 10), 30, 20, fc=TOF, ec="black", lw=0.6, zorder=6))
ax.text(-35, H * VS, "ToF\n50 mm\nhigh", fontsize=FS, ha="right", va="center")
ax.plot([floor16], [0], "o", color="#868e96", zorder=6)
ax.text(floor16 + 60, -45 * VS, f"16 x 16 cone reaches the floor at ≈ {floor16:.0f} mm\n"
        "-> short readings (floor in the cone)", fontsize=FS, ha="center", va="top", color="#495057")
note(ax, 600, H * VS + 25, f"ROI 16 x 8 (code): ≈ 13.5° vertical (±6.75°)\n"
     f"at 450 mm it covers ≈ {lo8:.0f} to +{hi8:.0f} mm: almost all on the wall\n\n"
     f"ROI 16 x 16 (default): ≈ 27° vertical (±13.5°)\n"
     f"at 450 mm it covers ≈ {lo16:.0f} to +{hi16:.0f} mm: floor and over the wall\n\n"
     "Measured with ROI 16 x 8: 38.1 cm for a wall at 40 cm, 30/30 valid (README §11.2).\n"
     "Width stays 16 SPADs (27° horizontal), which is what the top views show.",
     col=TOF, fs=FS + 0.5)
ax.set_xlim(-130, 1160); ax.set_ylim(-75 * VS, 140 * VS)
ax.set_xticks(range(0, 501, 100)); ax.set_xticklabels([f"{v} mm" for v in range(0, 501, 100)], fontsize=FS)
ax.set_yticks([]); ax.tick_params(axis="x", length=3)
for s in ("left", "right", "top"):
    ax.spines[s].set_visible(False)
ax.spines["bottom"].set_bounds(0, 500)

fig.text(0.985, 0.012, "Field distances to scale. Sensor positions on the car approximate. "
         "Values: README §6.3, §11.2 and the constants in open_challenge.ino / obstacle_challenge.ino.",
         fontsize=8, ha="right", color="#555555")

fig.savefig("sensor_layout.png", dpi=200)
fig.savefig("sensor_layout.svg")
print("ok")

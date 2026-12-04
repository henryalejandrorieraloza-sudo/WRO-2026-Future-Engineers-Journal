"""Top-view sensor layout - Team X67 "Enner Valencia" (WRO 2026 Future Engineers).

Draws the sensor fields around an empty box where the top photo of the robot goes (front to the
right). Cone lengths are NOT to scale; the distances written on them are the real values from
README §6.3 and the code. Run:
  python3 make_sensor_topview.py top_nobg.png  -> sensor_topview.png + sensor_table.png/.md
"""
import sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Wedge, Rectangle, FancyBboxPatch

TOF = "#e07b00"; TOF_FAR = "#f2c38a"; CAM = "#2f9e44"; FS = 12.5

# Photo box: front to the RIGHT. Aspect 1.88 : 1 (crop of v-photos/top.jpg around the car).
BW, BH = 900, 479
X0, X1, Y0, Y1 = -BW / 2, BW / 2, -BH / 2, BH / 2
# Sensor positions inside the box (edit to match the photo):  name: (x, y, direction deg)
SENSORS = {
    "front": (X1 - 338, 0, 0),     # front ToF on the front bracket
    "rear":  (X0 + 11, 0, 180),    # rear ToF on the rear edge
    "left":  (-140, Y1 - 11, 90),  # left ToF (left side = top of the picture)
    "right": (-140, Y0 + 11, -90), # right ToF
    "cam":   (X1 - 198, 0, 0),     # camera lens
}
R_TOF, R_REL = 215, 135            # drawn cone length / drawn "reliable" part (not to scale)


def wedge(ax, x, y, d, half, r, col, alpha, r0=None, ls="-", z=2):
    ax.add_patch(Wedge((x, y), r, d - half, d + half, width=(r - r0) if r0 else None,
                       fc=col, ec=col, alpha=alpha, lw=1, ls=ls, zorder=z))


def tag(ax, x, y, text, col, ha="center", fs=FS, rot=0):
    ax.text(x, y, text, fontsize=fs, color=col, ha=ha, va="center", rotation=rot, zorder=8,
            bbox=dict(fc="white", ec=col, lw=0.8, alpha=0.95, boxstyle="round,pad=0.35"))


def dot(ax, x, y, n, col):
    ax.plot(x, y, "o", ms=26, mfc=col, mec="white", mew=2, zorder=9)
    ax.text(x, y, n, color="white", fontsize=FS, fontweight="bold", ha="center", va="center",
            zorder=10)


def build(photo=None):
    fig = plt.figure(figsize=(16.5, 11.7))
    fig.suptitle("Team X67 \"Enner Valencia\" - sensor layout, top view (front of the car to the right)",
                 fontsize=18, fontweight="bold", y=0.975)
    ax = fig.add_axes([0.005, 0.02, 0.99, 0.92])

    # camera fields (behind the front ToF cone)
    cx, cy, cd = SENSORS["cam"]
    wedge(ax, cx, cy, cd, 80, 198 + 255, CAM, 0.16, r0=198 + 25)
    wedge(ax, cx, cy, cd, 80, 198 + 150, CAM, 0.40, r0=198 + 90)
    # ToF cones: 27 deg (16 SPAD columns), light = beyond the reliable range
    for n in ("front", "rear", "left", "right"):
        x, y, d = SENSORS[n]
        start = X1 - x if n == "front" else 0
        wedge(ax, x, y, d, (5 if n == "front" else 13.5), R_TOF + start, TOF_FAR, 0.45, ls="--", r0=start or None)
        wedge(ax, x, y, d, (5 if n == "front" else 13.5), R_REL + start, TOF, 0.55, r0=start or None)

    # photo box
    if photo is not None:
        img = plt.imread(photo)
        h, w = img.shape[:2]
        crop = img[int(h * 0.16):int(h * 0.86), int(w * 0.04):int(w * 0.92)]
        ax.imshow(crop, extent=(X0, X1, Y0, Y1), zorder=5)
    else:
        box = Rectangle((X0, Y0), BW, BH, fc="white", ec="#555555", lw=1.5, ls="--", zorder=5)
        box.set_gid("robot-photo-placeholder")
        ax.add_patch(box)
        ax.text(0, 150, "PASTE THE TOP PHOTO OF THE ROBOT HERE", ha="center", va="center",
                fontsize=15, fontweight="bold", color="#555555", zorder=6)
        ax.text(0, -140, "front to the RIGHT  ·  crop to 1.88 : 1  ·  then move the numbered dots\n"
                "onto the real sensors (in the SVG: group \"robot-photo-placeholder\")",
                ha="center", va="center", fontsize=11, color="#777777", zorder=6)
    ax.annotate("", xy=(X0 + 230, Y1 + 35), xytext=(X0, Y1 + 35),
                arrowprops=dict(arrowstyle="-|>", color="#2b6cb0", lw=2), zorder=6)
    ax.text(X0 + 115, Y1 + 52, "driving direction (front)", color="#2b6cb0", fontsize=FS,
            ha="center", va="bottom", zorder=6)

    # sensor markers
    for n, (k, col) in enumerate([("front", TOF), ("rear", TOF), ("left", TOF),
                                  ("right", TOF), ("cam", CAM)], start=1):
        x, y, _ = SENSORS[k]
        dot(ax, x, y, str(n), col)

    # labels on the fields
    tag(ax, 660, 420, "1  FRONT ToF  (0x2D)\nShort mode, narrow ROI 6 x 6\nObstacle: after a corner line, drive on parallel\n"
        "until it reads 15 cm -> reverse 90° turn\n(off in the Open Challenge)", TOF)
    tag(ax, -640, 200, "2  REAR ToF  (0x2C)\nObstacle: back up after the reverse turn\n"
        "until it reads 45 cm (30 cm by encoder\nif no data); parking exit: 60 cm  ·  off in the Open", TOF)
    tag(ax, -140, 545, "3  LEFT ToF  (0x2A)   ·   4  RIGHT ToF  (0x2B)\n"
        "straight (0°), ~5 cm high, reliable ≤ 45 cm on the black wall\n"
        "Open: lane 10 cm from the inner wall  ·  corner = inner reading jumps > 25 cm or > 120 cm\n"
        "Obstacle: parking exit picks the direction  ·  centring between the walls  ·  wall < 20 cm -> steer fully away", TOF)
    tag(ax, -140, -550, "Same sensor and settings as 3 (mirrored)\n"
        "Open: the inner side is set by the first corner  ·  Obstacle: by the parking exit", TOF)
    tag(ax, 655, -470, "5  CAMERA  (ESP32-S3-CAM, OV2640)\n160° wide-angle lens  ·  11.7 cm ahead of the rear axle\n"
        "dark green: floor lines 16-23 cm ahead\nlight green: pillars 5-40 cm ahead\n"
        "Obstacle only  ·  UART -> Nano", CAM)

    ax.set_xlim(-860, 860); ax.set_ylim(-600, 600); ax.set_aspect("equal"); ax.axis("off")

    fig.text(0.98, 0.008, "Cone lengths not to scale; the distances written are the real values "
             "(README §6.3, open_challenge.ino, obstacle_challenge.ino). ToF cone 27° wide (16 SPAD columns); front ≈ 10° (ROI 6 x 6).",
             fontsize=8, ha="right", color="#555555")
    return fig


ROWS = [["#", "Sensor", "Settings", "Open Challenge", "Obstacle Challenge"],
        ["1", "Front ToF VL53L1X (0x2D)", "Short, 33 ms, ROI 6x6, median of 3", "off (XSHUT LOW)", "turn point: 15 cm to the front wall, car parallel"],
        ["2", "Rear ToF VL53L1X (0x2C)", "Long, 50 ms, ROI 16x8", "off (XSHUT LOW)", "end of back-up: 45 cm; parking exit: 60 cm"],
        ["3-4", "Side ToF VL53L1X (0x2A / 0x2B)", "Long, 50 ms, ROI 16x8, 0°, ~5 cm high", "lane (10 cm) + corner jump", "direction in the lot; centring + 20 cm safety"],
        ["5", "Camera OV2640 (ESP32-S3-CAM)", "160° FOV, 160x120 (QQVGA), floor band only", "not used", "pillars and corner lines"],
        ["-", "BMI160 gyro (flat on PCB)", "300-sample offset, scale 1.007", "heading + 90° turns", "heading, parallel check, reverse turns"],
        ["-", "N20 Hall encoder", "9.27 ticks/cm (Open); 21.5 (Obstacle v2)", "stop position, stall check", "odometry map, window, stall recovery"]]


def build_table():
    fig = plt.figure(figsize=(16.5, 3.3))
    fig.suptitle("Sensor settings and use per challenge", fontsize=15, fontweight="bold", y=0.97)
    tx = fig.add_axes([0.01, 0.01, 0.98, 0.84]); tx.axis("off")
    t = tx.table(cellText=ROWS, loc="center", cellLoc="left", colWidths=[0.04, 0.22, 0.28, 0.2, 0.26])
    t.auto_set_font_size(False); t.set_fontsize(12); t.scale(1, 2.2)
    for (r, c), cell in t.get_celld().items():
        cell.set_edgecolor("#bbbbbb")
        if r == 0:
            cell.set_facecolor("#2b6cb0"); cell.set_text_props(color="white", fontweight="bold")
    return fig


build_table().savefig("sensor_table.png", dpi=200)
with open("sensor_table.md", "w") as f:
    f.write("| " + " | ".join(ROWS[0]) + " |\n|" + "---|" * len(ROWS[0]) + "\n")
    for r in ROWS[1:]:
        f.write("| " + " | ".join(r) + " |\n")
if len(sys.argv) < 2:
    sys.exit("usage: python3 make_sensor_topview.py top_nobg.png")
build(sys.argv[1]).savefig("sensor_topview.png", dpi=200)
print("ok")

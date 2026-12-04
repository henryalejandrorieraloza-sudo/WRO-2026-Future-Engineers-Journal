// =====================================================================
// OBSTACLE CAMERA (ESP32-S3 CAM) - v4.19 (= v4.18 + XCLK 20 MHz for more fps, 4 Dec 2026)
//
// v4.18: the red pillar code never includes the range measured on the false red patch (21,815 px):
//          H 341-30 (crosses 0), S 80-165, V 42-145   (RED_EXCL_* constants)
//        The exclusion is applied to: the strong red test (isRed), the weak red grow (isWeakRed),
//        the magenta test in buildCodeMap (magenta counts as red family in the blocks) and the
//        red hole filling (closeColorGaps). Everything else is exactly v4.17.
//        Known cost: the real red pillar (measured S 160-255, H 12-36, V 60-150) overlaps the range
//        at S 160-165 (H <= 30). If the pillar loses width: RED_EXCL_MAX_SAT 165 -> 159.
//        To disable the exclusion: RED_EXCLUDE_ON = false.
//
// v4.17: based on v4.15 (NOT on v4.16: the wall memory of v4.16 is not in this file). The red / green pillar colors and gains are v4.15;
//        only the cleaning of 6) is new for them. Measured on 473 usable pictures of "base de datos de cancha para wro",
//        looking only at the pixels the viewer did NOT paint (the real color of the missed parts):
//          1) WARM / YELLOW LIGHT (25 and 30 Nov venue): the floor there is (192,184,96). The floor gains needed are 0.83 / 0.98 / 1.48
//             (spread 1.78) and v4.15 rejected any spread above 1.45, so the picture was never corrected: the whole yellow floor
//             became orange (44,500 false orange px) and the blue line was lost. Now the LINES use their own floor gains that accept a
//             spread up to 2.30 (LINE_GAIN_MAX_SPREAD_PCT). The pillars keep the old gains (GAIN_MAX_SPREAD_PCT 145), because with the
//             new gains the walls of that venue fill with false green.
//             New: blGainR/G/B and the blue-corrected picture blH/blS/blV (rows from LINE_TOP_ROW down).
//          2) BLUE LINE IN SHADOW: the missed part is dark navy / purple, H 180-280, S >= 80, V 22-50 (floor-corrected). It can only
//             JOIN the line by the grow step (never start a line), so the black bumper / cable (low saturation) is not taken.
//          3) BLUE LINE UNDER LAMP GLARE: the missed part is pale blue, H 150-210, S 20-45, V >= 100. Same: grow step only.
//             BLUE_GROW_PASSES 3 -> 6 so the grow reaches the whole shadow / glare part.
//          4) BLUE LINE VERY CLOSE (corner of the picture): it is a big triangle cut by the bottom edge and was rejected as
//             "too thick" (6 of the 16 lost lines). A patch that touches the bottom of the picture may now be up to 60 thick.
//          5) ORANGE: the far / faded tan part of the line is S 70-78: ORANGE_GROW_MIN_SAT 78 -> 70 (grow step only); the dark cable next to
//             the line is not grown (ORANGE_GROW_MIN_VAL 46 -> 60, ORANGE_GROW_REL_PCT 60). The "darker than the floor" test of the lines uses
//             the GREEN channel (an orange line in warm light is as bright as the floor in V). A pink stripe on the far edge of an orange line
//             becomes orange (magentaToOrange). A line patch bigger than 3600 px is the floor in a wrong light, never a line.
//          6) NOTHING CONFUSED (checked on every picture, all colors + white floor/wall, only the pixels the viewer did not paint):
//             cleanPillarColors() erases, BEFORE the blocks, every red / green patch that can never be a pillar: specks (< 60 px),
//             patches made only of 1-2 px thin parts (green specks along the black cable / wall base), scattered texture (< 30% of its box),
//             and patches whose lowest row is above IGNORE_TOP_ROWS (wood doors, furniture). The pillars kept are the same as v4.15.
//        Results on the 473 usable pictures (v4.15 -> v4.17):
//          pictures with any confusion or a badly segmented line / pillar: 282 -> 72 (most of the 72 are edges of the reference, see limits)
//          false red px 45,710 -> 1,439 | false green 29,689 -> 3,799 | false magenta 4,126 -> 1,815 | color on white floor/wall 689 -> 608
//          blue  : 72.6% -> 92.0% line pixels, line found 84/100 -> 96/100
//          orange: 57.7% -> 85.5% line pixels, line found 56/82  -> 82/82;  no-orange pictures with an orange line: 0 -> 0
//          pillar sent to the Nano: identical to v4.15 in 527 of 530 pictures (3 green pillars change 1 px); false pillars 2 -> 2 (of 278)
//        Stress (brightness 0.6-1.5, warm / cool +-10%, gamma 0.8 / 1.25, noise, left-right gradient): v4.17 is better than v4.15 in every case.
//        Limits: with brightness x1.3-1.5 / cool light / gamma 1.25 the black wall base still gives green specks (v4.15: 135k-249k px,
//        v4.17: 40k-96k px), never a reported pillar more than v4.15. A yellow chair / box at the wall base is wide -> shown as magenta
//        (the real parking wall is the same color in this camera). The faded near part of the orange line in the green-light venue
//        (H 70-90, like the floor) is partly missed. Very thin far lines (1-2 px) are not seen.
//        If false blue appears next to the cable: set BLUE_GROW_DARK_MIN_SAT 80 -> 100. If false blue grows on the floor near a lamp:
//        set BLUE_GROW_LIGHT = false. If a far pillar disappears: lower SPECK_MAX_PIXELS (60 -> 30) or CLEAN_MIN_CORE_PIXELS (12 -> 6).
//
// v4.15: ONLY the blue line changes (red / green / orange / offset are exactly v4.14). Tested offline on the 30 Nov screenshots
//        (scene with NO blue line: v4.14 gave 140-200 false blue px per frame, v4.15 gives 0-7) and on the real blue line of the 19 Nov picture.
//          1) NO MORE "dark blue" rule. 90% of the false blue was the black bumper (raw RGB ~24,32,24): the floor gain lifted it to V 30-43 and
//             its noise passed as dark blue. Now a blue pixel needs corrected V >= 50 (the line is V 70-150 after the floor correction);
//          2) hue starts at 160 (was 140) and S >= 45 (was 26): the greenish floor corner is H 143-148, S 35-47; the real line is H 160-200, S ~85;
//          3) grow step is stricter (hue >= 150, S >= 30) so the weak far end of the line still joins but nothing starts from specks;
//          4) a blue line must COVER its columns (BLUE_MIN_COVER_PCT): scattered patches leave gaps. Reason code LINE_GAPS (8) = "no (gaps)".
//        Illumination: everything is judged on the picture corrected with the white floor of the same frame, and the dark rule (the part that
//        depended on the raw brightness) is gone; tested with brightness x0.6 and x1.4: false blue stays <= 7 px, the real line is kept.
//        If a real blue line is lost: lower BLUE_MIN_SAT (45 -> 38) or BLUE_HUE_LOW (160 -> 155). If false blue returns: raise them.
//
// v4.14: ONLY CHANGE: X_CENTER_OFFSET 0 -> -3. A pillar really centered (0 cm to the side) was reported at -3 cm. At ~47 cm with focal 53.5
//        that is ~3.4 px, so the image center of this camera is about column 77. The line "front strip" (LINE_CENTER_HALF) and PROBE_X follow it.
//        Everything else is exactly v4.13.
//
// v4.13: MERGE of the two 30 Nov versions. Base = v4.12 (dark green pillars, red pillar, blue line: unchanged).
//        From the orange-line version ("v4.11 orange") it takes everything about the ORANGE line:
//          - own floor gains made only from greenish floor samples (orGainR/G/B), own corrected picture (orH/orS/orV);
//          - wider orange (hue up to 70, sat from 90) with the dark-shadow rule, closeOrangeGaps() and growOrange();
//          - findLine() merges the patches of the line inside a band of ORANGE_BAND_ROWS (far strip behind the bumper).
//        The red / green / blue floor gains are still the ones of v4.12 (all floor samples).
//        (Note: the version numbers of the older files overlap: "v4.11" in the v4.12 header is the red-pillar change.)
//
// v4.12: GREEN PILLARS. In the 30 Nov green test pictures the pillar is DARK olive green (H 84-110, S 140-225, V 48-83),
//        much darker than the old GREEN_MIN_VAL 60, so only a lit strip of it was seen (width 8-10 instead of 17-28)
//        or nothing at all. Same recipe as the red pillar of v4.11:
//          1) the green test runs on the FLOOR-CORRECTED picture (all rows);
//          2) two-level green (hysteresis): seeds are bright green (V >= 60, as before) or DARK green with a strict
//             hue/saturation (V >= 44, H 84-112, S >= 160, so the dark bumper / shadows do not fire); weaker pixels
//             (H 84-115, S >= 145, V >= 30 and >= 50% as bright as the green pixel they touch) join them (growColor);
//             small holes are closed (closeColorGaps). The white floor / wall is S ~55-65, so it never joins;
//          3) a green patch narrower than 10 px with its base below row 85 is rejected (dark bumper at the bottom).
//        Limits: very dim light (brightness x0.4) loses the green pillar; a strong warm cast can lose a far one.
//        Red, magenta, orange and the blue line are exactly as in v4.11.
//
// v4.11: RED PILLARS. In the 30 Nov test pictures the red pillar looks brown-orange (H 12-36, S 90-230, V 60-150).
//        Its hue sits right on the red / orange border (27 / 28), so many pixels were thrown away, the pillar had
//        holes (fill 58-72%) and the 75% shape filter rejected it.  Changes:
//          1) the red test now runs on the FLOOR-CORRECTED picture (all rows), so light color and brightness matter less;
//          2) two-level red (hysteresis): STRONG red pixels (same numbers as before) are the seeds; weaker reddish pixels
//             (H up to 40, S >= 90, V >= 40) that touch a red pixel join it (growRed); small holes are closed (closeRedGaps).
//             A weak pixel far from a strong red one never becomes red, so the orange line is not eaten;
//          3) MAX_AHEAD_CM 30 -> 60: the pillars of the test pictures are 32 and 47 cm away by their width.
//        Green, magenta, orange and the blue line are exactly as in v4.10.
//
// v4.10: the BLUE line is judged on a picture whose colors are corrected with the white floor of the same frame
//        (white balance + brightness), so the thresholds keep working when the light changes. The lens corners of
//        the floor (hue 105-135) are no longer blue: the blue hue now starts at 140. Weak edge pixels of a
//        real blue line are added by a small grow step. Red, green, magenta and orange are exactly as in v4.9.
//
// Finds, in every 160x120 picture:
//   - the closest red / green pillar (grid of 2x2 blocks, then exact edges from the real pixels)
//   - the parking wall (red + magenta patch much wider than tall) -> magenta, never a pillar
//   - the ORANGE and the BLUE floor lines (long, thin, floor above, darker than the floor)
// and sends one text line to the Arduino Nano about 10 times a second:
//   $color,x,bottom,correct,blueFound,blueRow,seq,width,distCm,latCm,orangeFound,orangeRow,blueCenterRow,orangeCenterRow
//
// Pillars: a patch whose BASE (lowest row) is above IGNORE_TOP_ROWS is ignored; a patch whose base is on or below
// that row is kept whole, including the part above the row.
// Lines: searched only from LINE_TOP_ROW down.
// =====================================================================

#include "esp_camera.h"

// ---------- Camera pins (emakefun ESP32S3-CAM) ----------
#define PWDN_GPIO_NUM   -1
#define RESET_GPIO_NUM  -1
#define XCLK_GPIO_NUM   15
#define SIOD_GPIO_NUM    4
#define SIOC_GPIO_NUM    5
#define Y9_GPIO_NUM     16
#define Y8_GPIO_NUM     17
#define Y7_GPIO_NUM     18
#define Y6_GPIO_NUM     12
#define Y5_GPIO_NUM     10
#define Y4_GPIO_NUM      8
#define Y3_GPIO_NUM      9
#define Y2_GPIO_NUM     11
#define VSYNC_GPIO_NUM   6
#define HREF_GPIO_NUM    7
#define PCLK_GPIO_NUM   13

const int XCLK_FREQ_HZ = 20000000;   // v4.19 (was 10 MHz): sensor clock x2 = more frames per second. If the camera does not start, use 16000000

// ---------- Link to the Nano ----------
const int  NANO_TX_PIN  = 43;
const int  NANO_RX_PIN  = -1;
const long NANO_BAUD    = 115200;
const bool STREAM_TO_PC = false;          // true = also send pictures to the calibration viewer
const unsigned long STREAM_EVERY_MS = 1;

// ---------- Image ----------
const int W = 160;
const int H = 120;
const bool MIRROR_HORIZONTAL = false;
const bool FLIP_VERTICAL     = false;

// ---------- Real-world sizes ----------
const float FOCAL_GREEN_PX = 47.5;   // green pillars
const float FOCAL_RED_PX   = 53.5;   // red pillars: recalibrated 30 Nov (23.5 cm real, 12 px wide -> ~53.5)
const float PILLAR_CM   = 5.0;
const float SAFE_LAT_CM = 17.0;
const int   X_CENTER_OFFSET = -3;   // v4.14 (was 0): a pillar really centered showed -3 cm side at ~47 cm -> its center is ~3 px left of column 80. To retune: put the pillar dead ahead, read its x in the Nano line, and use that x here

// ---------- Vision switches ----------
const bool          LOCK_CAMERA    = true;
const unsigned long LOCK_AFTER_MS  = 5000;

// 2) Blocks
const int  BLOCK            = 2;
const int  BLOCK_MIN_PIXELS = 4;     // green block needs all 4 pixels (removes the green speckles of the wall and floor edges)
const int  RED_BLOCK_MIN_PIXELS = 2;
const int  MIN_BLOCKS       = 6;     // a pillar patch needs at least this many blocks
const int  COL_MIN_PIXELS   = 4;     // v4.11 (was 2): thin 1-2 px specks on the dark wall-base stripe must not widen a pillar
const int  GAP_FILL         = 2;
const int  BLOB_GAP_BLOCKS  = 1;

// 3) Time filter
const bool USE_TIME_FILTER  = true;
const int  HISTORY          = 4;
const int  ON_NEED          = 2;
const int  OFF_NEED         = 3;

// 4) Plausibility
const bool USE_PLAUSIBILITY = true;
const int  MIN_AHEAD_CM     = 5;
const int  MAX_AHEAD_CM     = 40;       // v4.11 (was 30): the test pillars are 32 and 47 cm away by their width
const int  MAX_SIDE_CM      = 70;
const bool USE_SHAPE_FILTER = true;
const int  MIN_FILL_PERCENT = 75;
const bool REJECT_AT_EDGE   = true;

// 5) Lens correction
const bool LENS_CORRECTION  = true;

// 6) Lines
const int  AE_LEVEL          = 0;
const int  ORANGE_CONTRAST_V = 15;
const int  BLUE_CONTRAST_V   = 10;   // was 0: the blue line must be darker than the floor above it (like orange)
const bool USE_LINE_FILTER   = true;
const bool USE_GREEN_CONTRAST = true;  // v4.17: compare a line with the floor on the GREEN channel (an orange line in warm light is as bright as the floor in V = max(R,G,B), but much darker in G)
const int  LINE_CONF_MAX     = 3;
const int  LINE_CONF_ON      = 2;

// ---------- Colors (HSV) ----------
const int RED_HUE_LOW    = 345;
const int RED_HUE_HIGH   = 27;
const int RED_MIN_SAT    = 140;      // was 115 (red pillar measured S 160-255)
const int RED_MIN_VAL    = 50;       // v4.11 (was 65): a pillar in shadow is V ~55-90; the wall-base shadow stripe is V <= 40-48
// v4.11: weak red (hysteresis). A weaker reddish pixel joins the pillar only if it touches a strong red pixel.
// The pillar of the test pictures has H 12-36 (mode 30), so the weak band goes to 40; the orange line is H 28-58.
const int RED_GROW_HUE_LOW  = 340;
const int RED_GROW_HUE_HIGH = 40;
const int RED_GROW_MIN_SAT  = 90;
const int RED_GROW_MIN_VAL  = 40;
const int RED_GROW_REL_PCT  = 50;   // a weak pixel must be at least this % as bright as the brightest red pixel it touches
                                    // (the dark shadow stripe at the wall base is H 24-36, S 200, V 40-48: next to a lit pillar it is < 50%)
const int RED_GROW_PASSES   = 3;
const int RED_FILL_NEIGHBORS = 5;   // an empty pixel with this many red neighbors (of 8) becomes red
const int RED_FILL_PASSES   = 2;
const int RED_FILL_MIN_VAL  = 25;

// v4.18: range that is NEVER red (measured on the false red patch: H 341-30, S 80-165, V 42-145). It crosses 0 in H: uses inHue.
const bool RED_EXCLUDE_ON    = true;   // false = exclusion off
const int  RED_EXCL_HUE_LOW  = 341;
const int  RED_EXCL_HUE_HIGH = 30;
const int  RED_EXCL_MIN_SAT  = 80;
const int  RED_EXCL_MAX_SAT  = 165;    // real pillar overlaps at S 160-165 (H <= 30): if it loses width, use 159
const int  RED_EXCL_MIN_VAL  = 42;
const int  RED_EXCL_MAX_VAL  = 145;

const bool USE_WALL_BY_SHAPE   = true;
const int  WALL_MIN_ASPECT_X10 = 12;

const int GREEN_HUE_LOW  = 82;
const int GREEN_HUE_HIGH = 150;
const int GREEN_MIN_SAT  = 150;
const int GREEN_MIN_VAL  = 44;       // v4.12 (was 60): the test pillar is V 48-83 (floor-corrected)
const int GREEN_BRIGHT_VAL = 60;
const int GREEN_DARK_HUE_LOW = 84, GREEN_DARK_HUE_HIGH = 112, GREEN_DARK_MIN_SAT = 160;
const int GREEN_GROW_HUE_LOW  = 84;
const int GREEN_GROW_HUE_HIGH = 115;
const int GREEN_GROW_MIN_SAT  = 145;  // white floor / wall is S ~55-65 (v4.17 tested 130: +1% pillar pixels but 2x false green pillars when the light changes -> kept 145)
const int GREEN_GROW_MIN_VAL  = 30;
const int GREEN_GROW_REL_PCT  = 50;
const int GREEN_GROW_PASSES   = 4;
const int GREEN_FILL_NEIGHBORS = 5;
const int GREEN_FILL_PASSES   = 2;
const int GREEN_FILL_MIN_VAL  = 20;

// ORANGE LINE (v4.11): applied to the FLOOR-CORRECTED picture (gains from the greenish floor samples only).
// v4.9 used H 28-58, S >= 115, V >= 40 on the raw picture and only the biggest patch: the far brown strip was lost.
const int ORANGE_HUE_LOW  = 28;
const int ORANGE_HUE_HIGH = 70;      // was 58 (the far strip is tan: H 55-70)
const int ORANGE_MIN_SAT  = 90;      // was 115
const int ORANGE_MIN_VAL  = 56;      // was 40: the shadow of the bumper is V 30-45
const int ORANGE_DARK_VAL = 90;      // a pixel darker than this must be saturated (shadow edges are S ~ 60-110) ...
const int ORANGE_DARK_SAT = 120;     // ... at least this much (the dark tail of the line is S 140-190)
const bool ORANGE_FILL_HOLES     = true;
const int  ORANGE_FILL_NEIGHBORS = 5;
const int  ORANGE_FILL_PASSES    = 2;
const int  ORANGE_FILL_MIN_VAL   = 24;
const int  ORANGE_FILL_MAX_VAL   = 200;
const int  ORANGE_GROW_PASSES    = 10;
const int  ORANGE_GROW_HUE_LOW   = 26;
const int  ORANGE_GROW_HUE_HIGH  = 76;
const int  ORANGE_GROW_MIN_SAT   = 70;   // v4.17 (was 78): the faded tan part of the line is S 70-78
const int  ORANGE_GROW_MIN_VAL   = 60;   // v4.17 (was 46): the dark cable / bumper next to the line in warm light is V 46-58
const int  ORANGE_GROW_MAX_VAL   = 215;
const int  ORANGE_GROW_REL_PCT   = 60;   // v4.17: a weak pixel must be at least this % as bright as the orange pixel it touches

// BLUE LINE: these numbers are applied to the picture corrected with the LINE floor gains (blH / blS / blV, v4.17).
// The real line measured H 160-200 (dark steel blue); the floor corners of the lens are H 105-148.
const int BLUE_HUE_LOW    = 160;     // v4.15 (was 140): the floor corner is H 143-148, the real line H 160-200
const int BLUE_HUE_HIGH   = 230;
const int BLUE_MIN_SAT    = 45;      // v4.15 (was 26): floor corner S 35-47, real line S ~85
const int BLUE_MAX_SAT    = 255;
const int BLUE_MIN_VAL    = 50;      // v4.15 (was 44)
const int BLUE_MAX_VAL    = 200;     // was 135: the hue limit now protects the floor, so bright parts of the line are allowed
const bool BLUE_FILL_HOLES   = true;
const int  BLUE_MIN_COVER_PCT    = 65;   // v4.15: % of the columns of the blue box that must contain blue (a real line is continuous)
const int  BLUE_FILL_NEIGHBORS = 5;  // was 4
const int  BLUE_FILL_PASSES  = 2;
const int  BLUE_FILL_MIN_VAL = 24;
const int  BLUE_FILL_MAX_VAL = 170;
// Grow: pixels next to a blue pixel that are weaker (but still bluish) join the line. Only edges of real lines grow.
const int  BLUE_GROW_PASSES   = 6;     // v4.17 (was 3): the shadow / glare part of a line is wider than 3 px
const int  BLUE_GROW_HUE_LOW  = 150;   // v4.15 (was 130)
const int  BLUE_GROW_HUE_HIGH = 280;   // v4.17 (was BLUE_HUE_HIGH 230): the line in shadow turns purple (H 230-280)
const int  BLUE_GROW_MIN_SAT  = 30;    // v4.15 (was 25)
const int  BLUE_GROW_MIN_VAL  = 35;
const int  BLUE_GROW_MAX_VAL  = 185;
// v4.17: the line IN SHADOW (dark navy / purple, H 180-280, S >= 80, V 22-50). Only by growing, never as a seed.
const int  BLUE_GROW_DARK_HUE_LOW = 180;
const int  BLUE_GROW_DARK_MIN_SAT = 80;   // the black bumper / cable is S < 60 after the correction
const int  BLUE_GROW_DARK_MIN_VAL = 22;
// v4.17: the line UNDER LAMP GLARE (pale blue, H 150-210, S 20-45, V >= 100). Only by growing, never as a seed.
const bool BLUE_GROW_LIGHT          = true;
const int  BLUE_GROW_LIGHT_HUE_LOW  = 150;
const int  BLUE_GROW_LIGHT_HUE_HIGH = 210;
const int  BLUE_GROW_LIGHT_MIN_SAT  = 20;
const int  BLUE_GROW_LIGHT_MIN_VAL  = 100;

// FLOOR REFERENCE: the brightest 40% of a grid of samples in the lower part of the picture is the white floor.
// Its median color is scaled to FLOOR_CANON (the floor color of the 30 Nov test pictures).
const int FLOOR_REF_ROW0      = 76;
const int FLOOR_REF_ROW1      = 118;
const int FLOOR_REF_STEP      = 2;
const int FLOOR_REF_PERCENT   = 60;   // samples darker than this percentile are ignored (shadows, bumper, lines)
const int FLOOR_CANON_R       = 159;
const int FLOOR_CANON_G       = 180;
const int FLOOR_CANON_B       = 142;
const int GAIN_MIN_X256       = 154;  // 0.6
const int GAIN_MAX_X256       = 512;  // 2.0 (v4.11, was 1.7: a dim venue needs more gain)
const int GAIN_ACCEPT_MIN_X256 = 128; // a measured gain outside 0.5 .. 2.6 (v4.11; was 2.0), or with a spread above 1.45, means the lower
const int GAIN_ACCEPT_MAX_X256 = 666; // part of the picture is not floor: the last good gains are kept
const int GAIN_MAX_SPREAD_PCT  = 145; // PILLAR gains (red / green): unchanged
const int LINE_GAIN_MAX_SPREAD_PCT = 230;  // v4.17: LINE gains (blue / orange). The warm-light floor (192,184,96) needs a spread of 1.78 (2.2 with a +-10% warmer light)
const int LINE_GAIN_MAX_X256       = 666;  // v4.17: line gains may go up to 2.6 (a dim warm venue needs blue x2.4)

const int MAGENTA_HUE_LOW  = 328;
const int MAGENTA_HUE_HIGH = 353;
const int MAGENTA_MIN_SAT  = 84;
const int MAGENTA_MIN_VAL  = 84;
const int MAGENTA_TO_ORANGE_PASSES = 4;   // v4.17: a pink stripe on the far edge of an orange line (warm light) becomes orange

// ---------- Pillar search ----------
const int RED_MIN_PIXELS   = 8;
const int GREEN_MIN_PIXELS = 12;     // was 8
const int IGNORE_TOP_ROWS  = 58;     // a pillar whose base (lowest row) is above this row is ignored; a base on or below it is kept whole
const int BOTTOM_TOL       = 14;
// v4.17: cleaning of the red / green colors before the blocks (nothing that can never be a pillar is shown or kept)
const bool CLEAN_PILLAR_COLORS   = true;
const int  SPECK_MAX_PIXELS      = 60;   // a red / green patch with fewer pixels than this is noise (dark wall base, cable, furniture)
const int  CLEAN_MIN_FILL_PCT    = 30;   // a red / green patch that fills less than this % of its box is texture (wall corner, bookcase)
const bool CLEAN_THIN_PARTS      = true; // a red / green patch made only of parts thinner than 3 px (specks along a cable) is erased ...
const int  CLEAN_MIN_CORE_PIXELS = 12;   // ... it needs at least this many pixels whose whole 3x3 square is of its color

// ---------- Floor lines ----------
const int LINE_TOP_ROW     = 70;
const int ORANGE_MIN_PIXELS = 13;
const bool ORANGE_MERGE_PATCHES   = true;    // v4.11 (was false: only the biggest patch)
const int  ORANGE_PATCH_MIN_PIXELS = 20;
const int  ORANGE_BAND_ROWS       = 5;       // a patch whose rows are further than this from the biggest patch is not the line
const int BLUE_MIN_PIXELS   = 30;    // v4.10 (was 13); the far line of the test pictures has ~250 pixels
const bool BLUE_MERGE_PATCHES   = true;
const int  BLUE_PATCH_MIN_PIXELS = 30;   // v4.10 (was 20): small blue specks are ignored
const int LINE_ROW_MIN     = 3;
const int LINE_MIN_LENGTH  = 20;
const int LINE_MAX_THICK   = 20;
const int LINE_MAX_PIXELS     = 3600; // v4.17: the biggest real line patch in the 473 pictures is ~3000 px; a bigger one is the floor seen in a wrong light
const int LINE_MAX_THICK_EDGE = 60;  // v4.17: a line patch cut by the bottom edge of the picture (line very close, in a corner) is a wide triangle
const int LINE_CENTER_HALF = 5;
const int LINE_COL_MIN     = 1;
const int ABOVE_FROM        = 2;
const int ABOVE_TO          = 3;
const int FLOOR_MIN_VAL     = 70;
const int ABOVE_MIN_PERCENT = 60;    // orange line
const int BLUE_ABOVE_MIN_PERCENT = 50;   // was 35 (blue corners have wall above them)
const int ABOVE_MIN_COLS    = 5;
const int PROBE_X       = W / 2 + X_CENTER_OFFSET;
const int PROBE_NEAR_Y  = 85;
const int PROBE_LOW_Y   = 114;
const int PROBE_HALF_W  = 3;
const int PROBE_HALF_H  = 1;
const unsigned long STATUS_EVERY_MS = 500;

// ---------- Working area ----------
const int AREA_TOP = 0;
const int AREA_H   = H - AREA_TOP;
static_assert(LINE_TOP_ROW >= AREA_TOP && LINE_TOP_ROW < H, "LINE_TOP_ROW must be inside the picture");

const int BW = W / BLOCK;
const int BH = AREA_H / BLOCK;

const uint8_t C_NONE = 0, C_RED = 1, C_GREEN = 2, C_MAGENTA = 3, C_BLUE = 4, C_ORANGE = 5;

uint8_t  *code;
uint8_t  *seen;
uint32_t *queue;
uint32_t *mergedQ;
uint8_t  *maskPacked;
uint8_t  *valueMap;
uint8_t  *greenMap;   // v4.17: raw green channel, for the 'darker than the floor' test of the lines
uint16_t *normH;      // HSV of the floor-corrected picture with the PILLAR gains (all rows): red and green pillars
uint8_t  *normS;
uint8_t  *normV;
uint16_t *blH;        // v4.17: HSV of the picture corrected with the LINE gains (rows from LINE_TOP_ROW down): blue line
uint8_t  *blS;
uint8_t  *blV;
uint16_t *orH;        // HSV of the picture corrected for the ORANGE line (rows from LINE_TOP_ROW down)
uint8_t  *orS;
uint8_t  *orV;
uint8_t  *pick;
uint8_t  *lineMask;
int colTop[W], colBottom[W], colCount[W];
int rowCount[H];

uint8_t  blockCode[BW * BH];
uint8_t  blockSeen[BW * BH];
uint16_t blockQueue[BW * BH];

struct Pillar {
  bool found;
  uint8_t color;
  int left, right, top, bottom;
  int count;
  long sumX;
  bool wasSplit;
};

const uint8_t LINE_OK = 0, LINE_NONE = 1, LINE_FEW = 2, LINE_SHORT = 3, LINE_THICK = 4, LINE_WALL = 5, LINE_FLAT = 6, LINE_WAIT = 7, LINE_GAPS = 8;
struct LineInfo {
  bool found;
  int lowest;
  int centerRow;
  int count;
  int length;
  int thick;
  uint8_t reason;
  int aboveFloor;
  int aboveChecked;
  int contrast;
};

struct LineTrack {
  int conf;
  LineInfo last;
};
LineTrack orangeTrack = {}, blueTrack = {};

uint8_t history[HISTORY];
int     historyPos = 0;
uint8_t confirmedColor = C_NONE;
Pillar  lastSeen[3];

bool cameraLocked = false;
unsigned long bootMs = 0;
unsigned long seq = 0;
unsigned long lastStream = 0, lastStatus = 0, fpsStart = 0;
int framesThisPeriod = 0;
float cameraFps = 0;

// floor-correction gains (x256) for R, G, B
int gainR = 256, gainG = 256, gainB = 256;           // floor gains for the red / green pillars (all floor samples, spread <= 1.45)
int orGainR = 256, orGainG = 256, orGainB = 256;     // floor gains for the orange line (greenish samples only, spread <= 2.30)
int blGainR = 256, blGainG = 256, blGainB = 256;     // v4.17: floor gains for the blue line (all floor samples, spread <= 2.30)

// ---------- Color math ----------
void readPixel(const uint8_t *buf, int x, int y, int &r, int &g, int &b) {
  int i = (y * W + x) * 2;
  uint16_t p = (buf[i] << 8) | buf[i + 1];
  r = ((p >> 11) & 0x1F) << 3;
  g = ((p >> 5)  & 0x3F) << 2;
  b = ( p        & 0x1F) << 3;
}

void rgbToHsv(int r, int g, int b, int &h, int &s, int &v) {
  int maxC = max(r, max(g, b));
  int minC = min(r, min(g, b));
  int delta = maxC - minC;
  v = maxC;
  s = (maxC == 0) ? 0 : (delta * 255) / maxC;
  if (delta == 0) { h = 0; return; }
  if (maxC == r)      h = 60 * (g - b) / delta;
  else if (maxC == g) h = 60 * (b - r) / delta + 120;
  else                h = 60 * (r - g) / delta + 240;
  if (h < 0) h += 360;
}

bool inHue(int h, int lo, int hi) {
  return lo <= hi ? (h >= lo && h <= hi) : (h >= lo || h <= hi);
}

// v4.18: the range that is never red (crosses H = 0, so it uses inHue)
bool inRedExclusion(int h, int s, int v) {
  return RED_EXCLUDE_ON && inHue(h, RED_EXCL_HUE_LOW, RED_EXCL_HUE_HIGH) &&
         s >= RED_EXCL_MIN_SAT && s <= RED_EXCL_MAX_SAT && v >= RED_EXCL_MIN_VAL && v <= RED_EXCL_MAX_VAL;
}

bool isRed(int h, int s, int v) {
  if (inRedExclusion(h, s, v)) return false;
  return inHue(h, RED_HUE_LOW, RED_HUE_HIGH) && s >= RED_MIN_SAT && v >= RED_MIN_VAL;
}
bool isGreen(int h, int s, int v) {
  if (v >= GREEN_BRIGHT_VAL) return h >= GREEN_HUE_LOW && h <= GREEN_HUE_HIGH && s >= GREEN_MIN_SAT;
  // dark olive pillar: stricter hue/saturation so dark bumper / shadows do not fire
  return v >= GREEN_MIN_VAL && h >= GREEN_DARK_HUE_LOW && h <= GREEN_DARK_HUE_HIGH && s >= GREEN_DARK_MIN_SAT;
}
bool isMagenta(int h, int s, int v) { return inHue(h, MAGENTA_HUE_LOW, MAGENTA_HUE_HIGH) && s >= MAGENTA_MIN_SAT && v >= MAGENTA_MIN_VAL; }
bool isOrange(int h, int s, int v) {   // on the floor-corrected picture
  if (h < ORANGE_HUE_LOW || h > ORANGE_HUE_HIGH || s < ORANGE_MIN_SAT || v < ORANGE_MIN_VAL) return false;
  return !(v < ORANGE_DARK_VAL && s < ORANGE_DARK_SAT);
}
bool isBlue(int h, int s, int v) {
  if (s < BLUE_MIN_SAT || s > BLUE_MAX_SAT || h > BLUE_HUE_HIGH) return false;
  // v4.15: no dark rule any more (it only fired on the black bumper / noise)
  return v >= BLUE_MIN_VAL && v <= BLUE_MAX_VAL && h >= BLUE_HUE_LOW;
}

// Measures the white floor in the lower part of the picture and sets the gains that bring it to FLOOR_CANON.
// This makes the colors independent of the white balance and of the exposure of the moment.
// Uses a grid of samples; the brightest (100 - FLOOR_REF_PERCENT)% of them are taken as floor, and the median of
// each channel of those samples is the floor color. v4.17: maxSpreadPct = biggest gain / smallest gain allowed (x100), maxGain = biggest gain (x256).
void updateFloorGains(const uint8_t *buf, bool greenishOnly, int &gR, int &gG, int &gB, int maxSpreadPct, int maxGain) {
  uint16_t histV[256];
  memset(histV, 0, sizeof(histV));
  int total = 0;
  for (int y = FLOOR_REF_ROW0; y <= FLOOR_REF_ROW1; y += FLOOR_REF_STEP)
    for (int x = 0; x < W; x += FLOOR_REF_STEP) {
      int r, g, b;
      readPixel(buf, x, y, r, g, b);
      if (greenishOnly && (g < r || g < b)) continue;   // orange / brown / blue samples are not floor
      histV[max(r, max(g, b))]++;
      total++;
    }
  if (total < (greenishOnly ? 20 : 1)) return;
  int need = total * (100 - FLOOR_REF_PERCENT) / 100;
  int thr = 255, cum = 0;
  for (int t = 255; t >= 0; t--) {
    cum += histV[t];
    if (cum >= need) { thr = t; break; }
  }
  uint16_t histC[3][256];
  memset(histC, 0, sizeof(histC));
  int selected = 0;
  for (int y = FLOOR_REF_ROW0; y <= FLOOR_REF_ROW1; y += FLOOR_REF_STEP)
    for (int x = 0; x < W; x += FLOOR_REF_STEP) {
      int r, g, b;
      readPixel(buf, x, y, r, g, b);
      if (greenishOnly && (g < r || g < b)) continue;
      if (max(r, max(g, b)) < thr) continue;
      histC[0][r]++; histC[1][g]++; histC[2][b]++;
      selected++;
    }
  if (selected == 0) return;
  int med[3];
  for (int ch = 0; ch < 3; ch++) {
    int acc = 0, target = (selected + 1) / 2;
    med[ch] = 255;
    for (int t = 0; t < 256; t++) {
      acc += histC[ch][t];
      if (acc >= target) { med[ch] = t; break; }
    }
    if (med[ch] < 1) med[ch] = 1;
  }
  int raw[3] = { (FLOOR_CANON_R * 256 + med[0] / 2) / med[0],
                 (FLOOR_CANON_G * 256 + med[1] / 2) / med[1],
                 (FLOOR_CANON_B * 256 + med[2] / 2) / med[2] };
  int lo = min(raw[0], min(raw[1], raw[2]));
  int hi = max(raw[0], max(raw[1], raw[2]));
  if (lo < GAIN_ACCEPT_MIN_X256 || hi > GAIN_ACCEPT_MAX_X256 || hi * 100 > lo * maxSpreadPct) return;   // not floor: keep the last gains
  gR = constrain(raw[0], GAIN_MIN_X256, maxGain);
  gG = constrain(raw[1], GAIN_MIN_X256, maxGain);
  gB = constrain(raw[2], GAIN_MIN_X256, maxGain);
}

// One code per pixel. Order (first match wins): red, green, magenta, orange, blue.
// RED and GREEN use the pillar gains (all rows). BLUE uses the line gains (v4.17) and ORANGE its own gains (greenish samples),
// both only from LINE_TOP_ROW down. Magenta uses the raw colors.
void buildCodeMap(const uint8_t *buf) {
  updateFloorGains(buf, false, gainR, gainG, gainB, GAIN_MAX_SPREAD_PCT, GAIN_MAX_X256);
  updateFloorGains(buf, false, blGainR, blGainG, blGainB, LINE_GAIN_MAX_SPREAD_PCT, LINE_GAIN_MAX_X256);
  updateFloorGains(buf, true, orGainR, orGainG, orGainB, LINE_GAIN_MAX_SPREAD_PCT, LINE_GAIN_MAX_X256);
  const int lineFirstAy = LINE_TOP_ROW - AREA_TOP;
  for (int ay = 0; ay < AREA_H; ay++) {
    int y = AREA_TOP + ay;
    const bool lineRow = ay >= lineFirstAy;
    for (int x = 0; x < W; x++) {
      int r, g, b, h, s, v;
      readPixel(buf, x, y, r, g, b);
      rgbToHsv(r, g, b, h, s, v);
      int nr = min(255, (r * gainR) >> 8), ng = min(255, (g * gainG) >> 8), nb = min(255, (b * gainB) >> 8);
      int nh, ns, nv;
      rgbToHsv(nr, ng, nb, nh, ns, nv);
      int i = ay * W + x;
      normH[i] = (uint16_t)nh; normS[i] = (uint8_t)ns; normV[i] = (uint8_t)nv;
      if (lineRow) {
        int qr = min(255, (r * orGainR) >> 8), qg = min(255, (g * orGainG) >> 8), qb = min(255, (b * orGainB) >> 8);
        int oh, os, ov;
        rgbToHsv(qr, qg, qb, oh, os, ov);
        orH[i] = (uint16_t)oh; orS[i] = (uint8_t)os; orV[i] = (uint8_t)ov;
        int br = min(255, (r * blGainR) >> 8), bg = min(255, (g * blGainG) >> 8), bb = min(255, (b * blGainB) >> 8);
        int bh, bs, bv;
        rgbToHsv(br, bg, bb, bh, bs, bv);
        blH[i] = (uint16_t)bh; blS[i] = (uint8_t)bs; blV[i] = (uint8_t)bv;
      }
      uint8_t c = C_NONE;
      if (isRed(nh, ns, nv))        c = C_RED;
      else if (isGreen(nh, ns, nv)) c = C_GREEN;
      else if (isMagenta(h, s, v) && !inRedExclusion(h, s, v)) c = C_MAGENTA;   // v4.18: the excluded range is not magenta either
      else if (lineRow && isOrange(orH[i], orS[i], orV[i])) c = C_ORANGE;
      else if (lineRow && isBlue(blH[i], blS[i], blV[i])) c = C_BLUE;
      code[i] = c;
      valueMap[i] = (uint8_t)v;
      greenMap[i] = (uint8_t)g;
    }
  }
}

bool isWeakRed(int h, int s, int v) {
  if (inRedExclusion(h, s, v)) return false;   // v4.18
  return inHue(h, RED_GROW_HUE_LOW, RED_GROW_HUE_HIGH) && s >= RED_GROW_MIN_SAT && v >= RED_GROW_MIN_VAL;
}
bool isWeakGreen(int h, int s, int v) {
  return h >= GREEN_GROW_HUE_LOW && h <= GREEN_GROW_HUE_HIGH && s >= GREEN_GROW_MIN_SAT && v >= GREEN_GROW_MIN_VAL;
}

// Weak pixels of the pillar color (the dark / brown / shadowed parts of a pillar) that touch a strong pixel of that color
// and are not much darker than it become part of it. Only the edges of real patches grow, a few pixels each time;
// far from strong pixels of that color nothing changes.
void growColor(uint8_t color, bool (*isWeak)(int, int, int), int relPct, int passes) {
  for (int pass = 0; pass < passes; pass++) {
    memset(seen, 0, AREA_H * W);
    bool any = false;
    for (int ay = 0; ay < AREA_H; ay++) {
      for (int x = 0; x < W; x++) {
        int i = ay * W + x;
        uint8_t c = code[i];
        if (c != C_NONE && c != C_ORANGE) continue;
        if (!isWeak(normH[i], normS[i], normV[i])) continue;
        int brightest = 0;                         // V of the brightest pixel of this color among the 8 neighbors (0 = none)
        for (int dy = -1; dy <= 1; dy++) {
          int ny = ay + dy;
          if (ny < 0 || ny >= AREA_H) continue;
          for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx;
            if ((dx == 0 && dy == 0) || nx < 0 || nx >= W) continue;
            int j = ny * W + nx;
            if (code[j] == color && normV[j] > brightest) brightest = normV[j];
          }
        }
        if (brightest > 0 && normV[i] * 100 >= relPct * brightest) { seen[i] = 1; any = true; }
      }
    }
    if (!any) break;
    for (int i = 0; i < AREA_H * W; i++) if (seen[i]) code[i] = color;
  }
}

// Fills the small holes inside a patch of the color (an empty pixel with most neighbors of the color; not black).
void closeColorGaps(uint8_t color, int neighbors, int passes, int minV) {
  for (int pass = 0; pass < passes; pass++) {
    memset(seen, 0, AREA_H * W);
    for (int ay = 1; ay < AREA_H - 1; ay++) {
      for (int x = 1; x < W - 1; x++) {
        int i = ay * W + x;
        uint8_t c = code[i];
        if (c != C_NONE && c != C_ORANGE) continue;
        if (normV[i] < minV) continue;
        if (color == C_RED && inRedExclusion(normH[i], normS[i], normV[i])) continue;   // v4.18: never refill the excluded range as red
        int n = 0;
        n += (code[i - W - 1] == color) + (code[i - W] == color) + (code[i - W + 1] == color);
        n += (code[i - 1] == color) + (code[i + 1] == color);
        n += (code[i + W - 1] == color) + (code[i + W] == color) + (code[i + W + 1] == color);
        if (n >= neighbors) seen[i] = 1;
      }
    }
    for (int i = 0; i < AREA_H * W; i++) if (seen[i]) code[i] = color;
  }
}

// v4.17: a weak blue pixel is one of: the normal weak edge of the line, the line in shadow (dark navy / purple),
// or the line under lamp glare (pale blue). It only becomes blue if it touches a blue pixel (growBlue).
bool isWeakBlue(int h, int s, int v) {
  if (h >= BLUE_GROW_HUE_LOW && h <= BLUE_GROW_HUE_HIGH && s >= BLUE_GROW_MIN_SAT && v >= BLUE_GROW_MIN_VAL && v <= BLUE_GROW_MAX_VAL) return true;
  if (h >= BLUE_GROW_DARK_HUE_LOW && h <= BLUE_GROW_HUE_HIGH && s >= BLUE_GROW_DARK_MIN_SAT && v >= BLUE_GROW_DARK_MIN_VAL && v < BLUE_MIN_VAL) return true;
  if (BLUE_GROW_LIGHT && h >= BLUE_GROW_LIGHT_HUE_LOW && h <= BLUE_GROW_LIGHT_HUE_HIGH && s >= BLUE_GROW_LIGHT_MIN_SAT &&
      v >= BLUE_GROW_LIGHT_MIN_VAL && v <= BLUE_GROW_MAX_VAL) return true;
  return false;
}

// Weak bluish pixels next to a blue pixel join it (edges, shadow and glare parts of the real line).
void growBlue() {
  const int firstRow = LINE_TOP_ROW - AREA_TOP;
  for (int pass = 0; pass < BLUE_GROW_PASSES; pass++) {
    memset(seen, 0, AREA_H * W);
    bool any = false;
    for (int ay = firstRow; ay < AREA_H; ay++) {
      for (int x = 0; x < W; x++) {
        int i = ay * W + x;
        if (code[i] != C_NONE) continue;
        if (!isWeakBlue(blH[i], blS[i], blV[i])) continue;
        bool touchesBlue = false;
        for (int dy = -1; dy <= 1 && !touchesBlue; dy++) {
          int ny = ay + dy;
          if (ny < 0 || ny >= AREA_H) continue;
          for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx;
            if ((dx == 0 && dy == 0) || nx < 0 || nx >= W) continue;
            if (code[ny * W + nx] == C_BLUE) { touchesBlue = true; break; }
          }
        }
        if (touchesBlue) { seen[i] = 1; any = true; }
      }
    }
    if (!any) break;
    for (int i = firstRow * W; i < AREA_H * W; i++) if (seen[i]) code[i] = C_BLUE;
  }
}

// Fills small holes inside the blue line (empty pixels between blue pixels, not black cable, not bright floor).
void closeBlueGaps() {
  if (!BLUE_FILL_HOLES) return;
  for (int pass = 0; pass < BLUE_FILL_PASSES; pass++) {
    memset(seen, 0, AREA_H * W);
    for (int ay = max(1, LINE_TOP_ROW - AREA_TOP); ay < AREA_H - 1; ay++) {
      for (int x = 1; x < W - 1; x++) {
        int i = ay * W + x;
        if (code[i] != C_NONE) continue;
        int v = blV[i];
        if (v < BLUE_FILL_MIN_VAL || v > BLUE_FILL_MAX_VAL) continue;
        int n = 0;
        n += (code[i - W - 1] == C_BLUE) + (code[i - W] == C_BLUE) + (code[i - W + 1] == C_BLUE);
        n += (code[i - 1] == C_BLUE) + (code[i + 1] == C_BLUE);
        n += (code[i + W - 1] == C_BLUE) + (code[i + W] == C_BLUE) + (code[i + W + 1] == C_BLUE);
        if (n >= BLUE_FILL_NEIGHBORS) seen[i] = 1;
      }
    }
    for (int i = 0; i < AREA_H * W; i++) if (seen[i]) code[i] = C_BLUE;
  }
}

// Fills small holes inside the orange line (same idea as closeBlueGaps, on the orange-corrected value).
void closeOrangeGaps() {
  if (!ORANGE_FILL_HOLES) return;
  for (int pass = 0; pass < ORANGE_FILL_PASSES; pass++) {
    memset(seen, 0, AREA_H * W);
    for (int ay = max(1, LINE_TOP_ROW - AREA_TOP); ay < AREA_H - 1; ay++) {
      for (int x = 1; x < W - 1; x++) {
        int i = ay * W + x;
        if (code[i] != C_NONE) continue;
        int v = orV[i];
        if (v < ORANGE_FILL_MIN_VAL || v > ORANGE_FILL_MAX_VAL) continue;
        if (v < ORANGE_DARK_VAL && orS[i] < ORANGE_DARK_SAT) continue;   // shadow
        int n = 0;
        n += (code[i - W - 1] == C_ORANGE) + (code[i - W] == C_ORANGE) + (code[i - W + 1] == C_ORANGE);
        n += (code[i - 1] == C_ORANGE) + (code[i + 1] == C_ORANGE);
        n += (code[i + W - 1] == C_ORANGE) + (code[i + W] == C_ORANGE) + (code[i + W + 1] == C_ORANGE);
        if (n >= ORANGE_FILL_NEIGHBORS) seen[i] = 1;
      }
    }
    for (int i = 0; i < AREA_H * W; i++) if (seen[i]) code[i] = C_ORANGE;
  }
}

// Weaker brownish / tan pixels next to an orange pixel join the line (the far strip and the edges of the line).
// Floor pixels are greener (H > 80 after the floor correction), shadows are excluded by the dark rule.
void growOrange() {
  const int firstRow = LINE_TOP_ROW - AREA_TOP;
  for (int pass = 0; pass < ORANGE_GROW_PASSES; pass++) {
    memset(seen, 0, AREA_H * W);
    bool any = false;
    for (int ay = firstRow; ay < AREA_H; ay++) {
      for (int x = 0; x < W; x++) {
        int i = ay * W + x;
        if (code[i] != C_NONE) continue;
        int h = orH[i], s = orS[i], v = orV[i];
        if (h < ORANGE_GROW_HUE_LOW || h > ORANGE_GROW_HUE_HIGH || s < ORANGE_GROW_MIN_SAT || v < ORANGE_GROW_MIN_VAL || v > ORANGE_GROW_MAX_VAL) continue;
        if (v < ORANGE_DARK_VAL && s < ORANGE_DARK_SAT) continue;
        int brightest = 0;                       // V of the brightest orange neighbor (0 = none)
        for (int dy = -1; dy <= 1; dy++) {
          int ny = ay + dy;
          if (ny < 0 || ny >= AREA_H) continue;
          for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx;
            if ((dx == 0 && dy == 0) || nx < 0 || nx >= W) continue;
            int j = ny * W + nx;
            if (code[j] == C_ORANGE && orV[j] > brightest) brightest = orV[j];
          }
        }
        if (brightest > 0 && v * 100 >= ORANGE_GROW_REL_PCT * brightest) { seen[i] = 1; any = true; }
      }
    }
    if (!any) break;
    for (int i = firstRow * W; i < AREA_H * W; i++) if (seen[i]) code[i] = C_ORANGE;
  }
}


// v4.17: red / green patches that can never be a pillar are erased before the blocks are built, so they are not shown and
// cannot touch a real pillar: specks (fewer than SPECK_MAX_PIXELS pixels) and patches whose lowest row is above IGNORE_TOP_ROWS
// (wood doors, furniture, things outside the mat; the pillar search already ignores them).
bool isPillarFamily(uint8_t c, bool redFamily) { return redFamily ? (c == C_RED || c == C_MAGENTA) : (c == C_GREEN); }

// v4.17: marks (seen = 1) the pixels that are the center of a full 3x3 square of their own family (red+magenta, or green).
// A patch without enough such "core" pixels is only thin specks / lines (cable, wall texture) and is erased below.
void markCorePixels() {
  memset(seen, 0, AREA_H * W);
  for (int ay = 1; ay < AREA_H - 1; ay++)
    for (int x = 1; x < W - 1; x++) {
      uint8_t c = code[ay * W + x];
      if (c != C_RED && c != C_MAGENTA && c != C_GREEN) continue;
      bool red = (c != C_GREEN), full = true;
      for (int dy = -1; dy <= 1 && full; dy++)
        for (int dx = -1; dx <= 1; dx++)
          if (!isPillarFamily(code[(ay + dy) * W + x + dx], red)) { full = false; break; }
      if (full) seen[ay * W + x] = 1;
    }
}

void cleanPillarColors() {
  if (!CLEAN_PILLAR_COLORS) return;
  markCorePixels();                       // seen: 1 = core pixel (kept in bit 0); bit 1 = visited
  for (int start = 0; start < AREA_H * W; start++) {
    uint8_t c0 = code[start];
    if ((seen[start] & 2) || (c0 != C_RED && c0 != C_MAGENTA && c0 != C_GREEN)) continue;
    const bool redFamily = (c0 != C_GREEN);
    int head = 0, tail = 0, lowest = 0, top = AREA_H, left = W, right = -1, cores = 0;
    queue[tail++] = start; seen[start] |= 2;
    while (head < tail) {
      int i = queue[head++];
      int x = i % W, ay = i / W;
      if (seen[i] & 1) cores++;
      if (ay > lowest) lowest = ay;
      if (ay < top) top = ay;
      if (x < left) left = x;
      if (x > right) right = x;
      for (int dy = -1; dy <= 1; dy++) {
        int ny = ay + dy;
        if (ny < 0 || ny >= AREA_H) continue;
        for (int dx = -1; dx <= 1; dx++) {
          int nx = x + dx;
          if ((dx == 0 && dy == 0) || nx < 0 || nx >= W) continue;
          int j = ny * W + nx;
          if (seen[j] & 2) continue;
          if (!isPillarFamily(code[j], redFamily)) continue;
          seen[j] |= 2; queue[tail++] = j;
        }
      }
    }
    long boxArea = (long)(right - left + 1) * (lowest - top + 1);
    if (tail < SPECK_MAX_PIXELS || AREA_TOP + lowest < IGNORE_TOP_ROWS || (long)tail * 100 < (long)CLEAN_MIN_FILL_PCT * boxArea ||
        (CLEAN_THIN_PARTS && cores < CLEAN_MIN_CORE_PIXELS))
      for (int k = 0; k < tail; k++) code[queue[k]] = C_NONE;
  }
}

// v4.17: on the far edge of an orange line the warm light makes a thin pink stripe that passes the magenta test.
// In the line rows, a magenta pixel that touches an orange pixel becomes orange (a few passes).
void magentaToOrange() {
  const int firstRow = LINE_TOP_ROW - AREA_TOP;
  for (int pass = 0; pass < MAGENTA_TO_ORANGE_PASSES; pass++) {
    memset(seen, 0, AREA_H * W);
    bool any = false;
    for (int ay = firstRow; ay < AREA_H; ay++)
      for (int x = 0; x < W; x++) {
        int i = ay * W + x;
        if (code[i] != C_MAGENTA) continue;
        bool touch = false;
        for (int dy = -1; dy <= 1 && !touch; dy++) {
          int ny = ay + dy;
          if (ny < firstRow || ny >= AREA_H) continue;
          for (int dx = -1; dx <= 1; dx++) {
            int nx = x + dx;
            if (nx < 0 || nx >= W) continue;
            if (code[ny * W + nx] == C_ORANGE) { touch = true; break; }
          }
        }
        if (touch) { seen[i] = 1; any = true; }
      }
    if (!any) break;
    for (int i = firstRow * W; i < AREA_H * W; i++) if (seen[i]) code[i] = C_ORANGE;
  }
}

void pillarPosition(int x, int width, uint8_t color, float &aheadCm, float &sideCm);

bool plausible(const Pillar &p) {
  if (!USE_PLAUSIBILITY) return true;
  if (p.bottom < IGNORE_TOP_ROWS) return false;
  if (REJECT_AT_EDGE && (p.left <= 0 || p.right >= W - 1)) return false;
  int width = p.right - p.left + 1;
  if (USE_SHAPE_FILTER) {
    int height = p.bottom - p.top + 1;
    if ((long)p.count * 100 < (long)MIN_FILL_PERCENT * width * height) return false;
  }
  // v4.12: a real pillar low in the image is wide (close); a narrow green patch there is the dark bumper / shadow
  if (p.color == C_GREEN && p.bottom > 85 && width < 10) return false;
  int x = (int)(p.sumX / p.count) - W / 2;
  float aheadCm, sideCm;
  pillarPosition(x, width, p.color, aheadCm, sideCm);
  if (aheadCm < MIN_AHEAD_CM || aheadCm > MAX_AHEAD_CM) return false;
  if (fabs(sideCm) > MAX_SIDE_CM) return false;
  return true;
}

// Keeps only the front pillar of one patch: columns whose bottom is within BOTTOM_TOL of the lowest one.
Pillar frontPillarOfBlob(uint8_t color, int minX, int maxX) {
  Pillar p = {false, color, 0, 0, 0, 0, 0, 0, false};
  int best = -1;
  for (int x = minX; x <= maxX; x++)
    if (colCount[x] > 0 && (best < 0 || colBottom[x] > colBottom[best])) best = x;
  if (best < 0) return p;
  int lowest = colBottom[best];
  int left = best, right = best;
  while (left - 1 >= minX && colCount[left - 1] > 0 && colBottom[left - 1] >= lowest - BOTTOM_TOL) left--;
  while (right + 1 <= maxX && colCount[right + 1] > 0 && colBottom[right + 1] >= lowest - BOTTOM_TOL) right++;
  p.left = left; p.right = right; p.bottom = lowest; p.top = H;
  for (int x = left; x <= right; x++) {
    if (colTop[x] < p.top) p.top = colTop[x];
    p.count += colCount[x];
    p.sumX  += (long)x * colCount[x];
  }
  p.found = p.count >= (color == C_RED ? RED_MIN_PIXELS : GREEN_MIN_PIXELS);
  p.wasSplit = (left > minX || right < maxX);
  return p;
}

bool isCloser(const Pillar &a, const Pillar &b) {
  if (!b.found) return true;
  if (a.bottom != b.bottom) return a.bottom > b.bottom;
  return a.count > b.count;
}

// ---------- Pillars on a grid of blocks ----------
void buildBlocks() {
  for (int by = 0; by < BH; by++) {
    for (int bx = 0; bx < BW; bx++) {
      int nRed = 0, nGreen = 0;
      for (int dy = 0; dy < BLOCK; dy++) {
        const uint8_t *row = code + (by * BLOCK + dy) * W + bx * BLOCK;
        for (int dx = 0; dx < BLOCK; dx++) {
          if (row[dx] == C_RED || row[dx] == C_MAGENTA) nRed++;
          else if (row[dx] == C_GREEN) nGreen++;
        }
      }
      uint8_t c = C_NONE;
      if (nRed >= RED_BLOCK_MIN_PIXELS && nRed >= nGreen) c = C_RED;
      else if (nGreen >= BLOCK_MIN_PIXELS)            c = C_GREEN;
      blockCode[by * BW + bx] = c;
    }
  }
}

Pillar findClosestPillarBlocks() {
  Pillar closest = {false, C_NONE, 0, 0, 0, 0, 0, 0, false};
  memset(blockSeen, 0, sizeof(blockSeen));
  for (int start = 0; start < BW * BH; start++) {
    uint8_t color = blockCode[start];
    if (color == C_NONE || blockSeen[start]) continue;

    // 1) connected blocks of this color
    int head = 0, tail = 0;
    int minBx = BW, maxBx = -1, minBy = BH, maxBy = -1;
    blockQueue[tail++] = start; blockSeen[start] = 1;
    while (head < tail) {
      int i = blockQueue[head++];
      int bx = i % BW, by = i / BW;
      if (bx < minBx) minBx = bx;
      if (bx > maxBx) maxBx = bx;
      if (by < minBy) minBy = by;
      if (by > maxBy) maxBy = by;
      const int dxs[4] = {1, -1, 0, 0}, dys[4] = {0, 0, 1, -1};
      for (int k = 0; k < 4; k++) {
        for (int st = 1; st <= 1 + BLOB_GAP_BLOCKS; st++) {
          int nx = bx + dxs[k] * st, ny = by + dys[k] * st;
          if (nx < 0 || nx >= BW || ny < 0 || ny >= BH) break;
          int j = ny * BW + nx;
          if (blockCode[j] == color) {
            if (!blockSeen[j]) { blockSeen[j] = 1; blockQueue[tail++] = j; }
            break;
          }
          if (blockCode[j] != C_NONE) break;
        }
      }
    }
    if (tail < MIN_BLOCKS) continue;
    if (AREA_TOP + (maxBy + 1) * BLOCK + (BLOCK - 1) < IGNORE_TOP_ROWS) continue;

    // 2) refine with the real pixels: exact left / right edges, bottom row
    int x0 = minBx * BLOCK;
    int x1 = maxBx * BLOCK + BLOCK - 1;
    int y0 = max(AREA_TOP, AREA_TOP + minBy * BLOCK - (BLOCK - 1));
    int y1 = min(H - 1, AREA_TOP + (maxBy + 1) * BLOCK - 1 + (BLOCK - 1));
    for (int x = 0; x < W; x++) { colTop[x] = H; colBottom[x] = -1; colCount[x] = 0; }
    for (int y = y0; y <= y1; y++) {
      const uint8_t *row = code + (y - AREA_TOP) * W;
      for (int x = x0; x <= x1; x++) {
        if (row[x] != color && !(color == C_RED && row[x] == C_MAGENTA)) continue;
        colCount[x]++;
        if (y < colTop[x])    colTop[x] = y;
        if (y > colBottom[x]) colBottom[x] = y;
      }
    }
    for (int x = x0; x <= x1; x++)
      if (colCount[x] < COL_MIN_PIXELS) { colCount[x] = 0; colBottom[x] = -1; colTop[x] = H; }
    // a thin empty stripe inside the patch must not cut the pillar in two
    for (int x = x0 + 1; x <= x1; x++) {
      if (colCount[x] != 0 || colCount[x - 1] == 0) continue;
      int e = x;
      while (e + 1 <= x1 && colCount[e + 1] == 0) e++;
      if (e + 1 <= x1 && e - x + 1 <= GAP_FILL && abs(colBottom[e + 1] - colBottom[x - 1]) <= BOTTOM_TOL)
        for (int k = x; k <= e; k++) { colCount[k] = 1; colBottom[k] = colBottom[x - 1]; colTop[k] = colTop[x - 1]; }
      x = e;
    }

    Pillar p = frontPillarOfBlob(color, x0, x1);
    if (USE_WALL_BY_SHAPE && color == C_RED && p.found &&
        (long)(p.right - p.left + 1) * 10 >= (long)WALL_MIN_ASPECT_X10 * (p.bottom - p.top + 1)) {
      for (int k = 0; k < tail; k++) blockCode[blockQueue[k]] = C_MAGENTA;
      for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
          if (code[(y - AREA_TOP) * W + x] == C_RED) code[(y - AREA_TOP) * W + x] = C_MAGENTA;
      continue;
    }
    if (p.found && plausible(p) && isCloser(p, closest)) closest = p;
  }
  return closest;
}

// ---------- Time filter ----------
Pillar timeFilter(const Pillar &raw) {
  history[historyPos] = raw.found ? raw.color : C_NONE;
  historyPos = (historyPos + 1) % HISTORY;
  if (raw.found) lastSeen[raw.color] = raw;

  int nNone = 0, nRed = 0, nGreen = 0;
  for (int i = 0; i < HISTORY; i++) {
    if (history[i] == C_RED) nRed++;
    else if (history[i] == C_GREEN) nGreen++;
    else nNone++;
  }
  if (nRed >= ON_NEED)        confirmedColor = C_RED;
  else if (nGreen >= ON_NEED) confirmedColor = C_GREEN;
  else if (nNone >= OFF_NEED) confirmedColor = C_NONE;

  Pillar none = {false, C_NONE, 0, 0, 0, 0, 0, 0, false};
  if (confirmedColor == C_NONE) return none;
  Pillar p = lastSeen[confirmedColor];
  p.found = p.count > 0;
  return p;
}

// ---------- Floor lines (orange and blue) ----------
int walkPatch(int start, uint8_t color, int firstRow) {
  int head = 0, tail = 0;
  queue[tail++] = start; seen[start] = 1;
  while (head < tail) {
    int i = queue[head++];
    int x = i % W, ay = i / W;
    int nb[4] = { (x + 1 < W) ? i + 1 : -1, (x > 0) ? i - 1 : -1,
                  (ay + 1 < AREA_H) ? i + W : -1, (ay > firstRow) ? i - W : -1 };
    for (int k = 0; k < 4; k++) {
      int j = nb[k];
      if (j < 0 || seen[j] || code[j] != color) continue;
      seen[j] = 1; queue[tail++] = j;
    }
  }
  return tail;
}

void checkFloorAbove(int minX, int maxX, int &checked, int &floorCols) {
  checked = 0; floorCols = 0;
  for (int x = minX; x <= maxX; x++) {
    if (colCount[x] == 0) continue;
    int yFrom = colTop[x] - ABOVE_TO;
    int yTo   = colTop[x] - ABOVE_FROM;
    if (yFrom < AREA_TOP) continue;
    int darkest = 255;
    for (int y = yFrom; y <= yTo; y++) {
      int v = valueMap[(y - AREA_TOP) * W + x];
      if (v < darkest) darkest = v;
    }
    checked++;
    if (darkest >= FLOOR_MIN_VAL) floorCols++;
  }
}

int lineContrastV(uint8_t color, int n) {
  long lineSum = 0;
  for (int k = 0; k < n; k++) lineSum += (USE_GREEN_CONTRAST ? greenMap : valueMap)[queue[k]];
  long floorSum = 0; int floorN = 0;
  for (int x = 0; x < W; x++) {
    if (colCount[x] == 0) continue;
    for (int d = ABOVE_FROM; d <= ABOVE_TO; d++) {
      int y = colTop[x] - d;
      if (y < AREA_TOP) continue;
      int i = (y - AREA_TOP) * W + x;
      if (code[i] == color) continue;
      floorSum += (USE_GREEN_CONTRAST ? greenMap : valueMap)[i]; floorN++;
    }
  }
  if (floorN == 0 || n == 0) return 0;
  return (int)(floorSum / floorN - lineSum / n);
}

LineInfo findLine(uint8_t color, int minPixels, int minContrastV, bool mergePatches, int minPatchPx, int minAbovePercent, int bandRows = -1, int minCoverPct = 0) {
  LineInfo line = {false, -1, -1, 0, 0, 0, LINE_NONE, 0, 0, 0};
  const int firstRow = LINE_TOP_ROW - AREA_TOP;

  // 1) the biggest patch (and, with mergePatches, all the patches big enough together)
  memset(seen, 0, AREA_H * W);
  int bestStart = -1, bestN = 0, bestTop = 0, bestBottom = 0;
  int mergedN = 0;
  const bool banded = mergePatches && bandRows >= 0;
  for (int start = firstRow * W; start < AREA_H * W; start++) {
    if (code[start] != color || seen[start]) continue;
    int n = walkPatch(start, color, firstRow);
    if (n > bestN) {
      bestN = n; bestStart = start;
      if (banded) {
        bestTop = H; bestBottom = -1;
        for (int k = 0; k < n; k++) {
          int y = AREA_TOP + (int)(queue[k] / W);
          if (y < bestTop) bestTop = y;
          if (y > bestBottom) bestBottom = y;
        }
      }
    }
    if (mergePatches && !banded && n >= minPatchPx) {
      memcpy(mergedQ + mergedN, queue, (size_t)n * sizeof(uint32_t));
      mergedN += n;
    }
  }
  if (banded && bestStart >= 0) {
    // second pass: only the patches whose rows are near the rows of the biggest patch belong to the line;
    // the others are erased from the code map (they are not the line and must not count as line pixels any more)
    memset(seen, 0, AREA_H * W);
    for (int start = firstRow * W; start < AREA_H * W; start++) {
      if (code[start] != color || seen[start]) continue;
      int n = walkPatch(start, color, firstRow);
      int pTop = H, pBottom = -1;
      for (int k = 0; k < n; k++) {
        int y = AREA_TOP + (int)(queue[k] / W);
        if (y < pTop) pTop = y;
        if (y > pBottom) pBottom = y;
      }
      if (pBottom < bestTop - bandRows || pTop > bestBottom + bandRows) {
        for (int k = 0; k < n; k++) code[queue[k]] = C_NONE;
        continue;
      }
      if (n >= minPatchPx) {
        memcpy(mergedQ + mergedN, queue, (size_t)n * sizeof(uint32_t));
        mergedN += n;
      }
    }
  }
  line.count = (mergePatches && mergedN > 0) ? mergedN : bestN;
  if (bestStart < 0) return line;
  if ((mergePatches ? mergedN : bestN) < minPixels) { line.reason = LINE_FEW; return line; }

  // 2) measure it
  int n;
  if (mergePatches) {
    memcpy(queue, mergedQ, (size_t)mergedN * sizeof(uint32_t));
    n = mergedN;
  } else {
    memset(seen, 0, AREA_H * W);
    n = walkPatch(bestStart, color, firstRow);
  }
  for (int x = 0; x < W; x++) { colCount[x] = 0; colBottom[x] = -1; colTop[x] = H; }
  memset(rowCount, 0, sizeof(rowCount));
  int minX = W, maxX = -1, minY = H, maxY = -1;
  for (int k = 0; k < n; k++) {
    int i = queue[k];
    int x = i % W, y = AREA_TOP + i / W;
    colCount[x]++;
    if (y > colBottom[x]) colBottom[x] = y;
    if (y < colTop[x])    colTop[x] = y;
    rowCount[y]++;
    if (x < minX) minX = x;
    if (x > maxX) maxX = x;
    if (y < minY) minY = y;
    if (y > maxY) maxY = y;
  }
  int boxW = maxX - minX + 1, boxH = maxY - minY + 1;
  line.length = (int)(sqrtf((float)(boxW * boxW + boxH * boxH)) + 0.5f);
  line.thick  = (n + line.length / 2) / line.length;

  // 3) long and thin? (v4.17: a patch cut by the bottom edge of the picture may be thicker: it is a close line in a corner)
  if (line.length < LINE_MIN_LENGTH) { line.reason = LINE_SHORT; return line; }
  if (line.thick  > (maxY >= H - 2 ? LINE_MAX_THICK_EDGE : LINE_MAX_THICK) || n > LINE_MAX_PIXELS) { line.reason = LINE_THICK; return line; }
  if (minCoverPct > 0) {                       // v4.15: a real line is continuous along x; scattered patches leave gaps
    int cols = 0;
    for (int x = minX; x <= maxX; x++) if (colCount[x] > 0) cols++;
    if (cols * 100 < minCoverPct * boxW) { line.reason = LINE_GAPS; return line; }
  }

  // 4) white floor above it?
  checkFloorAbove(minX, maxX, line.aboveChecked, line.aboveFloor);
  if (line.aboveChecked < ABOVE_MIN_COLS ||
      (long)line.aboveFloor * 100 < (long)minAbovePercent * line.aboveChecked) {
    line.reason = LINE_WALL;
    return line;
  }

  // 4b) darker than the floor above it?
  line.contrast = lineContrastV(color, n);
  if (minContrastV > 0 && line.contrast < minContrastV) { line.reason = LINE_FLAT; return line; }

  // 5) where is it?
  for (int y = H - 1; y >= LINE_TOP_ROW; y--) if (rowCount[y] >= LINE_ROW_MIN) { line.lowest = y; break; }
  int cx = W / 2 + X_CENTER_OFFSET;
  for (int x = max(0, cx - LINE_CENTER_HALF); x <= min(W - 1, cx + LINE_CENTER_HALF); x++)
    if (colCount[x] >= LINE_COL_MIN && colBottom[x] > line.centerRow) line.centerRow = colBottom[x];
  line.found  = line.lowest >= 0;
  line.reason = line.found ? LINE_OK : LINE_FEW;
  if (line.found) for (int k = 0; k < n; k++) pick[queue[k]] = color;
  return line;
}

const char *lineReason(const LineInfo &l) {
  switch (l.reason) {
    case LINE_OK:    return "yes";
    case LINE_FEW:   return "no (few pixels)";
    case LINE_SHORT: return "no (too short)";
    case LINE_THICK: return "no (too thick)";
    case LINE_WALL:  return "no (wall above)";
    case LINE_FLAT:  return "no (low contrast)";
    case LINE_WAIT:  return "wait (confirming)";
    case LINE_GAPS:  return "no (gaps)";
    default:         return "no";
  }
}

LineInfo confirmLine(LineTrack &t, const LineInfo &raw) {
  if (!USE_LINE_FILTER) return raw;
  if (raw.found) {
    t.last = raw;
    if (t.conf < LINE_CONF_MAX) t.conf++;
  } else if (t.conf > 0) {
    t.conf--;
  }
  if (t.conf >= LINE_CONF_ON && t.last.found) return t.last;
  LineInfo none = raw;
  if (raw.found) none.reason = LINE_WAIT;
  none.found = false;
  return none;
}

// ---------- Message to the Nano ----------
int roundInt(float v) { return v >= 0 ? (int)(v + 0.5f) : (int)(v - 0.5f); }

void pillarPosition(int x, int width, uint8_t color, float &aheadCm, float &sideCm) {
  const float F = (color == C_RED) ? FOCAL_RED_PX : FOCAL_GREEN_PX;
  float xc = x - X_CENTER_OFFSET;
  float a  = atanf(fabs(xc) / F);
  float seenCm = PILLAR_CM * (cosf(a) + sinf(a));
  aheadCm = F * seenCm / width;
  sideCm  = aheadCm * xc / F;
}

void sendToNano(const Pillar &p, const LineInfo &blue, const LineInfo &orange) {
  int color = 0, x = 0, bottom = -1, correct = 0, width = 0, distCm = -1, latCm = 0;
  if (p.found) {
    color  = (p.color == C_RED) ? 1 : 2;
    x      = (int)(p.sumX / p.count) - W / 2;
    bottom = p.bottom;
    width  = p.right - p.left + 1;
    float aheadCm, sideCm;
    pillarPosition(x, width, p.color, aheadCm, sideCm);
    distCm = roundInt(aheadCm);
    latCm  = roundInt(sideCm);
    correct = (p.color == C_RED) ? (latCm <= -SAFE_LAT_CM) : (latCm >= SAFE_LAT_CM);
  }
  Serial1.printf("$%d,%d,%d,%d,%d,%d,%lu,%d,%d,%d,%d,%d,%d,%d\n", color, x, bottom, correct,
                 blue.found ? 1 : 0, blue.found ? blue.lowest : -1, seq, width, distCm, latCm,
                 orange.found ? 1 : 0, orange.found ? orange.lowest : -1,
                 blue.found ? blue.centerRow : -1, orange.found ? orange.centerRow : -1);
}

// ---------- Picture to the calibration viewer ----------
bool writeAll(const uint8_t *data, size_t len, unsigned long maxWaitMs) {
  size_t sent = 0;
  unsigned long t0 = millis();
  while (sent < len) {
    size_t n = Serial.write(data + sent, len - sent);
    if (n == 0) {
      if (millis() - t0 > maxWaitMs) return false;
      delay(1);
    } else {
      sent += n;
      t0 = millis();
    }
  }
  return true;
}

void putU16(uint8_t *h, int &k, uint16_t v) { h[k++] = v & 0xFF; h[k++] = v >> 8; }

void setMaskPixel(int x, int y, uint8_t c) {
  int pi = y * W + x;
  maskPacked[pi >> 2] |= (c & 0x03) << ((pi & 3) * 2);
}

void setLinePixel(int x, int y, uint8_t c) {
  int pi = y * W + x;
  lineMask[pi >> 2] |= (c & 0x03) << ((pi & 3) * 2);
}

uint16_t lineU16(int v) { return v < 0 ? 0xFFFF : (uint16_t)v; }

void sendPacket(const uint8_t *picture, const Pillar &p, const LineInfo &blue, const LineInfo &orange) {
  memset(lineMask, 0, W * H / 4);
  for (int ay = 0; ay < AREA_H; ay++)
    for (int x = 0; x < W; x++) {
      uint8_t c = pick[ay * W + x];
      if (c == C_ORANGE)    setLinePixel(x, AREA_TOP + ay, 1);
      else if (c == C_BLUE) setLinePixel(x, AREA_TOP + ay, 2);
    }
  memset(maskPacked, 0, W * H / 4);
  for (int by = 0; by < BH; by++)
    for (int bx = 0; bx < BW; bx++) {
      uint8_t c = blockCode[by * BW + bx];
      if (c == C_NONE) continue;
      for (int dy = 0; dy < BLOCK; dy++)
        for (int dx = 0; dx < BLOCK; dx++)
          setMaskPixel(bx * BLOCK + dx, AREA_TOP + by * BLOCK + dy, c);
    }
  uint8_t hdr[40];
  int k = 0;
  hdr[k++] = 0xAA; hdr[k++] = 0x55; hdr[k++] = 0xC3; hdr[k++] = 0x3C;
  hdr[k++] = 1;
  putU16(hdr, k, W); putU16(hdr, k, H);
  hdr[k++] = 1;
  hdr[k++] = p.found ? 1 : 0;
  hdr[k++] = p.color;
  putU16(hdr, k, (uint16_t)p.left);  putU16(hdr, k, (uint16_t)p.right);
  putU16(hdr, k, (uint16_t)p.top);   putU16(hdr, k, (uint16_t)p.bottom);
  putU16(hdr, k, (uint16_t)p.count);
  hdr[k++] = p.wasSplit ? 1 : 0;
  putU16(hdr, k, (uint16_t)(cameraFps * 10));
  hdr[k++] = orange.found ? 1 : 0;  hdr[k++] = orange.reason;
  putU16(hdr, k, lineU16(orange.found ? orange.lowest : -1)); putU16(hdr, k, lineU16(orange.found ? orange.centerRow : -1));
  hdr[k++] = blue.found ? 1 : 0;    hdr[k++] = blue.reason;
  putU16(hdr, k, lineU16(blue.found ? blue.lowest : -1));     putU16(hdr, k, lineU16(blue.found ? blue.centerRow : -1));
  const unsigned long WAIT_MS = 150;
  if (!writeAll(hdr, k, WAIT_MS)) return;
  if (!writeAll(picture, W * H * 2, WAIT_MS)) return;
  if (!writeAll(maskPacked, W * H / 4, WAIT_MS)) return;
  writeAll(lineMask, W * H / 4, WAIT_MS);
}

// ---------- Camera ----------
void lockCamera() {
  sensor_t *cam = esp_camera_sensor_get();
  cam->set_whitebal(cam, 0);
  cam->set_awb_gain(cam, 0);
  cam->set_exposure_ctrl(cam, 0);
  cam->set_aec2(cam, 0);
  cam->set_gain_ctrl(cam, 0);
  cameraLocked = true;
  if (!(STREAM_TO_PC && Serial)) Serial.println("\nCAMERA LOCKED: white balance, exposure and gain are frozen.");
}

bool startCamera() {
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk  = XCLK_GPIO_NUM;
  config.pin_pclk  = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href  = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn  = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = XCLK_FREQ_HZ;
  config.pixel_format = PIXFORMAT_RGB565;
  config.frame_size   = FRAMESIZE_QQVGA;
  config.grab_mode    = CAMERA_GRAB_LATEST;
  config.fb_location  = CAMERA_FB_IN_PSRAM;
  config.fb_count     = 2;
  if (esp_camera_init(&config) != ESP_OK) return false;

  sensor_t *cam = esp_camera_sensor_get();
  cam->set_hmirror(cam, MIRROR_HORIZONTAL ? 1 : 0);
  cam->set_vflip(cam, FLIP_VERTICAL ? 1 : 0);
  cam->set_saturation(cam, 2);
  cam->set_lenc(cam, LENS_CORRECTION ? 1 : 0);
  cam->set_whitebal(cam, 1);
  cam->set_awb_gain(cam, 1);
  cam->set_exposure_ctrl(cam, 1);
  cam->set_aec2(cam, 1);
  cam->set_gain_ctrl(cam, 1);
  cam->set_gainceiling(cam, GAINCEILING_4X);
  cam->set_ae_level(cam, AE_LEVEL);
  return true;
}

void setup() {
  Serial.setTxBufferSize(16384);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  Serial1.begin(NANO_BAUD, SERIAL_8N1, NANO_RX_PIN, NANO_TX_PIN);
  delay(1500);
  Serial.println("OBSTACLE CAMERA v4.19: starting...");

  code       = (uint8_t *)ps_malloc(AREA_H * W);
  seen       = (uint8_t *)ps_malloc(AREA_H * W);
  queue      = (uint32_t *)ps_malloc(AREA_H * W * sizeof(uint32_t));
  mergedQ    = (uint32_t *)ps_malloc(AREA_H * W * sizeof(uint32_t));
  maskPacked = (uint8_t *)ps_malloc(W * H / 4);
  valueMap   = (uint8_t *)ps_malloc(AREA_H * W);
  greenMap   = (uint8_t *)ps_malloc(AREA_H * W);
  normH      = (uint16_t *)ps_malloc(AREA_H * W * sizeof(uint16_t));
  normS      = (uint8_t *)ps_malloc(AREA_H * W);
  normV      = (uint8_t *)ps_malloc(AREA_H * W);
  blH        = (uint16_t *)ps_malloc(AREA_H * W * sizeof(uint16_t));
  blS        = (uint8_t *)ps_malloc(AREA_H * W);
  blV        = (uint8_t *)ps_malloc(AREA_H * W);
  orH        = (uint16_t *)ps_malloc(AREA_H * W * sizeof(uint16_t));
  orS        = (uint8_t *)ps_malloc(AREA_H * W);
  orV        = (uint8_t *)ps_malloc(AREA_H * W);
  pick       = (uint8_t *)ps_malloc(AREA_H * W);
  lineMask   = (uint8_t *)ps_malloc(W * H / 4);
  if (!psramFound() || !code || !seen || !queue || !mergedQ || !maskPacked || !valueMap || !greenMap || !normH || !normS || !normV ||
      !blH || !blS || !blV || !orH || !orS || !orV || !pick || !lineMask || !startCamera()) {
    while (true) { Serial.println("Camera or PSRAM did not start. Check Tools -> PSRAM: OPI PSRAM, then RESET."); delay(3000); }
  }
  Serial.printf("OBSTACLE CAMERA v4.19: OK, pillars from row %d (%d x %d blocks), lines from row %d\n",
                AREA_TOP, BW, BH, LINE_TOP_ROW);
  Serial.printf("lock=%d timeFilter=%d (lock in %lu ms)\n", LOCK_CAMERA, USE_TIME_FILTER, LOCK_AFTER_MS);
  bootMs = millis();
  fpsStart = millis();
}

void printProbe(const char *name, const uint8_t *buf, int cx, int cy) {
  int hMin = 999, hMax = -1, sMin = 999, sMax = -1, vMin = 999, vMax = -1;
  for (int y = cy - PROBE_HALF_H; y <= cy + PROBE_HALF_H; y++) {
    for (int x = cx - PROBE_HALF_W; x <= cx + PROBE_HALF_W; x++) {
      int r, g, b, h, s, v;
      readPixel(buf, x, y, r, g, b);
      rgbToHsv(r, g, b, h, s, v);
      if (h < hMin) hMin = h;
      if (h > hMax) hMax = h;
      if (s < sMin) sMin = s;
      if (s > sMax) sMax = s;
      if (v < vMin) vMin = v;
      if (v > vMax) vMax = v;
    }
  }
  Serial.printf("  PROBE %-6s (x %d, y %d): H %d-%d  S %d-%d  V %d-%d\n",
                name, cx, cy, hMin, hMax, sMin, sMax, vMin, vMax);
}

void loop() {
  if (LOCK_CAMERA && !cameraLocked && millis() - bootMs >= LOCK_AFTER_MS) lockCamera();

  camera_fb_t *frame = esp_camera_fb_get();
  if (frame == NULL) { delay(20); return; }
  if (frame->width != W || frame->height != H) { esp_camera_fb_return(frame); delay(200); return; }

  memset(pick, 0, AREA_H * W);
  buildCodeMap(frame->buf);
  growColor(C_RED, isWeakRed, RED_GROW_REL_PCT, RED_GROW_PASSES);
  closeColorGaps(C_RED, RED_FILL_NEIGHBORS, RED_FILL_PASSES, RED_FILL_MIN_VAL);
  growColor(C_GREEN, isWeakGreen, GREEN_GROW_REL_PCT, GREEN_GROW_PASSES);
  closeColorGaps(C_GREEN, GREEN_FILL_NEIGHBORS, GREEN_FILL_PASSES, GREEN_FILL_MIN_VAL);
  closeBlueGaps();
  growBlue();
  closeOrangeGaps();
  growOrange();
  magentaToOrange();        // v4.17
  cleanPillarColors();      // v4.17
  buildBlocks();
  Pillar raw = findClosestPillarBlocks();
  Pillar closest = USE_TIME_FILTER ? timeFilter(raw) : raw;
  LineInfo blueRaw   = findLine(C_BLUE, BLUE_MIN_PIXELS, BLUE_CONTRAST_V, BLUE_MERGE_PATCHES, BLUE_PATCH_MIN_PIXELS, BLUE_ABOVE_MIN_PERCENT, -1, BLUE_MIN_COVER_PCT);
  LineInfo orangeRaw = findLine(C_ORANGE, ORANGE_MIN_PIXELS, ORANGE_CONTRAST_V, ORANGE_MERGE_PATCHES, ORANGE_PATCH_MIN_PIXELS, ABOVE_MIN_PERCENT, ORANGE_BAND_ROWS);
  LineInfo blue   = confirmLine(blueTrack, blueRaw);
  LineInfo orange = confirmLine(orangeTrack, orangeRaw);
  seq++;
  sendToNano(closest, blue, orange);

  framesThisPeriod++;
  if (millis() - fpsStart >= 1000) {
    cameraFps = framesThisPeriod * 1000.0 / (millis() - fpsStart);
    framesThisPeriod = 0; fpsStart = millis();
  }
  if (STREAM_TO_PC && Serial && millis() - lastStream >= STREAM_EVERY_MS) { sendPacket(frame->buf, closest, blue, orange); lastStream = millis(); }
  if (millis() - lastStatus >= STATUS_EVERY_MS && !(STREAM_TO_PC && Serial)) {
    int wPx = closest.found ? closest.right - closest.left + 1 : 0;
    int xPx = closest.found ? (int)(closest.sumX / closest.count) - W / 2 : 0;
    float aheadCm = -1, sideCm = 0;
    if (wPx) pillarPosition(xPx, wPx, closest.color, aheadCm, sideCm);
    Serial.printf("\nstatus: camera %.1f fps %s | pillar %s %d cm ahead, %d cm side\n",
                  cameraFps, cameraLocked ? "(locked)" : "(auto)",
                  closest.found ? (closest.color == C_RED ? "RED" : "GREEN") : "none",
                  roundInt(aheadCm), roundInt(sideCm));
    Serial.printf("  ORANGE %s | center %d | low %d | len %d | thick %d | px %d | above %d/%d | dV %d | SENT %s\n", lineReason(orangeRaw),
                  orangeRaw.centerRow, orangeRaw.lowest, orangeRaw.length, orangeRaw.thick, orangeRaw.count,
                  orangeRaw.aboveFloor, orangeRaw.aboveChecked, orangeRaw.contrast, orange.found ? "yes" : "no");
    Serial.printf("  BLUE   %s | center %d | low %d | len %d | thick %d | px %d | above %d/%d | dV %d | SENT %s\n", lineReason(blueRaw),
                  blueRaw.centerRow, blueRaw.lowest, blueRaw.length, blueRaw.thick, blueRaw.count,
                  blueRaw.aboveFloor, blueRaw.aboveChecked, blueRaw.contrast, blue.found ? "yes" : "no");
    Serial.printf("  FLOOR gains pillars R %.2f G %.2f B %.2f | blue R %.2f G %.2f B %.2f | orange R %.2f G %.2f B %.2f\n",
                  gainR / 256.0f, gainG / 256.0f, gainB / 256.0f, blGainR / 256.0f, blGainG / 256.0f, blGainB / 256.0f,
                  orGainR / 256.0f, orGainG / 256.0f, orGainB / 256.0f);
    printProbe("near", frame->buf, PROBE_X, PROBE_NEAR_Y);
    printProbe("bottom", frame->buf, PROBE_X, PROBE_LOW_Y);
    lastStatus = millis();
  }
  esp_camera_fb_return(frame);
}
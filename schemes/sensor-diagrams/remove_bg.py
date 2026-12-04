"""Remove the brown wooden background from the top photo (GrabCut + colour seeds).
Usage: python3 remove_bg.py top.jpg top_nobg.png"""
import sys
import cv2
import numpy as np

src, dst = sys.argv[1], sys.argv[2]
img = cv2.imread(src)
h, w = img.shape[:2]
hsv = cv2.cvtColor(img, cv2.COLOR_BGR2HSV)
H, S, V = hsv[..., 0].astype(int), hsv[..., 1].astype(int), hsv[..., 2].astype(int)
b, g, r = [img[..., i].astype(int) for i in range(3)]

# brown wood: reddish hue, saturated, not bright; and red clearly above blue
wood = ((H <= 14) | (H >= 170)) & (S > 90) & (V > 25) & (V < 175) & (r - b > 25)

mask = np.full((h, w), cv2.GC_PR_FGD, np.uint8)
mask[wood] = cv2.GC_PR_BGD
x0, y0, x1, y1 = int(w * 0.03), int(h * 0.13), int(w * 0.93), int(h * 0.89)   # car box
mask[:y0, :] = cv2.GC_BGD; mask[y1:, :] = cv2.GC_BGD
mask[:, :x0] = cv2.GC_BGD; mask[:, x1:] = cv2.GC_BGD
bgd, fgd = np.zeros((1, 65), np.float64), np.zeros((1, 65), np.float64)
cv2.grabCut(img, mask, None, bgd, fgd, 8, cv2.GC_INIT_WITH_MASK)
fg = np.where((mask == cv2.GC_FGD) | (mask == cv2.GC_PR_FGD), 255, 0).astype(np.uint8)

# clean: open/close, keep the biggest blob, fill only small holes
k = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5))
fg = cv2.morphologyEx(fg, cv2.MORPH_OPEN, k, iterations=2)
fg = cv2.morphologyEx(fg, cv2.MORPH_CLOSE, k, iterations=2)
n, lab, stats, _ = cv2.connectedComponentsWithStats(fg)
big = 1 + np.argmax(stats[1:, cv2.CC_STAT_AREA])
fg = np.where(lab == big, 255, 0).astype(np.uint8)
inv = 255 - fg
n, lab, stats, _ = cv2.connectedComponentsWithStats(inv)
for i in range(1, n):
    x, y, ww, hh, a = stats[i]
    touches = x == 0 or y == 0 or x + ww == w or y + hh == h
    if not touches and a < 2500:            # small hole inside the car -> fill
        fg[lab == i] = 255
alpha = cv2.GaussianBlur(fg, (5, 5), 0)

out = cv2.cvtColor(img, cv2.COLOR_BGR2BGRA)
out[..., 3] = alpha
# keep the full frame (same geometry as the original photo); background is transparent
cv2.imwrite(dst, out)
print(out.shape)

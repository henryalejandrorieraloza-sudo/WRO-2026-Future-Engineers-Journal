# Camera viewer (`camera_viewer.html`)

A single web page, made by the team, that shows on the PC exactly what the ESP32-S3-CAM sees and decides. We used it to tune the colour thresholds of the vision by measuring pixels instead of guessing (README §9.8).

## What it shows

- The **raw picture** sent by the camera board.
- The **pillar mask** (red and green pixels) and the **line mask** (orange and blue pixels) drawn over the picture, with the closest pillar boxed.
- The **status of each floor line**: found or not, the reason when it is rejected (`few pixels`, `too short`, `too thick`, `wall above`, `low contrast`, `gaps`), its lowest row and centre row.
- The **RGB and HSV of the pixel under the mouse**: these are the numbers used for the thresholds in the camera sketch.
- The ignored zones at the top of the picture (the *IGNORED top* slider only moves the drawn line, it does not change the camera).

## How to use it

1. Upload [`camera_test`](../../hardware-tests/camera_test) (or a competition camera sketch) with `STREAM_TO_PC = true`.
2. **Close the Arduino Serial Monitor**: only one program can use the port.
3. Open `camera_viewer.html` in **Chrome or Edge** (it needs Web Serial), press **Connect camera** and choose the port of the camera board (115200 baud). After a reset of the camera it reconnects by itself.

No installation and no internet are needed: it is one HTML file.

## Packet it reads

Each picture comes as one packet (little-endian): a **37-byte header** that starts with the magic bytes `0xAA 0x55 0xC3 0x3C` (version, width and height, pillar found / colour / box / pixel count, fps × 10, and found / reason / rows of the orange and blue lines), then the picture in RGB565, then the pillar mask and the line mask at 2 bits per pixel.

## Compatibility

The page reads the size of the picture from the header and is drawn for the 320 × 240 pictures of `camera_test`. The competition camera `obstacle_camera_v4_19` keeps the same magic bytes and also has `STREAM_TO_PC`, but streaming it into this page has not been checked yet; at the competition the 160 × 120 camera is checked with its Serial Monitor status lines.

The captures in README §9.2 were taken with this page.

# Sensor diagram scripts

Python scripts that draw the sensor diagrams of README §6.3. The pictures in [`schemes/`](..) were made with them; run them again if a sensor distance in the code changes.

| Script | What it draws | Run | Output |
|---|---|---|---|
| `make_sensor_layout.py` | Sensor placement over the field geometry, **to scale** (mm): the corridors, the side ToF range, the front and rear ToF stop distances and the pillar clearance | `python3 make_sensor_layout.py` | `sensor_layout.png`, `sensor_layout.svg` |
| `make_sensor_topview.py` | Top view of the car with the field of each sensor (cone lengths are **not** to scale; the distances written on them are the real values from the code), and the sensor settings table | `python3 make_sensor_topview.py top_nobg.png` | `sensor_topview.png`, `sensor_table.png` |
| `remove_bg.py` | Removes the brown wooden background from the top photo of the car (OpenCV GrabCut with colour seeds) | `python3 remove_bg.py top.jpg top_nobg.png` | `top_nobg.png` (included) |

Requirements: Python 3 with `matplotlib` (both diagram scripts) and `opencv-python` + `numpy` (`remove_bg.py`).

After running them, copy the PNG / SVG files to `schemes/`, where the README links them.

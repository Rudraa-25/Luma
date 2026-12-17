# Luma — XIAO ESP32-S3 Sense (Nothing OS × Retro DigiCam Pro)

A pocket-sized, 4-button **retro digital camera & time-lapse studio** built on the **Seeed Studio XIAO ESP32-S3 Sense** and a **240×240 GC9A01 round TFT display**, featuring a **Nothing OS–inspired dot-matrix & smartwatch UI**, real **`.avi` video + PDM mic recording**, **20 ms instant photo capture**, and a built-in **Neobrutalism Wi-Fi WebApp**.

---

## Key Features

- **Instant Photo Capture (`~20 ms`)**: Runs natively at `VGA (640×480)` for zero-lag single & 3-shot burst captures, plus `LOW 320`, `HIGH SVGA (800×600)`, and `ULTRA 2MP (1600×1200)` modes.
- **Nothing OS × Retro DigiCam Watch Menu**:
  - Custom `5×7` `Ndot`-style separated dot-matrix font engine.
  - 18 custom 3-color `16×16` pixel-art icons (`3×` scaled to `48×48`).
  - Smooth 5-frame ease-out carousel transitions & 36-tick radial bezel progress ring.
  - 4 layered product themes: **`NOTHING`** (Crimson/Orange), **`CMF ORG`** (Orange/Volt), **`ACID 2A`** (Volt/Cyan), and **`RETRO VFD`** (Amber/Mint).
- **6 Real-Time DigiCam Film Looks**: `STD`, `CANON` (warm IXUS), `SONY` (cool Cyber-shot + vignette), `KODAK` (golden saturation), `RETRO` (2003 disposable), and `MONO` (high-contrast B&W).
- **Aesthetic Smart Auto-Exposure (`AE`)**: Center-weighted backlight compensation (`AUTO`, `BRIGHT +`, `MOODY -`) that protects faces against bright backgrounds while keeping aesthetic tonal targets.
- **Real `.avi` Video + Synced Audio**: Records hardware MJPEG video + `16 kHz / 16-bit` mono PDM microphone audio into standard RIFF `.avi` files (with `idx1` seek index) + standalone `.wav` voice memos.
- **1-Tap Time-Lapse Studio**: Configurable intervals (`1s`, `2s`, `5s`, `10s`, `30s`), saving either as a playable ~15 FPS `.avi` movie (`/tl_XXXX.avi`) or individual `.jpg` frames.
- **2,000-Item PSRAM-Cached Gallery**: Scans the microSD card once at boot into OPI PSRAM for `0 ms` opening, always lands on your latest capture, and plays `.avi` videos smoothly from RAM.
- **Dual-Mode Wi-Fi & Built-in Neobrutalism WebApp**:
  - Launches its own WPA2 hotspot (`XIAO-CAM-PRO`) or optionally joins your phone's hotspot (`PHONE_SSID`).
  - PIN-protected WebApp (`http://192.168.4.1`) with live preview, remote controls, synced AVI+audio browser playback, downloads, and custom SD `/webapp.html` override support.
- **Serial Diagnostic Console (`115200` baud)**: Built-in commands (`help`, `status`, `shoot`, `flash`, `mic`, `rescan`, `wifi`).

---

## Repository Contents

- [`CAM_ESP32S3/`](./CAM_ESP32S3) — Arduino sketch (`CAM_ESP32S3.ino`) and pin definitions (`camera_pins.h`)
- [`Xiao Cam With Screen.stl`](./Xiao%20Cam%20With%20Screen.stl) — 3D-printable camera enclosure model

---

## Hardware & Wiring

### Components
- **Seeed Studio XIAO ESP32-S3 Sense** (with camera & onboard PDM mic + microSD expansion board)
- **GC9A01 240×240 Round SPI TFT Display**
- **4 × Tactile Push Buttons**
- **External Flashlight LED** (connected to `GPIO 43` via current-limiting resistor or transistor/MOSFET)
- **microSD Card** (FAT32 formatted)
- **3.7V Protected Li-Po / Li-Ion Battery** *(optional, for portable use)*

### Pinout Table

| Peripheral | Signal | XIAO Pin | GPIO | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **GC9A01 TFT** | `VCC` / `GND` | `3V3` / `GND` | — | 3.3V power |
| | `SCL` (SCK) | `D8` | `GPIO 7` | Shared SPI Clock |
| | `SDA` (MOSI) | `D10` | `GPIO 9` | Shared SPI MOSI |
| | `RST` | `D4` | `GPIO 5` | Display Reset |
| | `DC` | `D3` | `GPIO 4` | Data / Command |
| | `CS` | `D7` | `GPIO 44` | Display Chip Select |
| **Buttons** | `BTN 1` (Shoot) | `D0` | `GPIO 1` | Wire between pin & `GND` (Active LOW) |
| | `BTN 2` (Record) | `D1` | `GPIO 2` | Wire between pin & `GND` (Active LOW) |
| | `BTN 3` (Qual/Menu) | `D2` | `GPIO 3` | Wire between pin & `GND` (Active LOW) |
| | `BTN 4` (TL/Gallery) | `D5` | `GPIO 6` | Wire between pin & `GND` (Active LOW) |
| **Flashlight** | LED `+` | `D6` | `GPIO 43` | Configured with `GPIO_DRIVE_CAP_3` |
| **Sense Board** | microSD `CS` | — | `GPIO 21` | Shares `SCK=7, MISO=8, MOSI=9` |
| | PDM Mic `CLK`/`DAT` | — | `GPIO 42` / `41` | Onboard Sense expansion mic |

### Battery Power (`BAT+` / `BAT-` Pads)
- Solder a **single-cell 3.7V protected Li-Po/Li-Ion** (`600–1200 mAh` recommended) to the back pads:
  - **`BAT-`** (Black `-`) → Pad closer to the USB-C port
  - **`BAT+`** (Red `+`) → Pad farther from the USB-C port
- **Add a small ON/OFF slide switch** in series on the `BAT+` wire and insulate nearby test pads with Kapton/electrical tape.
- Plugging in USB-C powers the camera and charges the battery automatically (~100 mA).

---

## 4-Button Controls

| Mode | BTN 1 (`D0`) | BTN 2 (`D1`) | BTN 3 (`D2`) | BTN 4 (`D5`) |
| :--- | :--- | :--- | :--- | :--- |
| **Live View** | **Short:** Capture Photo<br>**Long:** Flash (`OFF/AUTO/TORCH`) | **Short:** Start/Stop Video+Mic *(or Voice)*<br>**Long:** Toggle Wi-Fi AP | **Short:** Photo Quality *(or TL Speed)*<br>**Long:** **Open Watch Menu** | **Short:** Start/Stop Time-Lapse<br>**Long:** **Open Gallery** |
| **Watch Menu** | **Short:** Also Select | **Short/Long:** Exit Menu | **Short:** Spin Next (`→`) | **Short:** Spin Prev (`←`)<br>**Long:** **Select / Change / Exit** |
| **Gallery** | **Short:** Photo Fit/Fill or Video Play/Pause | **Short:** Exit Gallery<br>**Long:** Delete File | **Short:** Next Item | **Short:** Prev Item<br>**Long:** Exit Gallery |

*(In Delete Prompt inside Gallery: `BTN 1` = Confirm Delete, `BTN 2/3/4` = Cancel.)*

---

## All 18 Smartwatch Menu Items

1. **`PHOTO QUAL`**: `LOW 320` / `FAST VGA` / `HIGH SVGA` / `ULTRA 2MP`
2. **`VIDEO QUAL`**: `LOW 320` / `HIGH VGA`
3. **`TLAPSE QUAL`**: `LOW 320` / `HIGH VGA`
4. **`TLAPSE SPD`**: `1 SEC` / `2 SEC` / `5 SEC` / `10 SEC` / `30 SEC`
5. **`TLAPSE OUT`**: `AVI VID` (15 FPS movie) / `JPG PIC` (photo sequence)
6. **`AESTHETIC`**: `AUTO` / `BRIGHT +` / `MOODY -`
7. **`DIGI LOOK`**: `STD` / `CANON` / `SONY` / `KODAK` / `RETRO` / `MONO`
8. **`FLASH P43`**: `OFF` / `AUTO` / `TORCH`
9. **`DRIVE MODE`**: `1-SHOT` / `BURST3` / `3S TMR` / `5S TMR`
10. **`REC MODE`**: `VID+MIC` / `VOICE`
11. **`CENTER +`**: `ON` / `OFF`
12. **`OS THEME`**: `NOTHING` / `CMF ORG` / `ACID 2A` / `RETRO VFD`
13. **`SCREEN ROT`**: `0 DEG` / `90 R` / `180 DEG` / `270 DEG`
14. **`CAM ANGLE`**: `0 DEG` / `90 R` / `180 DEG` / `270 DEG` *(rotates camera & gallery independently)*
15. **`CAM MIRROR`**: `ON` / `OFF`
16. **`CAM V-FLIP`**: `ON` / `OFF`
17. **`WIFI AP`**: `ON` / `OFF`
18. **`EXIT MENU`**: Saves all settings to NVS Flash and returns to Live View

---

## Build & Upload (Arduino IDE)

### 1. Required Libraries (Library Manager)
- `Adafruit GFX Library`
- `Adafruit GC9A01A`
- `TJpg_Decoder`

### 2. Project Folder Layout
```text
CAM_ESP32S3/
├── CAM_ESP32S3.ino
└── camera_pins.h
```
*(Ensure `camera_pins.h` from Espressif's `CameraWebServer` example is in the same folder with `CAMERA_MODEL_XIAO_ESP32S3` defined.)*

### 3. Board Settings (`Tools` Menu)
- **Board**: `XIAO_ESP32S3`
- **PSRAM**: **`OPI PSRAM`** *(Required)*
- **USB CDC On Boot**: **`Enabled`** *(Required for Serial Monitor and to free GPIO 43 for the flashlight)*

---

## Phone WebApp & HTTP API

### Default Connection
- **Wi-Fi SSID**: `XIAO-CAM-PRO`
- **Wi-Fi Password**: `XiaoCam#2026`
- **URL**: `http://192.168.4.1`
- **Access PIN**: `2026`

> **Tip for Android/iOS**: Because `XIAO-CAM-PRO` has no internet, temporarily disable Mobile Data while connected (or fill in `PHONE_SSID` / `PHONE_PASS` in the sketch so the camera joins your phone's hotspot directly).

### Custom WebApp Override
To use your own standalone single-file HTML interface without reflashing, place it at `/webapp.html` on the root of the microSD card and the camera will automatically serve it at `/`.

### REST API Endpoints
All protected endpoints accept either the `XCAM_SID` cookie, `X-Cam-Token` header, or `?sid=<token>` query parameter.

| Method & Endpoint | Description |
| :--- | :--- |
| `GET /api/ping` | Public reachability check (`{"ok":true,"name":"XIAO-CAM-PRO"}`) |
| `POST /api/login` | Form `pin=2026` → returns `{"ok":true,"token":"..."}` + cookie |
| `POST /api/logout` | Invalidates active session token |
| `GET /api/status` | Returns SD free space, file count, active settings & recording flags |
| `GET /api/preview.jpg` | Latest live viewfinder JPEG frame |
| `POST /api/control?c=<cmd>&v=<val>` | `shoot`, `rec`, `wav`, `tl`, `preset`, `aeMood`, `pQual`, `vQual`, `tlQual`, `tlInt`, `flash`, `drive` |
| `GET /api/list` | Streams JSON array of cached SD files (`img`, `vid`, `aud`) |
| `GET /api/file?f=<path>` | Streams `.jpg`, `.avi`, or `.wav` for inline preview |
| `GET /api/download?f=<path>` | Downloads file with `Content-Disposition: attachment` |
| `POST /api/delete?f=<path>` | Deletes file from SD card & updates PSRAM cache |
| `GET /api/avi_info?f=<path>` | Returns `{"frames":N,"durationMs":M}` for AVI playback |
| `GET /api/avi_frame?f=<path>&i=<idx>` | Extracts JPEG frame `i` from an `.avi` file |
| `GET /api/avi_wav?f=<path>` | Extracts & streams PCM audio from `.avi` as a playable `.wav` |

---

## Saved SD Card Files
- `/img_XXXX.jpg` — Still photos
- `/vid_XXXX.avi` — Motion-JPEG video + 16 kHz PCM audio
- `/tl_XXXX.avi` — Time-lapse movie (~15 FPS)
- `/aud_XXXX.wav` — Standalone 16 kHz 16-bit mono voice memos

---

## License
Open-source for personal & educational hardware builds under the [MIT License](./LICENSE).

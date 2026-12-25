<h1><img src="docs/logo.png" width="72" height="72" align="middle" alt=""> VeylumaCam</h1>

**VeylumaCam was created with ChatGPT Astra.**

![Vey, Luma and Cam represented by a veil, a brightness dial and a camera](docs/name.svg)

**Vey** echoes *veil*, a nod to hiding your background. **Luma** is the brightness component of a video signal. **Cam** is short for *camera*.

## What it does

Adjust your webcam feed once and use it in a video call, a stream or a local recording. Check the framing and background in the preview before switching on the virtual camera.

**0.2 prototype** · Python and Qt 6 · Targets Windows, macOS and Linux

![VeylumaCam running on Linux with the built-in test pattern, framing controls and background options](docs/studio.png)

The controls follow the name from left to right.

| Vey · Background | Luma · Image settings | Cam · Input and output |
| --- | --- | --- |
| Choose a background, refine the person cutout and adjust blur. | Set brightness, contrast, zoom, framing and mirroring. | Choose a webcam, resolution, frame rate, output and recording bitrate. |

## How the video reaches your call

```mermaid
flowchart LR
  A[Webcam] --> B[Light and framing]
  B --> C[Background effects]
  C --> D[Local preview]
  C --> E[Virtual camera]
  E --> F[Video call]
  C --> G[MP4 recording]
```

| Control | What it changes |
| --- | --- |
| Light | Adjust brightness and contrast after capture. |
| Framing | Zoom from 1× to 4×, pan horizontally or vertically, and mirror the image. |
| Background | Keep the original scene, adjust blur strength or choose a replacement. All detected people share one foreground mask. |
| Media | Use PNG, JPEG, BMP or static WebP images, animated GIFs or looping video. MP4, MOV, MKV and WebM support depends on the codec. |
| Output | Choose 360p, 720p or 1080p and a target of 15, 25 or 30 fps. |
| Recording | Save a silent H.264 MP4 with a target bitrate of 250 to 50,000 kbit/s. |

**Does the bitrate control affect calls?** The virtual camera sends uncompressed frames. Your calling app sets the network bitrate. Resolution and frame rate affect how much video the app receives. The bitrate control applies only to local MP4 recordings.

## Run from source

Install 64-bit [Python 3.11](https://www.python.org/downloads/), download or clone the repository and open a terminal in its root directory. Installation requires internet access. This prototype has no packaged installers yet.

### Windows PowerShell

```powershell
py -3.11 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe app.py
```

### macOS and Linux

```sh
python3.11 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python app.py
```

## Set up the virtual camera

VeylumaCam uses its own camera components. OBS is not required. Camera output is experimental. Preview and recording work independently.

| Platform | Camera setup |
| --- | --- |
| Windows x64 | The package includes a DirectShow filter. From the extracted folder, run `./CameraSetup.ps1 Install` in an elevated 64-bit PowerShell session. Close camera apps before installation or removal. Use `./CameraSetup.ps1 Remove` to unregister it. Supports 64-bit DirectShow clients at 720p and 30 fps. |
| Linux x86-64 | Use a running PipeWire session. The bundled helper publishes a video source while output is enabled. For Discord and V4L2 clients, see the setup below. For a source checkout, install the PipeWire development headers and run `gcc -O2 native/linux.c -o veylumacam-pw $(pkg-config --cflags --libs libpipewire-0.3)`. |
| macOS Apple silicon | Preview and recording only in the unsigned test distribution. Virtual output requires a [signed camera extension](docs/macOS.md). |

1. Select the physical webcam or **Test pattern** and click **Start**.
2. Zoom in to adjust framing. Click **Choose media** to load a local background.
3. Check the preview, enable **Virtual camera** and select **VeylumaCam** in a compatible calling app.
4. To save a copy, set the bitrate, click **Record MP4** and choose a new filename. Click **Stop recording** to finalize the file.

For a Windows source build, install CMake and Visual Studio with Desktop development with C++. Run `cmake -S native -B win-build -A x64` and `cmake --build win-build --config Release`. Copy `native/CameraSetup.ps1` next to the DLL in `win-build/Release` before running the installation step above.

## Discord on Linux

**Automatic** prefers a dedicated V4L2 device named **VeylumaCam** and otherwise uses PipeWire. **Discord · V4L2** requires that device and reports a setup error if it is missing. **PipeWire** keeps the original output available.

For the standard CachyOS kernel, install the matching headers and loopback module. If you use a different kernel, choose its headers instead. Check the kernel with `uname -r`. After a kernel upgrade, reboot before loading the module.

```sh
sudo pacman -S --needed linux-cachyos-headers v4l2loopback-dkms
sudo modprobe v4l2loopback exclusive_caps=1 card_label=VeylumaCam
```

These module options apply on first load. If the module is already in use, avoid unloading it during calls. For persistent setup, add `options v4l2loopback exclusive_caps=1 card_label=VeylumaCam` to your modprobe configuration and load the module on boot. See the [Arch guide](https://wiki.archlinux.org/title/V4l2loopback) for other kernels and existing devices.

1. Quit Discord completely, including its tray process.
2. Select your real camera in VeylumaCam and click **Start**. Choose **Discord · V4L2**, then enable **Virtual camera**.
3. Check that the status shows a path such as `/dev/video2`. Open Discord and choose **VeylumaCam** under **Voice & Video**. With exclusive capabilities the device becomes a capture source only after the producer starts.

### Fine-tune the cutout

With Blur or replacement enabled, start at **Cutout 50%**. Move toward 70–85% to suppress uncertain objects such as a chair. Reduce it to recover hair or hands. This affects the whole mask. It cannot reliably remove an object the model confidently identifies as clothing. **Blur strength** only changes how soft the background looks.

## Test builds

Open [Desktop test clients](https://github.com/geecrumb/VeylumaCam/actions/workflows/desktop.yml), select a run and scroll to **Artifacts**. Sign in to GitHub to download. Extract the complete Windows or macOS ZIP before launching. On Linux, mark the AppImage executable with `chmod +x VeylumaCam-Linux-x86_64.AppImage`. These are development builds without publisher signatures. Artifacts expire after 30 days.

## Privacy and limitations

Desktop packages include the [MediaPipe segmentation model](https://ai.google.dev/edge/mediapipe/solutions/vision/image_segmenter) under the [Apache 2.0 license](model/LICENSE.txt). Blur and background replacement work offline. Source runs download the model once to `~/.veylumacam/` if no bundled copy is present. VeylumaCam verifies the model checksum before use. VeylumaCam processes frames locally. Hair, fast movement and people at the edge of the frame can cause gaps in the mask. Keep sensitive items out of view even when blur is enabled.

Frame rate depends on your camera and CPU. Try 360p if the preview stutters. Select your microphone separately in the receiving app.

## Test coverage

[Build 3](https://github.com/geecrumb/VeylumaCam/actions/runs/51782573025) exercised the packaged preview on all three platforms. Five media tests cover framing, light, blur, compositing two synthetic foreground regions, GIF playback and MP4 encoding and decoding.

| Platform | Verified in CI | Still to check |
| --- | --- | --- |
| Windows x64 | FFmpeg captured the expected test color through the registered DirectShow camera. | Compatibility with individual calling apps. |
| Linux x86-64 | PipeWire listed the source. [FFmpeg received a V4L2 test frame](https://github.com/geecrumb/VeylumaCam/actions/runs/51787047606/job/160099489491) through a real loopback device. | Discord on CachyOS. |
| macOS arm64 | The Core Media IO extension and bridge compiled. | Signed activation and live video delivery. |

Physical camera capture and live segmentation of multiple people still need hands-on testing.

Run the tests from the activated virtual environment.

```sh
python -m unittest -v
```

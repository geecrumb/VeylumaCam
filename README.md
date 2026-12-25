# VeylumaCam

**VeylumaCam was created with ChatGPT Astra.**

Adjust your webcam feed once and use it in a video call, a stream or a local recording. Check the framing and background in the preview before switching on the virtual camera.

**0.1 prototype** · Python and Qt 6 · Targets Windows, macOS and Linux

![VeylumaCam running on Linux with the built-in test pattern, framing controls and background options](docs/studio.png)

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

You can preview and record without installing a virtual camera.

| Platform | Setup |
| --- | --- |
| Windows | Install [OBS Studio](https://obsproject.com/) with its virtual camera. |
| macOS | Install OBS Studio 30 or later. Start the virtual camera in OBS once, approve the system extension if prompted, then stop the camera in OBS. Grant camera access to the application launching VeylumaCam. |
| Linux | Install [v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) for your running kernel. If the module is not loaded, run `sudo modprobe v4l2loopback exclusive_caps=1 card_label=VeylumaCam`. |

1. Select your physical webcam or **Test pattern**. Start with 720p at 25 fps and click **Start**.
2. Zoom in before moving the horizontal and vertical sliders. Use **Choose media** to load a local background.
3. Check the preview and click **Virtual camera**. On Windows and macOS, leave the OBS virtual camera output switched off in OBS while VeylumaCam uses it.
4. In your calling app, select the device shown above the preview, such as **OBS Virtual Camera**. On Linux you may need to reopen the calling app.
5. To save a copy, set the bitrate, click **Record MP4** and choose a new filename. Click **Stop recording** to finalize the file.

See the [pyvirtualcam setup notes](https://github.com/letmaik/pyvirtualcam#supported-virtual-cameras) for platform-specific details.

## Privacy and limitations

The first background effect downloads a [MediaPipe segmentation model](https://ai.google.dev/edge/mediapipe/solutions/vision/image_segmenter) from Google to `~/.veylumacam/`. VeylumaCam processes frames locally. Hair, fast movement and people at the edge of the frame can cause gaps in the mask. Keep sensitive items out of view even when blur is enabled.

Frame rate depends on your camera and CPU. Try 360p if the preview stutters. Select your microphone separately in the receiving app.

## Test coverage

The Linux preview has been tested with the built-in pattern. Five tests cover framing and light, blur, compositing two synthetic foreground regions, GIF playback and MP4 recording and decoding. Physical webcam capture, live person segmentation, virtual camera output and operation on Windows and macOS still need verification.

Run the tests from the activated virtual environment.

```sh
python -m unittest -v
```

## The name

*Vey* echoes *veil*, a reference to hiding the background. *Luma* is the brightness component of a video signal. *Cam* stands for camera.

<h1><img src="docs/logo.png" width="72" height="72" align="middle" alt=""> VeylumaCam</h1>

**VeylumaCam was created with ChatGPT Astra.**

- 🌫️ **Vey** comes from *veil*. Blur your background or replace it with an image, GIF or video.
- ☀️ **Luma** means video brightness. Fine-tune the light, contrast and framing.
- 📷 **Cam** is short for *camera*. Choose your webcam and send the edited feed to another app.

## What it does

Adjust your webcam feed once and use it in a video call, a stream or a local recording. Check the framing and background in the preview before switching on the virtual camera.

**C++17 · Qt 6 · ONNX Runtime** · [Download the latest release](https://github.com/geecrumb/VeylumaCam/releases/latest)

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
| Recording | Save a silent MP4 with a target bitrate of 250 to 50,000 kbit/s. |

**Does the bitrate control affect calls?** The virtual camera sends uncompressed frames. Your calling app sets the network bitrate. Resolution and frame rate affect how much video the app receives. The bitrate control applies only to local MP4 recordings.

VeylumaCam now runs as a native C++ desktop app. Offline background effects and the media backend come with the download. No Python installation, OBS or first-run model download is needed.

## Choose your download

| Platform | Package | Setup |
| --- | --- | --- |
| Windows x64 | [Setup.exe](https://github.com/geecrumb/VeylumaCam/releases/download/v0.3.4/VeylumaCam-0.3.4-Windows-x64-Setup.exe) | Close camera apps and approve the installer. It registers the 64-bit DirectShow camera. |
| Linux x86-64 | [AppImage](https://github.com/geecrumb/VeylumaCam/releases/download/v0.3.4/VeylumaCam-0.3.4-Linux-x86_64.AppImage) | Mark the file executable in Properties, then open it. Use PipeWire with compatible apps. |
| macOS Apple silicon | [Disk image](https://github.com/geecrumb/VeylumaCam/releases/download/v0.3.4/VeylumaCam-0.3.4-macOS-arm64.dmg) | Drag the app into Applications and grant camera access. **Preview and MP4 recording only.** Virtual camera output requires a signed Apple extension. |

These packages have no verified publisher signature or Apple notarization. Windows or macOS may warn or block installation. SHA-256 checksums accompany the release.

## Your first session

1. Under **Cam**, select your webcam and click **Start**. To explore without a webcam, select **Test pattern**.
2. Under **Vey**, choose Blur or load an image, GIF or video. Increase **Cutout** to suppress more background. Reduce it to recover fine edges.
3. Under **Luma**, adjust brightness, contrast, zoom and framing.
4. On Windows or Linux, enable **Virtual camera** before opening the receiving app. Choose **VeylumaCam** as its camera. Select your microphone separately.


MP4 recordings are silent. The bitrate control applies to recordings. Calling apps control network bitrate. All effects run locally. Keep confidential surroundings out of view because segmentation can miss fine edges.

## Discord on Linux

1. Close Discord completely, including its tray process. In VeylumaCam, select the physical camera and press **Start**.
2. Open **Cam → Camera setup** and select an unused V4L2 loopback. If the matching v4l2loopback module is already installed but inactive, **Load module** can activate it with system approval for this boot. This requires pkexec and a working authentication agent. No packages are installed.
3. Enable **Virtual camera**. Check the device name and /dev/video path in the status bar. Open Discord, go to **User Settings → Voice & Video → Camera**, and choose the same name. An existing loopback can have a different name from VeylumaCam.
4. Keep VeylumaCam running. Selecting the physical webcam in Discord bypasses the editor.

**No loopback available?** Choose **PipeWire → Virtual camera** and allow camera access in [Discord Web](https://discord.com/app) using a browser with PipeWire camera support. Select **VeylumaCam** as the camera. Browser and desktop support vary. A client that only reads /dev/video devices needs a kernel loopback device. PipeWire alone cannot add one.

The portable AppImage includes the offline model. If FUSE is unavailable, run `./VeylumaCam-0.3.4-Linux-x86_64.AppImage --appimage-extract-and-run` after marking it executable.

### Learn Background

Start your webcam and select **Vey → Learn Background** before joining a call.

1. Step out of the picture during the **5-second countdown**. Leave the chair where it normally sits.
2. Keep the scene empty and the camera still for **3 seconds**. Return when you see **Ready**.
3. Choose Blur or a replacement and inspect **Cutout mask**. The reference helps resolve uncertain pixels. Similar colors, shadows and moving furniture can still cause mistakes.

**Cancel** keeps any previous reference. **Clear** removes it. Relearn after moving the camera or changing the lighting. The reference stays in memory until you clear it or stop the camera. The countdown appears only in the editor. Existing recordings and camera output continue during setup, so viewers may see the empty room.

### Inspect the cutout

In **Vey**, switch the preview while your camera is running. Both diagnostic views are local. The virtual camera and MP4 recorder use the normal output. Manual edits affect both.

| Preview | What to look for |
| --- | --- |
| **Head & body** | Amber shows hair and face, turquoise shows body skin and clothing, violet shows accessories. Dark areas are classified as background. This shows the model's strongest prediction before Cutout is applied. |
| **Cutout mask** | White keeps the person, black replaces the background and gray blends both. Adjust **Cutout %** here to see which areas change. |
| **Output** | Check the actual result. Choose Blur or replacement to apply the mask. Original always sends the original background. |

### Fine-tune the cutout

Increase **Stability %** for still scenes and lower it for fast motion. At zero the previous frame is ignored. **Cutout mask** makes a fixed brush toolbar available. Paint **Keep** to force white, **Remove** to force black or **Restore AI** to remove individual strokes. **Clear strokes** returns the entire frame to automatic detection. Edits apply to Blur and replacement. They are cleared on stop or reset.

**Privacy:** Keep reveals an area of the original camera at fixed output coordinates. It does not follow a person. Check your strokes after moving or changing the framing.

With Blur or replacement enabled, start at **Cutout 50%**. Move toward 70–85% to suppress uncertain objects such as a chair. Reduce it to recover hair or hands. This affects the whole mask. It cannot reliably remove an object the model confidently identifies as clothing. **Blur strength** only changes how soft the background looks.

## Native build

The [native workflow](.github/workflows/native.yml) compiles [the C++17 client](cpp/main.cpp) with CMake, Qt 6.8.3 and ONNX Runtime 1.22. The build downloads and checks the [ONNX conversion of Google's segmentation model](https://huggingface.co/senty-au/selfie_multiclass_256x256-ONNX). See the platform scripts in [cpp](cpp) for deployment. The original Python prototype is kept for reference and is not included in the installers.

[Third-party notices](cpp/NOTICE.txt) · [Report a problem](https://github.com/geecrumb/VeylumaCam/issues)

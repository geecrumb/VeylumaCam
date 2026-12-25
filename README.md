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
| Windows x64 | [Setup.exe](https://github.com/geecrumb/VeylumaCam/releases/download/v0.3.0/VeylumaCam-0.3.0-Windows-x64-Setup.exe) | Close camera apps and approve the installer. It registers the 64-bit DirectShow camera. |
| Linux x86-64 | [AppImage](https://github.com/geecrumb/VeylumaCam/releases/download/v0.3.0/VeylumaCam-0.3.0-Linux-x86_64.AppImage) | Mark the file executable in Properties, then open it. Use PipeWire with compatible apps. |
| macOS Apple silicon | [Disk image](https://github.com/geecrumb/VeylumaCam/releases/download/v0.3.0/VeylumaCam-0.3.0-macOS-arm64.dmg) | Drag the app into Applications and grant camera access. **Preview and MP4 recording only.** Virtual camera output requires a signed Apple extension. |

These packages have no verified publisher signature or Apple notarization. Windows or macOS may warn or block installation. SHA-256 checksums accompany the release.

## Your first session

1. Under **Cam**, select your webcam and click **Start**. To explore without a webcam, select **Test pattern**.
2. Under **Vey**, choose Blur or load an image, GIF or video. Increase **Cutout** to suppress more background. Reduce it to recover fine edges.
3. Under **Luma**, adjust brightness, contrast, zoom and framing.
4. On Windows or Linux, enable **Virtual camera** before opening the receiving app. Choose **VeylumaCam** as its camera. Select your microphone separately.

For Discord on Linux, [set up V4L2](https://github.com/geecrumb/VeylumaCam#discord-on-linux), choose **Discord · V4L2** and start output before reopening Discord. The loopback kernel module must match the running kernel.

MP4 recordings are silent. The bitrate control applies to recordings. Calling apps control network bitrate. All effects run locally. Keep confidential surroundings out of view because segmentation can miss fine edges.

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

## Native build

The [native workflow](.github/workflows/native.yml) compiles [the C++17 client](cpp/main.cpp) with CMake, Qt 6.8.3 and ONNX Runtime 1.22. The build downloads and checks the [ONNX conversion of Google's segmentation model](https://huggingface.co/senty-au/selfie_multiclass_256x256-ONNX). See the platform scripts in [cpp](cpp) for deployment. The original Python prototype is kept for reference and is not included in the installers.

[Third-party notices](cpp/NOTICE.txt) · [Report a problem](https://github.com/geecrumb/VeylumaCam/issues)

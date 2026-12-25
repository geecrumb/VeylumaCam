<h1><img src="docs/logo.png" width="72" height="72" align="middle" alt=""> VeylumaCam</h1>

**VeylumaCam was created with ChatGPT Astra.**

- 🌫️ **Vey** comes from *veil*. Blur your background or replace it with an image, GIF or video.
- ☀️ **Luma** means video brightness. Fine-tune the light, contrast and framing.
- 📷 **Cam** is short for *camera*. Choose your webcam and send the edited feed to another app.

## VeylumaCam 0.4.2

Adjust your webcam feed once and use it in a video call, a stream or a local recording. Check the framing and background in the preview before switching on the virtual camera.

**[Download 0.4.2](https://github.com/geecrumb/VeylumaCam/releases/tag/v0.4.2)** · [Quick start](#your-first-session) · [Discord on Linux](#discord-on-linux)

**New in 0.4.2** · Select **Landscape** under Vey for widescreen calls. All three models now use camera colors to refine the outline. Adjust **Edge softness** to control the transition around hair, clothing and headphones.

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

VeylumaCam runs as a native C++ desktop app. Offline background effects and the media backend come with the download. No Python installation, OBS or first-run model download is needed.

## Choose your download

| Platform | Package | Setup |
| --- | --- | --- |
| Windows x64 | [Setup.exe](https://github.com/geecrumb/VeylumaCam/releases/download/v0.4.2/VeylumaCam-0.4.2-Windows-x64-Setup.exe) | Close camera apps and approve the installer. It registers the 64-bit DirectShow camera. |
| Linux x86-64 | [AppImage](https://github.com/geecrumb/VeylumaCam/releases/download/v0.4.2/VeylumaCam-0.4.2-Linux-x86_64.AppImage) | Mark the file executable in Properties, then open it. Use PipeWire with compatible apps. |
| macOS Apple silicon | [Disk image](https://github.com/geecrumb/VeylumaCam/releases/download/v0.4.2/VeylumaCam-0.4.2-macOS-arm64.dmg) | Drag the app into Applications and grant camera access. **Preview and MP4 recording only.** Virtual camera output requires a signed Apple extension. |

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

The portable AppImage includes all three offline models. If FUSE is unavailable, run `./VeylumaCam-0.4.2-Linux-x86_64.AppImage --appimage-extract-and-run` after marking it executable.

## Choose a cutout model

Choose an effect in **Vey**, then use the model selector beside it. You can switch models while the camera is running.

| Model | Input | Best starting point |
| --- | --- | --- |
| **Portrait** · default | 192 × 192 | PP-HumanSeg treats the person as a single subject. Try it first for dark clothing. |
| **Classic** | 256 × 256 | MediaPipe Selfie Multiclass combines hair, face, skin, clothing and accessory predictions. |
| **Landscape** · new | 256 × 144 | MediaPipe Selfie Segmentation keeps the 16:9 aspect ratio of a widescreen camera. Try it for seated calls. |

Compare the models with the same shot and settings. Start at **Cutout 50%**, **Stability 75%** and **Edge softness 45**. Use **Preview: Cutout mask** to check whether the shirt stays white and the room stays black. A learned room and manual strokes can affect this comparison.

The tracking brush, diagnostic views and room calibration can also run the Classic model, which may use more CPU. Segmentation can miss clothing or retain a chair. Check your scene before a call.

### Paint a correction that follows you

1. Choose Blur or a replacement under **Vey**, then select **Draw on camera**. Red marks what will be removed. The original camera with this overlay is visible only in the editor.
2. Select **Follow person → Keep** and paint inside the missing part of a shirt. Try **Remove** to trim a moving edge or **Restore AI** to erase a correction. The brush diameter is measured in output pixels.
3. Switch to **Preview: Output** and move around to check the result. **Fixed area** is a separate layer for stationary objects like a chair. It takes precedence over moving strokes. **Clear strokes** clears the selected layer. Stop or reset clears both.

**How it tracks:** The client estimates position and scale from a visible head. It compares the colors of the painted fabric with the live image and checks the learned room when available. Moving strokes pause if the head disappears or tracking is ambiguous. After a longer interruption use **Reattach** in the drawing view once the intended person is visible again. This is single-person tracking without identity recognition. It can drift when you turn, bend, change clothes or move quickly. If your head moves out of view when you stand, the correction pauses.

**Privacy:** Fixed Keep always reveals that part of the room. Keep confidential objects out of the camera's field of view. Original mode always outputs the original background.

### Learn Background

Background learning now takes the median of multiple frames, rejects large scene changes and compensates for modest exposure shifts. It can suppress stationary objects and recover missing central torso pixels when they differ clearly from the room and **Cutout %** is below 75. Start at 50. Clothing and furniture of similar colors can still be difficult to separate.

Start your webcam and select **Vey → Learn Background** before joining a call.

1. Step out of the picture during the **5-second countdown**. Leave the chair where it normally sits.
2. Keep the scene empty and the camera still for **3 seconds**. Return when you see **Ready**.
3. Choose Blur or a replacement and inspect **Cutout mask**. The reference helps resolve uncertain pixels. Similar colors, shadows and moving furniture can still cause mistakes.

**Cancel** keeps any previous reference. **Clear** removes it. Relearn after moving the camera or changing the lighting. The reference stays in memory until you clear it or stop the camera. The countdown appears only in the editor. Existing recordings and camera output continue during setup, so viewers may see the empty room.

### Inspect the cutout

In **Vey**, switch the preview while your camera is running. All diagnostic views are local. The virtual camera and MP4 recorder use the normal output. Manual edits affect both.

| Preview | What to look for |
| --- | --- |
| **Head & body** | Amber shows hair and face, turquoise shows body skin and clothing, violet shows accessories. Dark areas are classified as background. This shows the Classic classifications even when Portrait or Landscape controls the final mask. |
| **Draw on camera** | Draw on the original camera feed. Red marks areas selected for removal. |
| **Cutout mask** | White keeps the person, black replaces the background and gray blends both. Adjust **Cutout %** here to see which areas change. |
| **Output** | Check the actual result. Choose Blur or replacement to apply the mask. Original always sends the original background. |

### Fine-tune the cutout

**Edge softness** affects the contour, independently of background blur. Lower it for crisper edges or raise it to blend hair and shoulders into the background. The filter leaves solid areas intact and runs before painting, so a missing part of the torso needs a Cutout adjustment, a different model or a brush correction.

Increase **Stability %** for still scenes and lower it for fast motion. At zero the previous frame is ignored. Both **Draw on camera** and **Cutout mask** include the brush toolbar.

With Blur or replacement enabled, start at **Cutout 50%**. Move toward 70–85% to suppress uncertain objects such as a chair. Reduce it to recover hair or hands. This affects the whole mask. It cannot reliably remove an object the model confidently identifies as clothing. **Blur strength** only changes how soft the background looks.

## Native build

The [native workflow](.github/workflows/native.yml) compiles [the C++17 client](cpp/main.cpp) with CMake, Qt 6.8.3 and ONNX Runtime 1.22. The build verifies SHA-256 checksums for [Landscape](https://huggingface.co/onnx-community/mediapipe_selfie_segmentation_landscape), [Selfie Multiclass](https://huggingface.co/senty-au/selfie_multiclass_256x256-ONNX), and [PP-HumanSeg from OpenCV Zoo](https://huggingface.co/opencv/human_segmentation_pphumanseg). See the platform scripts in [cpp](cpp) for deployment. The original Python prototype is kept for reference and is not included in the installers.

[Third-party notices](cpp/NOTICE.txt) · [Report a problem](https://github.com/geecrumb/VeylumaCam/issues)

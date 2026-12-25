<h1><img src="assets/logo.png" width="64" height="64" align="middle" alt=""> VeylumaCam</h1>

**VeylumaCam was created with ChatGPT Astra.**

🌊 **Vey** echoes *veil*. Blur the room or replace it with a scene.  
☀️ **Luma** means picture brightness. Adjust lighting and framing.  
📷 **Cam** is short for *camera*. Choose your webcam and where to send the result.

VeylumaCam is a native webcam editor for Windows, Linux and macOS. Preview effects locally, record a silent MP4 or use the edited picture as a camera in compatible apps on Windows and Linux. The models are included. No account, OBS or first-run model download is required.

[**Download 0.5.0**](https://github.com/geecrumb/VeylumaCam/releases/tag/v0.5.0) · [What's new](releases/0.5.0.md) · [Discord on Linux](#discord-on-linux) · [Build and test](docs/build.md)

![VeylumaCam 0.5.0 with the Mountain lake background, Quality mode and a live readout of frame time, CPU and RAM](docs/studio.webp)

## Get started

| Platform | Download | Camera output |
| --- | --- | --- |
| Windows x64 | [Installer](https://github.com/geecrumb/VeylumaCam/releases/download/v0.5.0/VeylumaCam-0.5.0-Windows-x64-Setup.exe) | Close camera apps and run Setup. It registers the 64-bit DirectShow camera. |
| Linux x86-64 | [Portable AppImage](https://github.com/geecrumb/VeylumaCam/releases/download/v0.5.0/VeylumaCam-0.5.0-Linux-x86_64.AppImage) | Mark the file executable and open it. Use PipeWire or an available V4L2 loopback. |
| macOS · Apple silicon | [Disk image](https://github.com/geecrumb/VeylumaCam/releases/download/v0.5.0/VeylumaCam-0.5.0-macOS-arm64.dmg) | Drag the app into Applications. Preview and recording only. The [camera extension](docs/macOS.md) requires separate signing. |

[SHA-256 checksums](https://github.com/geecrumb/VeylumaCam/releases/download/v0.5.0/SHA256SUMS.txt) accompany the downloads. Windows and macOS may warn about an unverified publisher. The Mac build is not notarized.

1. Select your physical webcam and press **Start**. To explore the controls without a camera, select the test pattern.
2. In **Vey**, choose **Blur** or **Media**. Try one of the four scenes or add your own image, GIF or video.
3. Adjust brightness, contrast, zoom, position and mirroring in **Luma**. Drag the divider in **Compare** to check the original against the edited picture.
4. On Windows or Linux, press **Start virtual camera** before opening the receiving app. Choose the virtual device there and leave VeylumaCam running. On any platform, use **Record MP4** or the snapshot button to save the edited picture.

![Compare view showing the original room on the left and the Studio scene on the right, with light and framing controls](docs/compare.webp)

## Get a steadier outline

Start with **Performance**. If your shoulders flicker while you talk, try **Balanced** or **Quality**. Both use previous frames to keep still areas stable as other parts of your body move.

| Profile | Best starting point for | How it works |
| --- | --- | --- |
| Performance | A busy CPU or a long call | PP-HumanSeg with motion-aware smoothing |
| Balanced | Movement near furniture | Robust Video Matting at 320 × 180 with a Portrait guide |
| Quality | Hair, clothing and a detailed outline | Robust Video Matting at 512 × 288 with optional **Reduce furniture** |

Open **Mask** to see what stays white, what disappears in black and what blends in gray. Raise **Stability** for quieter edges. Lower **Cutout** to recover a missing sleeve or raise it to trim a chair. **Edge softness** controls how gradually the outline blends. If dark clothes still disappear, try switching off **Reduce furniture** in Quality.

| Body | Paint |
| --- | --- |
| [![Body map with head in amber and clothing in turquoise](docs/body.webp)](docs/body.webp) | [![Paint view with the removed background shaded red and the tracking controls below the preview](docs/paint.webp)](docs/paint.webp) |
| Inspect the separate estimate of head, clothing and accessories. It can differ from the final mask. | Choose **Keep**, **Remove** or **Restore AI**. **Follow person** tracks one person. **Fixed area** stays in place. |

**Before a call**, try **Learn Background** with the camera fixed. You have five seconds to step away and three seconds to stay out of view. Wait for the prompt to return. Check the result while moving. A fixed Keep stroke can expose the room when you move away. Calibration leaves any live output and recording running.

The inspection overlays and comparison divider stay in the local preview. The virtual camera, PNG snapshots and MP4 recordings receive the edited output. The screenshots above are real app captures with an AI-generated sample portrait.

## Read the status bar

The footer shows the output size and average processing time in **ms / frame**. **CPU** gives the desktop process's share of available logical CPU capacity. **RAM** shows its current resident memory in MiB. Both refresh about once a second, even with capture stopped. Separate processes such as the Linux PipeWire helper and the receiving app are excluded.

The bitrate setting under **Cam** applies to silent MP4 recordings. Your calling app controls its own stream bitrate.

## Discord on Linux

1. Quit Discord completely, including its tray process. Start the camera preview in VeylumaCam.
2. Open **Cam → Camera setup** and select an unused loopback device. If a compatible `v4l2loopback` module is installed but inactive, **Load module** can ask for administrator approval to activate it for this boot. The app installs no packages.
3. Press **Start virtual camera**. Reopen Discord and select the name shown by VeylumaCam under **User Settings → Voice & Video → Camera**. An existing loopback can have another name. Selecting the physical webcam bypasses your edits.

If no loopback is available, try **PipeWire** with [Discord Web](https://discord.com/app) in a browser with PipeWire camera support. Grant camera access and choose **VeylumaCam**. Clients that only list `/dev/video*` devices require a kernel loopback device.

If FUSE is unavailable, run `./VeylumaCam-0.5.0-Linux-x86_64.AppImage --appimage-extract-and-run` after marking the file executable.

## Development

[Build and test](docs/build.md) · [Native camera code](native/) · [Release history](releases/) · [Third-party notices](packaging/NOTICE.txt) · [Robust Video Matting license](model/RVM-LICENSE.txt)

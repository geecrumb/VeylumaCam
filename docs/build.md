# Build and test VeylumaCam

The [native workflow](../.github/workflows/native.yml) builds the C++17 desktop editor on Linux x86-64, Windows x64 and macOS arm64. Use a fresh checkout. The build downloads and verifies ONNX Runtime 1.22.0 and three model files. They are bundled for offline use.

## Source layout

| Directory | Contents |
| --- | --- |
| [cpp](../cpp/) | Qt user interface, process counters, effects, tracking and output routing |
| [native](../native/) | PipeWire sender, Windows DirectShow filter and experimental macOS camera |
| [assets](../assets/) | Application icon and background gallery |
| [model](../model/) | Licenses for the downloaded models |
| [packaging](../packaging/) | Dependency preparation, deployment, installers and third-party notices |
| [tests](../tests/) | Linux UI, output, motion and screenshot tests with a synthetic fixture |
| [releases](../releases/) | Release notes by version |

## Linux

Install a C++17 compiler, CMake 3.22 or later, pkg-config, curl, tar and the PipeWire development headers. Use Qt 6.8 or later with Widgets, Concurrent, Multimedia, the FFmpeg media backend and WebP support. Use Qt 6 tools on your PATH. From the repository root run

```bash
RUNNER_OS=Linux bash packaging/prepare.sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 3
mkdir -p build/lib
cp -L ort/lib/libonnxruntime.so.1 build/lib/
./build/VeylumaCam
```

For release packaging, `bash packaging/linux.sh` expects the Qt SDK and Ubuntu x86-64 library paths used in CI. The AppImage bundles the Qt runtime and media plugins. The host provides the display server, graphics drivers and PipeWire service. V4L2-only clients require a working kernel loopback device.

### Local tests

```bash
export QT_QPA_PLATFORM=offscreen
build/VeylumaCam --smoke-test
build/VeylumaCam --test-record "$PWD/build/check.mp4"
bash tests/run-linux.sh
```

The smoke test checks the gallery, version, process counters, offline effects and tracking. The Linux suite uses GCC, Qt 6 `rcc`, pkg-config and the PipeWire headers. It checks the narrow window, CPU and RAM updates before and after capture stops, profile switching and a simulated PipeWire queue. The benchmark reports processing time and mask accuracy. The steadiness test uses four noisy 144-frame sequences to check a stationary torso, head movement, a lean, a fast move, leaving and returning. Synthetic results do not predict performance on a specific webcam.

To capture all four README views from a sample you have permission to publish, run `SAMPLE_IMAGE=/path/to/example.png bash tests/run-linux.sh`. Inspect the WebP files in `build/checks/screens/` before copying them into `docs/`. The screenshot harness feeds a still image to the app. It does not activate a physical camera.

## Windows and macOS

Use the same CMake commands with the platform's Qt SDK. Run `packaging/prepare.sh` in Bash with `RUNNER_OS=Windows` or `RUNNER_OS=macOS`. The workflow pins Qt 6.8.3 with the `qtmultimedia` and `qtimageformats` modules. The latter provides the WebP plugin used by the built-in scenes.

- **Windows x64** uses Visual Studio 2022, the Windows SDK, ImageMagick, windeployqt and Inno Setup 6. CMake fetches the pinned DirectShow base classes. The CI packaging script installs the result and registers the camera on the runner. Run that step only in an environment intended for installation tests.
- **macOS arm64** uses Xcode, macdeployqt and hdiutil. The public DMG is ad hoc signed. The [camera extension](macOS.md) is compiled separately and excluded.

## Releases

[VERSION](../VERSION) supplies the application version and package filenames. A manual workflow run builds and checks artifacts without publishing. For a release, update VERSION, add matching notes and update the README links. The publish job requires the exact main-branch push message `Publish VeylumaCam X.Y.Z native desktop edition` with that version. It runs after all desktop packages and both Linux camera paths pass. It tags the tested commit and publishes the three packages with SHA-256 checksums.

See the [component notices](../packaging/NOTICE.txt) for model sources and licenses.

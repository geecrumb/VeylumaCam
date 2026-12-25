# macOS camera extension

The public Apple silicon DMG supports preview, snapshots and silent MP4 recording. It omits the camera extension. The desktop app hides the virtual camera button when the bridge is absent.

## Development builds

The [native workflow](../.github/workflows/native.yml) compiles the Swift Core Media IO extension and Objective-C bridge separately. Compiling these files does not establish that a signed extension can be installed, activated or discovered by another app.

1. Use Xcode and build the native CMake app for Apple silicon. Deploy Qt and ONNX Runtime into `build/VeylumaCam.app` as shown in [the packaging script](../packaging/mac.sh).
2. Run `bash native/mac/build.sh`. The binaries go to `mac-build/`.
3. Configure the app ID `com.geecrumb.veylumacam`, extension ID `com.geecrumb.veylumacam.camera` and shared group `TEAMID.com.geecrumb.veylumacam.camera`. Enable system extension installation for the host. Keep signing credentials and profiles out of Git.
4. For local signing experiments, set `APPLE_TEAM_ID`, `APPLE_SIGN_IDENTITY`, `APP_PROFILE` and `CAMERA_PROFILE`. Sign nested dependencies with the appropriate identity. Run `python3 native/mac/embed.py` on the deployed bundle. The helper uses the host's version and build number and signs the bridge, extension and host. It does not update a previously created disk image.
5. Verify signatures and entitlements. Test activation, approval, 1280 × 720 BGRA delivery, stopping and upgrades on a provisioned Mac before considering distribution. Notarization, stapling and distribution packaging are separate steps.

[Apple's camera extension guide](https://developer.apple.com/documentation/coremediaio/creating-a-camera-extension-with-core-media-i-o)

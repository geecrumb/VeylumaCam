# macOS camera extension

The public test ZIP contains the desktop editor for Apple silicon. The system extension needs separate signing and is excluded from that ZIP. The build jobs for the desktop editor and the Core Media IO components are independent.

## Local distribution build

Use a Mac with Xcode, a Developer ID Application certificate, matching provisioning profiles and the Python dependencies in the desktop workflow. Never commit signing material.

1. Register the application ID `com.geecrumb.veylumacam` and extension ID `com.geecrumb.veylumacam.camera`. Enable system extension installation for the host. Configure both profiles for the shared group `TEAMID.com.geecrumb.veylumacam.camera`, replacing `TEAMID` with the Apple developer team ID.
2. Set `APPLE_TEAM_ID`, `APPLE_SIGN_IDENTITY`, `APP_PROFILE` and `CAMERA_PROFILE` locally. The first pair identifies the team and signing certificate. The last two are paths to the respective provisioning profiles. Use a larger `BUILD_NUMBER` when shipping an upgrade.
3. Run `python build_client.py`. With the signing environment configured, the script builds the camera and bridge, signs PyInstaller dependencies, embeds the system extension and verifies the app before packaging it. Find the resulting ZIP under `packages/`.
4. Notarize and staple the distribution with Apple's tools before sharing. Install the app in Applications, enable Virtual camera, approve the extension in System Settings if prompted and retry.

The sink receives 1280 × 720 BGRA frames. The source publishes the received frames to Core Media IO clients. Validate activation, delivery, stop and upgrade on a signed development machine before distribution. The signing path and physical camera have not been tested in CI.

[Apple's camera extension guide](https://developer.apple.com/documentation/coremediaio/creating-a-camera-extension-with-core-media-i-o)

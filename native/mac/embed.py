"""Embed the camera in a local distribution build using developer-provided signing assets."""
from pathlib import Path
import os
import plistlib
import shutil
import subprocess
import tempfile

identifier = "com.geecrumb.veylumacam"
extension = identifier + ".camera"
team = os.environ["APPLE_TEAM_ID"]
identity = os.environ["APPLE_SIGN_IDENTITY"]
service = team + "." + extension
app = Path("build/VeylumaCam.app")
bundle = app/"Contents/Library/SystemExtensions"/(extension+".systemextension")
bridge = app/"Contents/Frameworks/libveyluma.dylib"
for name in ("APP_PROFILE","CAMERA_PROFILE"):
    if not Path(os.environ[name]).is_file():
        raise FileNotFoundError(name)


def sign(path, rights=None):
    cmd = ["codesign","--force","--options","runtime","--timestamp","--sign",identity]
    with tempfile.TemporaryDirectory() as temp:
        if rights:
            ent = Path(temp)/"rights.plist"
            ent.write_bytes(plistlib.dumps(rights))
            cmd += ["--entitlements",str(ent)]
        subprocess.run(cmd+[str(path)],check=True)


def entitlements(bundle_id):
    return {"com.apple.application-identifier":team+"."+bundle_id,
            "com.apple.developer.team-identifier":team,
            "com.apple.security.application-groups":[service]}


if not (app/"Contents/Info.plist").exists():
    raise RuntimeError("Build the CMake app bundle and deploy its Qt dependencies first")
metadata = plistlib.loads((app/"Contents/Info.plist").read_bytes())
(bundle/"Contents/MacOS").mkdir(parents=True,exist_ok=True)
shutil.copy2("mac-build/VeylumaCamera",bundle/"Contents/MacOS/VeylumaCamera")
shutil.copy2("mac-build/libveyluma.dylib",bridge)
shutil.copy2(os.environ["APP_PROFILE"],app/"Contents/embedded.provisionprofile")
shutil.copy2(os.environ["CAMERA_PROFILE"],bundle/"Contents/embedded.provisionprofile")
(bundle/"Contents/Info.plist").write_bytes(plistlib.dumps({
    "CFBundleIdentifier":extension,"CFBundleExecutable":"VeylumaCamera",
    "CFBundleName":"VeylumaCam Camera","CFBundlePackageType":"SYSX",
    "CFBundleShortVersionString":metadata["CFBundleShortVersionString"],
    "CFBundleVersion":metadata["CFBundleVersion"],
    "LSMinimumSystemVersion":"13.0",
    "NSSystemExtensionUsageDescription":"Make edited video available to camera apps.",
    "CMIOExtension":{"CMIOExtensionMachServiceName":service}
}))
sign(bridge)
sign(bundle,dict(entitlements(extension),**{"com.apple.security.app-sandbox":True}))
sign(app,dict(entitlements(identifier),**{"com.apple.developer.system-extension.install":True,
                                         "com.apple.security.device.camera":True}))
subprocess.run(["codesign","--verify","--strict","--deep",str(app)],check=True)

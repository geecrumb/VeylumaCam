"""Package a desktop test build on its target platform."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

def run(*args, **kwargs):
    subprocess.run(args, check=True, **kwargs)


def smoke(*cmd):
    with tempfile.TemporaryDirectory() as temp:
        result = Path(temp) / "preview.txt"
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", VEYLUMA_CHECK=str(result))
        run(*cmd, "--smoke-test", env=env, timeout=120)
        status = result.read_text() if result.exists() else 'No preview result'
        print('Packaged client:',status,flush=True)
        if status != "offline blur and replacement ok":
            raise RuntimeError("The packaged preview did not start")


def main():
    from studio import download_model, BUNDLED
    download_model(BUNDLED)
    signing = sys.platform == "darwin" and bool(os.environ.get("APPLE_SIGN_IDENTITY"))
    flags = []
    if signing:
        run("bash", "native/mac/build.sh")
        flags = ["--codesign-identity", os.environ["APPLE_SIGN_IDENTITY"]]
    run(sys.executable, "-m", "PyInstaller", *flags, "--noconfirm", "--windowed",
        "--add-data", "model:model", "--onedir", "--name", "VeylumaCam", "--collect-all", "mediapipe",
        "--collect-all", "imageio_ffmpeg",
        "--hidden-import", "PIL.ImageQt", "--exclude-module", "PyQt6",
        "--exclude-module", "PyQt5", "--osx-bundle-identifier", "com.geecrumb.veylumacam",
        "app.py")
    output = Path("packages")
    output.mkdir(exist_ok=True)
    folder = Path("dist/VeylumaCam")
    if sys.platform == "win32":
        shutil.copy2("win-build/Release/VeylumaCamera.dll", folder)
        shutil.copy2("native/CameraSetup.ps1", folder)
        smoke(folder / "VeylumaCam.exe")
        shutil.make_archive(str(output / "VeylumaCam-Windows-x64"), "zip", "dist", folder.name)
    elif sys.platform == "darwin":
        bundle = folder.with_suffix(".app")
        run("plutil", "-replace", "NSCameraUsageDescription", "-string",
            "Preview and process your webcam feed locally.", bundle / "Contents/Info.plist")
        if signing:
            run(sys.executable, "native/mac/embed.py")
        else:
            run("codesign", "--force", "--sign", "-", bundle)
        run("codesign", "--verify", "--deep", bundle)
        smoke(bundle / "Contents/MacOS/VeylumaCam")
        run("ditto", "-c", "-k", "--keepParent", bundle, output / "VeylumaCam-macOS-arm64.zip")
    else:
        # MediaPipe loads this library by exact filename via ctypes. PyInstaller
        # can classify the .so as a CPython extension and rename it.
        import importlib.util
        mp_root = Path(importlib.util.find_spec("mediapipe").origin).parent
        lib = Path("tasks/c/libmediapipe.so")
        dest = folder / "_internal/mediapipe" / lib
        dest.parent.mkdir(parents=True, exist_ok=True)
        print("MediaPipe library before staging:",list(dest.parent.glob("*.so*")),flush=True)
        if dest.is_symlink():
            dest.unlink()
        shutil.copy2(mp_root / lib, dest)
        run("ldd", dest, env=dict(os.environ, LD_LIBRARY_PATH=str((folder/"_internal").resolve())))
        shutil.copy2("veylumacam-pw",folder)
        folder.joinpath("AppRun").symlink_to("VeylumaCam")
        folder.joinpath("veyluma.desktop").write_text(
            "[Desktop Entry]\nType=Application\nName=VeylumaCam\n"
            "Exec=VeylumaCam\nIcon=veyluma\nCategories=AudioVideo;Video;\n")
        folder.joinpath("veyluma.svg").write_text(
            '<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128">'
            '<rect width="128" height="128" rx="26" fill="#101622"/>'
            '<circle cx="64" cy="64" r="40" fill="none" stroke="#79e6c6" stroke-width="10"/>'
            '<circle cx="64" cy="64" r="18" fill="#79e6c6"/></svg>')
        target = output / "VeylumaCam-Linux-x86_64.AppImage"
        run("./appimagetool", "--appimage-extract-and-run", folder, target,
            env=dict(os.environ, ARCH="x86_64"))
        smoke(target, "--appimage-extract-and-run")


if __name__ == "__main__":
    main()

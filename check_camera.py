"""Integration checks on disposable GitHub runners only."""
from pathlib import Path
import tempfile
import os
import subprocess
import sys
import time
from PIL import Image
from camera import open_camera
from studio import ffmpeg


def check():
    cam = open_camera((1280,720),30)
    try:
        picture = Image.new("RGB",(1280,720),(227,51,19))
        cam.send(picture)
        if sys.platform == "win32":
            proc = subprocess.Popen([ffmpeg(),"-v","error","-f","dshow","-i","video=VeylumaCam",
                "-frames:v","1","-vf","scale=1:1","-pix_fmt","rgb24","-f","rawvideo","-"],
                stdout=subprocess.PIPE)
            try:
                for _ in range(250):
                    if proc.poll() is not None:
                        break
                    cam.send(picture)
                    time.sleep(.04)
                rgb = proc.communicate(timeout=3)[0]
                print("Received RGB",list(rgb))
                assert len(rgb)==3 and rgb[0]>180 and rgb[1]<85 and rgb[2]<55
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
        else:
            import json
            time.sleep(.5)
            nodes = json.loads(subprocess.check_output(["pw-dump"],timeout=10))
            props = [n["info"]["props"] for n in nodes if n["type"]=="PipeWire:Interface:Node"]
            assert any(n.get("node.name")=="veylumacam" and n.get("media.class")=="Video/Source" for n in props)
            print("PipeWire video source detected")
    finally:
        cam.close()


if __name__ == "__main__":
    if sys.platform == "linux":
        with tempfile.TemporaryDirectory() as temp:
            os.environ["XDG_RUNTIME_DIR"] = temp
            p = subprocess.Popen(["pipewire"])
            try:
                time.sleep(1)
                check()
            finally:
                p.terminate()
                p.wait()
    elif sys.platform == "win32":
        dll = str(Path("win-build/Release/VeylumaCamera.dll").resolve())
        subprocess.run(["regsvr32.exe","/s",dll],check=True)
        try:
            check()
        finally:
            subprocess.run(["regsvr32.exe","/s","/u",dll],check=True)

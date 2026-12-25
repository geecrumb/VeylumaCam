"""Private, local camera transports. Optional Linux V4L2 transport."""
import ctypes
import mmap
import os
from pathlib import Path
import queue
import struct
import subprocess
import sys
import threading
from PIL import Image

ROOT = Path(sys.executable if getattr(sys,'frozen',False) else __file__).resolve().parent
WIN_CLSID = '{922BEAB1-7373-419A-8E64-4787787816EA}'


class WindowsCamera:
    device = 'VeylumaCam · 720p'
    size = 1280*720*3+16
    def __init__(self):
        import winreg
        try:
            with winreg.OpenKey(winreg.HKEY_CLASSES_ROOT,'CLSID\\'+WIN_CLSID+'\\InprocServer32'):
                pass
        except FileNotFoundError:
            raise RuntimeError('Install the included VeylumaCamera.dll first. See the camera setup guide.')
        self.tick = ctypes.windll.kernel32.GetTickCount64
        self.tick.restype = ctypes.c_uint64
        self.buf = mmap.mmap(-1,self.size,tagname=r'Local\VeylumaCam.video.v1')
        self.index = 0

    def send(self, image):
        if image.size != (1280,720):
            image = image.resize((1280,720),Image.Resampling.BILINEAR)
        pixels = image.tobytes('raw','BGR',0,-1)
        self.index += 2
        self.buf[:8] = struct.pack('<Q', self.index-1)
        self.buf[16:] = pixels
        self.buf[8:16] = struct.pack('<Q',self.tick())
        self.buf[:8] = struct.pack('<Q',self.index)

    def close(self):
        self.buf[:] = bytes(self.size)
        self.buf.close()


class PipeWireCamera:
    device = 'VeylumaCam · PipeWire'
    def __init__(self, size, fps):
        helper = ROOT/'veylumacam-pw'
        if not helper.is_file():
            raise RuntimeError('Build veylumacam-pw first. See the camera setup guide.')
        env = os.environ.copy()
        env['LD_LIBRARY_PATH'] = env.get('LD_LIBRARY_PATH_ORIG','')
        self.proc = subprocess.Popen([str(helper),*map(str,size),str(fps)],env=env,
                                     stdin=subprocess.PIPE,stdout=subprocess.PIPE)
        ready = queue.Queue()
        threading.Thread(target=lambda:ready.put(self.proc.stdout.readline()),daemon=True).start()
        try:
            if ready.get(timeout=5) != b'READY\n':
                raise RuntimeError('Cannot connect to PipeWire. Check the user session and libpipewire.')
        except queue.Empty:
            self.close()
            raise RuntimeError('PipeWire did not start the camera in time.')
        except Exception:
            self.close()
            raise
        self.pending = queue.Queue(1)
        self.thread = threading.Thread(target=self.write_frames,daemon=True)
        self.thread.start()

    def write_frames(self):
        try:
            while True:
                data = self.pending.get()
                if data is None:
                    return
                self.proc.stdin.write(data)
                self.proc.stdin.flush()
        except OSError:
            return

    def send(self, image):
        if self.proc.poll() is not None or not self.thread.is_alive():
            raise RuntimeError('PipeWire camera disconnected.')
        if not self.pending.full():
            self.pending.put_nowait(image.tobytes())

    def close(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        if hasattr(self,'thread'):
            try:
                self.pending.put_nowait(None)
            except queue.Full:
                pass
            self.thread.join(timeout=2)
        self.proc.stdout.close()
        try:
            self.proc.stdin.close()
        except OSError:
            pass


def open_camera(size,fps,backend="auto"):
    if sys.platform == 'win32':
        return WindowsCamera()
    if sys.platform == 'linux':
        from v4l2_output import device_path, LoopbackCamera
        if backend == 'v4l2' or (backend == 'auto' and device_path()):
            return LoopbackCamera(size,fps)
        return PipeWireCamera(size,fps)
    if sys.platform == 'darwin':
        return MacCamera()
    raise RuntimeError('Unsupported camera platform')


class MacCamera:
    device = 'VeylumaCam · 720p'
    def __init__(self):
        bridge = ROOT.parent/'Frameworks/libveyluma.dylib'
        if not bridge.exists():
            raise RuntimeError('The macOS camera extension needs a signed distribution build.')
        self.lib = ctypes.CDLL(str(bridge))
        self.lib.vey_send.argtypes = [ctypes.c_char_p]
        if self.lib.vey_open():
            self.lib.vey_activate()
            raise RuntimeError('Check camera extension approval in System Settings, then retry.')

    def send(self,image):
        if image.size != (1280,720):
            image = image.resize((1280,720),Image.Resampling.BILINEAR)
        if self.lib.vey_send(image.convert('RGBA').tobytes('raw','BGRA')):
            raise RuntimeError('The camera extension stopped accepting video.')

    def close(self):
        self.lib.vey_close()

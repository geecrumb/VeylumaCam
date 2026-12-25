"""Write YUYV frames to a dedicated Linux v4l2loopback device."""
import fcntl
import os
from pathlib import Path
import struct
import numpy as np

# linux/videodev2.h, Linux x86-64 ABI
QUERYCAP, SET_FORMAT, SET_PARAMS = 0x80685600, 0xc0d05605, 0xc0cc5616
OUTPUT = 2
SETUP = ('No VeylumaCam loopback device found. Install v4l2loopback and the headers '
         'for your kernel, then load the module with exclusive_caps=1 card_label=VeylumaCam. '
         'See the Discord setup in the README.')


def device_path():
    for path in sorted(Path('/sys/class/video4linux').glob('video[0-9]*/name')):
        try:
            if path.read_text().strip() == 'VeylumaCam':
                return '/dev/' + path.parent.name
        except OSError:
            continue
    return None


def yuyv(image):
    # Pillow produces full-range YCbCr. Convert to video range and average
    # chroma across each horizontal pair for packed Y0 U Y1 V.
    src = np.asarray(image.convert('YCbCr'))
    out = np.empty((*src.shape[:2],2),dtype=np.uint8)
    y = src[:,:,0].astype(np.uint16)
    out[:,:,0] = 16 + (y*219+127)//255
    for pos in range(2):
        c = src[:,:,pos+1]
        pair = c[:,::2].astype(np.uint32) + c[:,1::2]
        out[:,pos::2,1] = 16 + (pair*224+255)//510
    return out.tobytes()


class LoopbackCamera:
    def __init__(self,size,fps):
        path = device_path()
        if not path:
            raise RuntimeError(SETUP)
        self.device = 'VeylumaCam · ' + path
        self.size = size
        self.fd = os.open(path,os.O_RDWR|os.O_NONBLOCK|os.O_CLOEXEC)
        try:
            caps = bytearray(104)
            fcntl.ioctl(self.fd,QUERYCAP,caps)
            flags,device_flags = struct.unpack_from('=II',caps,84)
            if flags & 0x80000000:
                flags = device_flags
            if caps[:16].split(b'\0')[0] != b'v4l2 loopback' or not flags & OUTPUT:
                raise RuntimeError(f'{path} is not a free v4l2loopback output. Close other producers.')
            w,h = size
            fmt = bytearray(208)
            struct.pack_into('=I4xII4sIIII',fmt,0,OUTPUT,w,h,b'YUYV',1,w*2,w*h*2,1)
            fcntl.ioctl(self.fd,SET_FORMAT,fmt)
            if struct.unpack_from('=II4s',fmt,8) != (w,h,b'YUYV') or struct.unpack_from('=I',fmt,24)[0] != w*2:
                raise RuntimeError('Camera format locked. Close receiving apps and restart output.')
            params = bytearray(204)
            struct.pack_into('=I8xII',params,0,OUTPUT,1,fps)
            fcntl.ioctl(self.fd,SET_PARAMS,params)
        except Exception:
            self.close()
            raise

    def send(self,image):
        if image.size != self.size:
            raise ValueError('Unexpected loopback frame size')
        data = yuyv(image)
        try:
            if os.write(self.fd,data) != len(data):
                raise RuntimeError('Incomplete virtual camera frame')
        except BlockingIOError:
            pass

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
            self.fd = None

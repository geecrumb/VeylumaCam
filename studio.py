"""Frame processing and local output. All images are RGB."""
import hashlib
import sys
import tempfile
import shutil
import subprocess
import time
import urllib.request
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter, ImageOps

MODEL = 'https://storage.googleapis.com/mediapipe-models/image_segmenter/selfie_multiclass_256x256/float32/1/selfie_multiclass_256x256.tflite'


MODEL_SHA = 'c6748b1253a99067ef71f7e26ca71096cd449baefa8f101900ea23016507e0e0'
BUNDLED = Path(__file__).resolve().parent/'model'/'people-v1.tflite'


def verified(data):
    if hashlib.sha256(data).hexdigest() != MODEL_SHA:
        raise ValueError('Segmentation model checksum mismatch. Please reinstall the client.')
    return data


def download_model(target):
    target.parent.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen(MODEL, timeout=45) as response:
        data = verified(response.read(24*1024*1024))
    with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as tmp:
        tmp.write(data)
    Path(tmp.name).replace(target)
    return data


def model_bytes():
    if BUNDLED.is_file():
        return verified(BUNDLED.read_bytes())
    if getattr(sys, 'frozen', False):
        raise FileNotFoundError('Missing offline model. Please reinstall the complete package.')
    cache = Path.home()/'.veylumacam'/BUNDLED.name
    if cache.is_file():
        data = cache.read_bytes()
        if hashlib.sha256(data).hexdigest() == MODEL_SHA:
            return data
    return download_model(cache)


def ffmpeg():
    try:
        from imageio_ffmpeg import get_ffmpeg_exe
        return get_ffmpeg_exe()
    except ImportError:
        return shutil.which('ffmpeg') or 'ffmpeg'


def frame(image, size, zoom=100, x=50, y=50, brightness=0, contrast=100, mirror=False):
    w, h = image.size
    scale = min(w / size[0], h / size[1]) * 100 / zoom
    a, b = [v * scale for v in size]
    left, top = (w-a)*x/100, (h-b)*y/100
    out = image.resize(size, Image.Resampling.BILINEAR,
                       box=(left, top, min(w,left+a), min(h,top+b)))
    if contrast != 100 or brightness:
        lut = [max(0,min(255,round((i-128)*contrast/100+128+brightness))) for i in range(256)]
        out = out.point(lut*3)
    return ImageOps.mirror(out) if mirror else out


def person_alpha(background, strength=50):
    # Preserve the old soft mask at 50. Stronger settings also downweight
    # MediaPipe class 5 (accessories and other ambiguous objects) in mask().
    t = (strength-50)/50
    center = .5 + .39*t
    width = .70 - .54*abs(t)
    return np.clip((1-background-center+width/2)*(255/width),0,255).round().astype('uint8')


class People:
    def __init__(self):
        import mediapipe as mp
        self.mp = mp
        vision = mp.tasks.vision
        self.model = vision.ImageSegmenter.create_from_options(vision.ImageSegmenterOptions(
            base_options=mp.tasks.BaseOptions(model_asset_buffer=model_bytes()),
            output_confidence_masks=True, output_category_mask=False))

    def mask(self, image, strength=50):
        small = image.resize((384,216), Image.Resampling.BILINEAR)
        result = self.model.segment(self.mp.Image(image_format=self.mp.ImageFormat.SRGB,
                                                  data=np.array(small)))
        background = result.confidence_masks[0].numpy_view().squeeze()
        if strength > 50 and len(result.confidence_masks) >= 6:
            other = result.confidence_masks[5].numpy_view().squeeze()
            background = background + other*((strength-50)/50)
        alpha = person_alpha(background,strength)
        return Image.fromarray(alpha).resize(image.size, Image.Resampling.BILINEAR)


class Backdrop:
    def __init__(self, path, size):
        self.size = size
        self.path = path
        self.pipe = None
        self.still = None
        if Path(path).suffix.lower() in ('.jpg','.jpeg','.png','.webp','.bmp'):
            with Image.open(path) as im:
                self.still = ImageOps.fit(ImageOps.exif_transpose(im).convert('RGB'),size)
        else:
            self.open()

    def open(self):
        w,h = self.size
        self.pipe = subprocess.Popen([ffmpeg(),'-v','error','-nostdin','-protocol_whitelist','file',
            '-i',self.path,'-an','-vf',f'fps=25,scale={w}:{h}:force_original_aspect_ratio=increase,crop={w}:{h}',
            '-f','rawvideo','-pix_fmt','rgb24','-'], stdout=subprocess.PIPE)
        self.start = time.monotonic()
        self.index = -1

    def get(self):
        if self.still is not None:
            return self.still
        count = self.size[0]*self.size[1]*3
        target = int((time.monotonic()-self.start)*25)
        while self.index < target:
            data = self.pipe.stdout.read(count)
            if len(data) != count:
                if self.index == -1:
                    raise ValueError('Cannot decode the selected media')
                self.close()
                self.open()
                target = 0
                continue
            self.last = Image.frombytes('RGB', self.size, data)
            self.index += 1
        return self.last

    def close(self):
        if self.pipe:
            self.pipe.kill()
            self.pipe.stdout.close()
            self.pipe.wait()
            self.pipe = None


def composite(image, mask, radius, media=None):
    if media:
        back = media.get()
    else:
        w,h = image.size
        back = image.resize((w//4,h//4)).filter(ImageFilter.GaussianBlur(radius/4)).resize(image.size)
    return Image.composite(image, back, mask)


class Recorder:
    def __init__(self, path, size, fps, bitrate):
        self.pipe = subprocess.Popen([ffmpeg(),'-v','error','-n','-f','rawvideo','-pix_fmt','rgb24',
            '-s', '%dx%d'%size,'-r',str(fps),'-i','-','-an','-c:v','libx264','-preset','veryfast',
            '-pix_fmt','yuv420p','-b:v',f'{bitrate}k','-movflags','+faststart',path],stdin=subprocess.PIPE)
        self.fps = fps
        self.start = time.monotonic()
        self.count = 0

    def write(self, image):
        target = round((time.monotonic()-self.start)*self.fps)+1
        data = image.tobytes()
        while self.count < target:
            self.pipe.stdin.write(data)
            self.count += 1

    def close(self):
        try:
            self.pipe.stdin.close()
        finally:
            if self.pipe.wait():
                raise RuntimeError('Could not save the MP4 file')

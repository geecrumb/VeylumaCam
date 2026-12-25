import unittest
from tempfile import TemporaryDirectory
from pathlib import Path
from PIL import Image, ImageDraw
from studio import Backdrop, Recorder, frame, composite


class Tests(unittest.TestCase):
    def setUp(self):
        self.size = (160,90)
        self.red = Image.new('RGB',self.size,'red')
        self.blue = Image.new('RGB',self.size,'blue')
        self.tmp = TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)

    def test_crop_and_light(self):
        img = self.red.copy()
        img.paste(self.blue,(80,0))
        self.assertEqual(frame(img,self.size,zoom=300,x=100).getpixel((0,0)),(0,0,255))
        self.assertEqual(frame(img,self.size,brightness=20,mirror=True).getpixel((0,0)),(20,20,255))
        self.assertEqual(frame(img,self.size,contrast=0).getpixel((0,0)),(128,)*3)

    def test_two_regions(self):
        mask = Image.new('L',self.size)
        for x in (20,120):
            ImageDraw.Draw(mask).ellipse((x-10,20,x+10,60),fill=255)
        path = self.tmp.name+'/test.png'
        self.blue.save(path)
        out = composite(self.red,mask,10,Backdrop(path,self.size))
        self.assertEqual([out.getpixel((x,40)) for x in (20,80,120)],[(255,0,0),(0,0,255),(255,0,0)])

    def test_blur(self):
        img = self.red.copy()
        img.paste(self.blue,(80,0))
        out = composite(img,Image.new('L',self.size),20)
        self.assertGreater(out.getpixel((70,40))[2],0)

    def test_gif(self):
        path = self.tmp.name+'/test.gif'
        self.red.save(path,save_all=True,append_images=[self.blue],duration=200)
        bg = Backdrop(path,self.size)
        self.addCleanup(bg.close)
        self.assertGreater(bg.get().getpixel((1,1))[0],200)
        bg.start -= .24
        self.assertGreater(bg.get().getpixel((1,1))[2],200)

    def test_mp4(self):
        path = self.tmp.name+'/test.mp4'
        rec = Recorder(path,self.size,25,1000)
        rec.start -= .3
        rec.write(self.red)
        rec.close()
        self.assertTrue(Path(path).stat().st_size)
        bg = Backdrop(path,self.size)
        self.addCleanup(bg.close)
        self.assertGreater(bg.get().getpixel((1,1))[0],200)


class ModelTests(unittest.TestCase):
    def test_offline_bundle(self):
        import studio
        import hashlib
        from unittest.mock import patch
        with TemporaryDirectory() as tmp, patch.object(studio.sys, 'frozen', True, create=True), \
                patch.object(studio, 'BUNDLED', Path(tmp)/'model'), \
                patch.object(studio.urllib.request, 'urlopen') as network:
            with self.assertRaises(FileNotFoundError):
                studio.model_bytes()
            studio.BUNDLED.write_bytes(b'wrong')
            with self.assertRaises(ValueError):
                studio.model_bytes()
            studio.BUNDLED.write_bytes(b'valid')
            with patch.object(studio, 'MODEL_SHA', hashlib.sha256(b'valid').hexdigest()):
                self.assertEqual(studio.model_bytes(), b'valid')
            network.assert_not_called()

import sys
import os
import time
from pathlib import Path
from collections import deque

import numpy as np
from PIL import Image
from PySide6.QtCore import Qt, QThread, Signal, QTimer, QCameraPermission
from PySide6.QtGui import QPixmap, QImage, QIcon
from PySide6.QtMultimedia import QCamera, QMediaDevices, QMediaCaptureSession, QVideoSink
from PySide6.QtWidgets import (QApplication,QWidget,QLabel,QPushButton,QSlider,QComboBox,
    QVBoxLayout,QHBoxLayout,QFileDialog,QCheckBox,QSpinBox,QMessageBox,QSizePolicy,QFrame)
from studio import People, Backdrop, Recorder, frame, composite


def qt_image(image):
    return QImage(image.tobytes(), image.width, image.height, image.width*3, QImage.Format_RGB888).copy()


class Engine(QThread):
    preview = Signal(QImage)
    failure = Signal(str)
    output_error = Signal(str)
    state = Signal(str)

    def __init__(self, size, fps, options):
        super().__init__()
        self.size, self.fps, self.options = size, fps, options
        self.queue = deque(maxlen=1)

    def run(self):
        people = media = camera = record = None
        output_failed = False
        due = time.monotonic()
        last = due
        try:
            while not self.isInterruptionRequested():
                if not self.queue:
                    if time.monotonic()-last > 8:
                        raise RuntimeError('No video signal. Check the source and camera permissions.')
                    self.msleep(5)
                    continue
                q = self.queue.pop()
                last = time.monotonic()
                settings, mode, blur, path, live, dest, kbps, strength, backend = self.options
                rgb = q.convertToFormat(QImage.Format_RGB888)
                raw = Image.frombytes('RGB', (rgb.width(),rgb.height()), bytes(rgb.constBits()),
                                      'raw','RGB',rgb.bytesPerLine())
                image = frame(raw,self.size,**settings)
                if mode != 2 and media:
                    media.close()
                    media = None
                if mode:
                    if people is None:
                        self.state.emit('Loading segmentation model …')
                        people = People()
                    if mode == 2 and (not media or media.path != path):
                        if media:
                            media.close()
                        media = Backdrop(path,self.size)
                    image = composite(image,people.mask(image,strength),blur,media if mode == 2 else None)
                if not live:
                    output_failed = False
                    if camera:
                        camera.close()
                        camera = None
                elif not output_failed:
                    try:
                        if not camera:
                            from camera import open_camera
                            camera = open_camera(self.size,self.fps,backend)
                        camera.send(image)
                    except (OSError,RuntimeError) as error:
                        if camera:
                            camera.close()
                            camera = None
                        output_failed = True
                        self.output_error.emit(str(error))
                if record and (not dest or record.path != dest):
                    old,record = record,None
                    old.close()
                if dest:
                    if not record:
                        record = Recorder(dest,self.size,self.fps,kbps)
                        record.path = dest
                    record.write(image)
                self.preview.emit(qt_image(image))
                self.state.emit((camera.device if camera else 'Preview only') +
                                ('   •   Recording MP4' if record else ''))
                due = max(due+1/self.fps,time.monotonic())
                self.msleep(max(0,int((due-time.monotonic())*1000)))
        except Exception as error:
            if '--smoke-test' in sys.argv:
                import traceback
                self.failure.emit(traceback.format_exc())
            else:
                self.failure.emit(str(error))
        finally:
            for obj in (camera,record,media,people.model if people else None):
                if obj:
                    try:
                        obj.close()
                    except Exception as error:
                        self.failure.emit(str(error))


def pattern():
    y,x = np.mgrid[:720,:1280]
    colors = np.array([[14,23,42],[30,53,85],[30,103,127],[43,170,165],
                       [123,230,197],[253,207,147],[251,138,104],[191,83,98]],dtype='uint8')
    rings = np.hypot(x-640,y-360)
    idx = np.where(rings<250,7-x//160,x//160)
    arr = colors[idx]
    arr[(abs(rings-250)<2)|(abs(rings-140)<2)|(abs(x-640)<1)|(abs(y-360)<1)] = 255
    return qt_image(Image.fromarray(arr))


class Studio(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('VeylumaCam')
        self.resize(1160,800)
        self.setStyleSheet("""
        QWidget {background:#101622;color:#e9f1fb;font:14px 'Segoe UI',sans-serif}
        QPushButton,QComboBox,QSpinBox {padding:7px;background:#233248;border-radius:6px}
        QPushButton:hover {background:#324965}
        QPushButton:checked,#go {background:#79e6c6;color:#102334;font-weight:bold}
        QWidget:disabled {color:#73849b}
        QLabel#title {font-size:26px;font-weight:bold;color:#79e6c6}
        QFrame#panel {background:#151f30;border-radius:12px}
        #panel QLabel,#panel QSlider,#panel QCheckBox {background:transparent}
        QLabel#group {font-weight:bold;color:#98b3d4}
        QSlider::groove:horizontal {height:4px;background:#344760}
        QSlider::sub-page:horizontal {background:#79e6c6}
        QSlider::handle:horizontal {width:14px;margin:-5px 0;border-radius:7px;background:#79e6c6}
        """)
        root = QVBoxLayout(self)
        root.setContentsMargins(18,12,18,18)
        root.setSpacing(12)
        controls = QHBoxLayout()
        controls.setSpacing(12)
        def panel(name,caption,color):
            box = QFrame()
            box.setObjectName('panel')
            layout = QVBoxLayout(box)
            layout.setContentsMargins(16,12,16,14)
            layout.setSpacing(8)
            heading = QLabel(name)
            heading.setStyleSheet(f'color:{color};font-size:23px;font-weight:bold')
            sub = QLabel(caption)
            sub.setAlignment(Qt.AlignRight|Qt.AlignVCenter)
            sub.setStyleSheet('color:#a7bbd5;font-size:13px')
            row(layout,heading,sub)
            controls.addWidget(box,1)
            return layout
        def row(parent,*widgets):
            layout = QHBoxLayout()
            parent.addLayout(layout)
            for w in widgets:
                layout.addWidget(w)
        def label(s, name='group'):
            w = QLabel(s)
            w.setObjectName(name)
            return w
        def combo(values):
            w = QComboBox()
            w.addItems(values)
            return w
        self.status = QLabel('Ready')
        self.status.setAlignment(Qt.AlignRight|Qt.AlignVCenter)
        logo = QPixmap(str(Path(__file__).with_name('logo.png')))
        if logo.isNull():
            logo = QPixmap(str(Path(__file__).parent/'docs/logo.png'))
        self.setWindowIcon(QIcon(logo))
        mark = QLabel()
        mark.setFixedSize(52,52)
        mark.setPixmap(logo.scaled(52,52,Qt.KeepAspectRatio,Qt.SmoothTransformation))
        row(root,mark,label('VeylumaCam','title'),self.status)
        vey = panel('Vey','Veil · Background','#79e6c6')
        luma = panel('Luma','Light & framing','#ffce91')
        cam = panel('Cam','Camera & output','#8ebffd')
        self.devices = [d for d in QMediaDevices.videoInputs() if 'veylumacam' not in d.description().lower()]
        self.source = combo([d.description() for d in self.devices]+['Test pattern'])
        self.res = combo(['1280 × 720','1920 × 1080','640 × 360'])
        self.rate = combo(['30 FPS','25 FPS','15 FPS'])
        self.go = QPushButton('Start')
        self.go.setObjectName('go')
        self.go.clicked.connect(self.toggle)
        self.source.setMinimumWidth(90)
        self.source.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Fixed)
        self.go.setMinimumWidth(75)
        row(cam,self.source,self.go)
        row(cam,self.res,self.rate)
        self.view = QLabel('Choose a source and click Start')
        self.view.setAlignment(Qt.AlignCenter)
        self.view.setStyleSheet('background:#080e18;color:#93aac6;border-radius:12px')
        self.view.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Ignored)
        root.addWidget(self.view,1)
        root.addLayout(controls)
        self.backend = combo(['Automatic','Discord · V4L2','PipeWire'])
        if sys.platform == 'linux':
            row(cam,label('Output'),self.backend)
            tip = QLabel('For Discord, choose V4L2 and start virtual output before opening Discord.')
            tip.setStyleSheet('color:#99abc3;font-size:12px')
            tip.setWordWrap(True)
            cam.addWidget(tip)
        self.live = QPushButton('Virtual camera')
        self.rec = QPushButton('Record MP4')
        for button in (self.live,self.rec):
            button.setCheckable(True)
            button.setEnabled(False)
        self.kbps = QSpinBox()
        self.kbps.setRange(250,50000)
        self.kbps.setValue(5000)
        self.kbps.setSuffix(' kbit/s')
        cam.addWidget(self.live)
        row(cam,self.kbps,self.rec)
        self.sliders = {}
        def slider(key,name,low,high,start):
            w = QSlider(Qt.Horizontal)
            w.setRange(low,high)
            w.setValue(start)
            value = QLabel(str(start))
            value.setFixedWidth(36)
            w.valueChanged.connect(lambda n:value.setText(str(n)))
            title = QLabel(name)
            title.setFixedWidth(105)
            value.setAlignment(Qt.AlignRight|Qt.AlignVCenter)
            target = vey if key in ('strength','blur') else luma
            row(target,title,w,value)
            self.sliders[key] = w
        slider('brightness','Brightness',-100,100,0)
        slider('contrast','Contrast',0,200,100)
        slider('zoom','Zoom %',100,400,100)
        slider('x','Horizontal',0,100,50)
        slider('y','Vertical',0,100,50)
        self.mirror = QCheckBox('Mirror horizontally')
        reset = QPushButton('Reset image')
        reset.setToolTip('Reset background, light, framing and mirror settings')
        row(luma,self.mirror,reset)
        self.mode = combo(['Original','Blur','Image, GIF or video'])
        vey.addWidget(self.mode)
        slider('strength','Cutout %',0,100,50)
        self.sliders['strength'].setToolTip('Higher removes more background and accessories. Lower restores hair and fine edges.')
        slider('blur','Blur strength',1,60,20)
        self.file = QPushButton('Choose media…')
        self.file.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Fixed)
        vey.addWidget(self.file)
        info = QLabel('Background effects work offline. Frames are processed locally.'
                      if getattr(sys,'frozen',False) else 'Source builds download the model once. Frames are processed locally.')
        info.setWordWrap(True)
        info.setStyleSheet('color:#99abc3;font-size:12px')
        vey.addWidget(info)
        self.path = self.dest = ''
        self.worker = self.cam = None
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.feed_test)
        self.session = QMediaCaptureSession(self)
        self.sink = QVideoSink(self)
        self.session.setVideoSink(self.sink)
        self.sink.videoFrameChanged.connect(self.feed)
        self.file.clicked.connect(self.choose)
        self.mode.currentIndexChanged.connect(self.sync)
        self.mirror.toggled.connect(self.sync)
        self.backend.currentIndexChanged.connect(self.sync)
        self.live.toggled.connect(self.sync)
        self.rec.clicked.connect(self.record)
        reset.clicked.connect(self.reset)
        for w in self.sliders.values():
            w.valueChanged.connect(self.sync)
        self.sync()

    def reset(self):
        for key,val in dict(brightness=0,contrast=100,zoom=100,x=50,y=50,strength=50,blur=20).items():
            self.sliders[key].setValue(val)
        self.mode.setCurrentIndex(0)
        self.mirror.setChecked(False)

    def choose(self):
        name,_ = QFileDialog.getOpenFileName(self,'Background','','Media (*.jpg *.png *.jpeg *.webp *.bmp *.gif *.mp4 *.mov *.mkv *.webm)')
        if name:
            self.path = name
            self.file.setText(Path(name).name[:27])
            self.mode.setCurrentIndex(2)
            self.sync()

    def record(self, enabled):
        if enabled:
            name,_ = QFileDialog.getSaveFileName(self,'New MP4','','MP4 (*.mp4)')
            if name and not name.lower().endswith('.mp4'):
                name += '.mp4'
            if name and Path(name).exists():
                QMessageBox.warning(self,'Recording','Choose a filename that does not already exist.')
                name = ''
            self.dest = name
        else:
            self.dest = ''
        self.rec.setChecked(bool(self.dest))
        self.rec.setText('Stop recording' if self.dest else 'Record MP4')
        self.kbps.setEnabled(not self.dest)
        self.sync()

    def sync(self):
        values = {k:w.value() for k,w in self.sliders.items()}
        blur = values.pop('blur')
        strength = values.pop('strength')
        self.sliders['strength'].setEnabled(self.mode.currentIndex() != 0)
        self.backend.setEnabled(not self.live.isChecked())
        backend = ['auto','v4l2','pipewire'][self.backend.currentIndex()]
        values['mirror'] = self.mirror.isChecked()
        mode = self.mode.currentIndex()
        self.sliders['blur'].setEnabled(mode == 1)
        if mode == 2 and not self.path:
            mode = 1
            self.file.setText('Choose media · Blur active')
        self.options = values,mode,blur,self.path,self.live.isChecked(),self.dest,self.kbps.value(),strength,backend
        if self.worker:
            self.worker.options = self.options

    def feed_test(self):
        self.worker.queue.append(self.test)

    def feed(self, video):
        if self.worker and self.cam and video.isValid():
            image = video.toImage()
            if not image.isNull():
                self.worker.queue.append(image)

    def toggle(self):
        if self.worker:
            self.stop()
            return
        idx = self.source.currentIndex()
        if idx < len(self.devices) and sys.platform == 'darwin':
            perm = QCameraPermission()
            app = QApplication.instance()
            status = app.checkPermission(perm)
            if status == Qt.PermissionStatus.Undetermined:
                app.requestPermission(perm,lambda _:self.toggle())
                return
            if status == Qt.PermissionStatus.Denied:
                self.status.setText('Allow camera access in macOS')
                return
        self.sync()
        size = [(1280,720),(1920,1080),(640,360)][self.res.currentIndex()]
        fps = int(self.rate.currentText().split()[0])
        self.worker = Engine(size,fps,self.options)
        self.worker.preview.connect(self.show_frame)
        self.worker.state.connect(self.status.setText)
        self.worker.output_error.connect(self.output_error)
        self.worker.failure.connect(self.error)
        self.worker.finished.connect(self.finished)
        self.go.setText('Stop')
        for w in (self.source,self.rate,self.res):
            w.setEnabled(False)
        self.live.setEnabled(True)
        self.rec.setEnabled(True)
        self.status.setText('Starting…')
        self.worker.start()
        if idx == len(self.devices):
            self.test = pattern()
            self.timer.start(1000//fps)
        else:
            device = self.devices[idx]
            self.cam = QCamera(device)
            formats = device.videoFormats()
            if formats:
                def score(f):
                    r = f.resolution()
                    return (f.maxFrameRate()<fps,abs(r.width()-size[0])+abs(r.height()-size[1]))
                self.cam.setCameraFormat(min(formats,key=score))
            self.session.setCamera(self.cam)
            self.cam.errorOccurred.connect(self.camera_error)
            self.cam.start()

    def camera_error(self,code,message):
        if self.worker:
            self.stop()
            self.error(message)

    def show_frame(self,image):
        self.view.setPixmap(QPixmap.fromImage(image).scaled(self.view.size(),Qt.KeepAspectRatio,Qt.SmoothTransformation))

    def stop(self):
        self.timer.stop()
        if self.cam:
            cam,self.cam = self.cam,None
            cam.stop()
            self.session.setCamera(None)
        self.worker.requestInterruption()
        for w in (self.go,self.live,self.rec):
            w.setEnabled(False)

    def output_error(self,message):
        self.live.setChecked(False)
        QMessageBox.warning(self,'Virtual camera',message)

    def error(self,message):
        if '--smoke-test' in sys.argv and 'VEYLUMA_CHECK' in os.environ:
            Path(os.environ['VEYLUMA_CHECK']).write_text(message)
            self.close()
            return
        QMessageBox.warning(self,'VeylumaCam',message)

    def finished(self):
        self.stop()
        self.worker = None
        self.live.setChecked(False)
        self.record(False)
        self.view.clear()
        self.status.setText('Stopped')
        self.go.setText('Start')
        for w in (self.go,self.source,self.rate,self.res):
            w.setEnabled(True)

    def closeEvent(self,event):
        if self.worker:
            self.stop()
            self.worker.wait()
        event.accept()


if __name__ == '__main__':
    app = QApplication(sys.argv)
    window = Studio()
    window.show()
    if '--smoke-test' in sys.argv:
        import mediapipe
        from camera import open_camera
        from studio import ffmpeg
        import subprocess
        subprocess.run([ffmpeg(), '-version'], check=True, stdout=subprocess.DEVNULL)
        import urllib.request
        def block_download(*args, **kwargs):
            raise RuntimeError("Unexpected network request in offline test")
        urllib.request.urlopen = block_download
        result_path = Path(os.environ['VEYLUMA_CHECK'])
        backdrop = result_path.with_suffix('.png')
        Image.new('RGB',(320,180),(250,15,164)).save(backdrop)
        window.mode.setCurrentIndex(1)
        window.source.setCurrentIndex(window.source.count()-1)
        window.toggle()

        def verify_preview():
            pix = window.view.pixmap()
            if pix is None or pix.isNull():
                QTimer.singleShot(100,verify_preview)
                return
            if window.mode.currentIndex() == 1:
                window.path = str(backdrop)
                window.mode.setCurrentIndex(2)
                QTimer.singleShot(100,verify_preview)
                return
            color = pix.toImage().pixelColor(pix.width()//8,pix.height()//8)
            if color.red() < 190 or color.blue() < 110 or color.green() > 80:
                QTimer.singleShot(100,verify_preview)
                return
            result_path.write_text('offline blur and replacement ok')
            window.close()

        QTimer.singleShot(100,verify_preview)
        QTimer.singleShot(30000,window.close)
    sys.exit(app.exec())

#include <QtWidgets>
#include <QtMultimedia>
#include <QtConcurrent>
#include "effects.h"
#include "output.h"

static QImage pattern(QSize s) {
    QImage im(s,QImage::Format_RGB32);
    QPainter p(&im);
    QColor bars[]={"#0e172a","#1e3555","#1e677f","#2baaa5","#7be6c5","#fdcf93","#fb8a68","#bf5362"};
    int w=s.width()/8;
    for(int i=0;i<8;i++) p.fillRect(i*w,0,w,s.height(),bars[i]);
    p.setRenderHint(QPainter::Antialiasing);
    int r=s.height()/3;
    p.setPen(QPen(Qt::white,2));
    p.drawEllipse(im.rect().center(),r,r);
    p.drawEllipse(im.rect().center(),r/2,r/2);
    return im;
}

class CleanFeed : public QWidget {
public:
    QImage frame;
    CleanFeed(){setWindowTitle("VeylumaCam Live");resize(960,540);}
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),Qt::black);
        if(frame.isNull()) return;
        QRect target(QPoint(),frame.size().scaled(size(),Qt::KeepAspectRatio));
        target.moveCenter(rect().center());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(target,frame);
    }
};

struct RenderedFrame { QImage output,inspection; int view=0; };

class Studio : public QWidget {
    Effects engine;
    QFutureWatcher<RenderedFrame> pending;
    Output output;
    Settings settings;
    QMediaCaptureSession capture, writer;
    QVideoSink feed, video;
    QVideoFrameInput input;
    QMediaRecorder recorder;
    QMediaPlayer player;
    QMovie gif;
    std::unique_ptr<QCamera> camera;
    QTimer tick;
    QElapsedTimer clock;
    CleanFeed cleanWindow;
    QPushButton *share=nullptr;
    QImage latest,last,diagnostic;
    QLabel *legend=new QLabel;
    int fps=30;
    bool running=false, closing=false;
    quint64 generation=0, submitted=0;
    QList<QCameraDevice> devices;
    QLabel *preview=new QLabel, *state=new QLabel("Ready"), *hint=new QLabel;
    QPushButton *go=new QPushButton("Start"), *live=new QPushButton("Virtual camera"),
        *record=new QPushButton("Record MP4"), *choose=new QPushButton("Choose media…");
    QComboBox *source=new QComboBox,*res=new QComboBox,*rate=new QComboBox,
        *mode=new QComboBox,*backend=new QComboBox;
    QSpinBox *kbps=new QSpinBox;
    QCheckBox *mirror=new QCheckBox("Mirror");
    QSlider *blur,*cut;
    QList<std::pair<QSlider*,int>> defaults;
    QHBoxLayout *controls=new QHBoxLayout;

    void error(QString text) {
        QMessageBox::warning(this,"VeylumaCam",text);
    }
    template<typename... W> void row(QBoxLayout *box,W... widgets) {
        auto layout=new QHBoxLayout;
        (layout->addWidget(widgets),...);
        box->addLayout(layout);
    }
    QVBoxLayout *panel(QString name,QString desc,QString tint){
        auto box=new QFrame;
        box->setObjectName("panel");
        auto layout=new QVBoxLayout(box);
        layout->setContentsMargins(16,12,16,14);
        layout->setSpacing(9);
        auto title=new QLabel(name);
        title->setStyleSheet("font-weight:bold;font-size:23px;color:"+tint);
        auto sub=new QLabel(desc);
        sub->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        sub->setObjectName("sub");
        row(layout,title,sub);
        controls->addWidget(box,1);
        return layout;
    }
    QSlider *slider(QVBoxLayout *box,QString name,int &setting,int low,int high) {
        auto label=new QLabel(name);
        label->setFixedWidth(106);
        auto bar=new QSlider(Qt::Horizontal);
        bar->setRange(low,high);bar->setValue(setting);
        defaults.append({bar,setting});
        auto value=new QLabel(QString::number(setting));
        value->setFixedWidth(36);
        value->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        connect(bar,&QSlider::valueChanged,this,[this,&setting,value](int n){
            setting=n;value->setNum(n);
        });
        row(box,label,bar,value);
        return bar;
    }
    QPushButton *learn=new QPushButton("Learn Background"),*forget=new QPushButton("Clear");
    QLabel *countdown=new QLabel(preview);
    QElapsedTimer learning;
    QTimer progress;
    RoomCapture roomCapture;
    void finishLearning(QString message={}){
        progress.stop();learning.invalidate();roomCapture={};
        countdown->hide();
        learn->setText(settings.room.isNull()?"Learn Background":"Relearn Background");
        forget->setEnabled(!settings.room.isNull());
        if(!message.isEmpty()){
            countdown->setText(message);countdown->show();
            QTimer::singleShot(3000,this,[this,message]{
                if(!learning.isValid() && countdown->text()==message) countdown->hide();
            });
        }
    }
    void updateLearning(){
        auto ms=learning.elapsed();
        if(ms<RoomCapture::delay)
            countdown->setText(QString("Step out of view · %1").arg((RoomCapture::delay-ms+999)/1000));
        else if(ms<RoomCapture::end)
            countdown->setText(QString("Stay out of view · Learning %1").arg((RoomCapture::end-ms+999)/1000));
        else {
            auto room=roomCapture.finish();
            if(room.isNull()){finishLearning("Too few frames · Try again");return;}
            settings.room=room;
            finishLearning("Ready · Step back in");
        }
    }
    void refresh(){
        learn->setEnabled(running && source->currentIndex()!=devices.size());
        QString status=running ? (output.label.isEmpty() ? "Preview only" : output.label) : "Ready";
        if(recorder.recorderState()!=QMediaRecorder::StoppedState) status+="   •   Recording";
        state->setText(status);
        for(auto w:{source,res,rate}) w->setEnabled(!running);
        go->setText(running?"Stop":"Start");
        live->setEnabled(running);
        if(share) share->setEnabled(running);
        record->setEnabled(running);
        backend->setEnabled(!live->isChecked());
        kbps->setEnabled(recorder.recorderState()==QMediaRecorder::StoppedState);
        record->setText(kbps->isEnabled()?"Record MP4":"Stop recording");
    }
    void setMode(int n) {
        settings.mode=n;
        cut->setEnabled(n || settings.inspection==1);
        blur->setEnabled(n==1 || (n==2 && settings.backdrop.isNull()));
        if(n!=2) {player.pause();gif.setPaused(true);}
        else {
            if(!player.source().isEmpty()) player.play();
            if(!gif.fileName().isEmpty()) gif.start();
        }
        hint->setText(n==2 && settings.backdrop.isNull() ? "Choose a file. Blur is active until it loads." :
            n ? "Raise Cutout to hide more. Lower it to recover fine edges." : "Offline processing · no uploads");
    }
    void loadMedia(QString path){
        if(path.isEmpty()) return;
        player.stop();player.setSource(QUrl());gif.stop();gif.setFileName(QString());
        settings.backdrop={};
        auto suffix=QFileInfo(path).suffix().toLower();
        if(suffix=="gif"){
            gif.setFileName(path);
            if(!gif.isValid()){error("Cannot open GIF.");return;}
            gif.start();
        } else if(QStringList{"mov","mp4","mkv","webm","avi","m4v"}.contains(suffix)){
            player.setSource(QUrl::fromLocalFile(path));
            player.play();
        } else {
            QImageReader reader(path);reader.setAutoTransform(true);
            settings.backdrop=reader.read();
            if(settings.backdrop.isNull()){error("Cannot open image.");return;}
        }
        choose->setText(fontMetrics().elidedText(QFileInfo(path).fileName(),Qt::ElideMiddle,220));
        mode->setCurrentIndex(2);setMode(2);
    }
    void stop(){
        cleanWindow.frame={};cleanWindow.close();
        settings.room={};finishLearning();
        running=false;++generation;tick.stop();
        if(camera){camera->stop();capture.setCamera(nullptr);camera.reset();}
        live->setChecked(false);output.close();
        recorder.stop();latest={};last={};diagnostic={};
        preview->setText("Choose a camera and click Start");
        refresh();
    }
    void start(){
#ifdef Q_OS_MACOS
        if(source->currentIndex()<devices.size()){
            QCameraPermission perm;
            if(qApp->checkPermission(perm)==Qt::PermissionStatus::Undetermined){
                qApp->requestPermission(perm,this,[this](const QPermission &p){
                    if(p.status()==Qt::PermissionStatus::Granted && !running) start();
                    else error("Allow camera access in System Settings.");
                });return;
            }
            if(qApp->checkPermission(perm)==Qt::PermissionStatus::Denied){
                error("Allow camera access in System Settings.");return;
            }
        }
#endif
        ++generation;
        settings.size=res->currentData().toSize();fps=rate->currentData().toInt();
        running=true;refresh();
        if(source->currentIndex()==devices.size()) latest=pattern(settings.size);
        else {
            auto dev=devices.at(source->currentIndex());
            camera=std::make_unique<QCamera>(dev);
            auto formats=dev.videoFormats();
            auto score=[&](QCameraFormat f){
                auto d=f.resolution()-settings.size;
                return std::abs(d.width())+std::abs(d.height())+(f.maxFrameRate()<fps?5000:0);
            };
            if(!formats.isEmpty())camera->setCameraFormat(*std::min_element(formats.begin(),formats.end(),
                [&](auto a,auto b){return score(a)<score(b);}));
            connect(camera.get(),&QCamera::errorOccurred,this,[this,id=generation](auto,QString msg){
                if(id==generation){stop();error(msg);}
            },Qt::QueuedConnection);
            capture.setCamera(camera.get());camera->start();
        }
        tick.start(1000/fps);
        QTimer::singleShot(8000,this,[this,id=generation]{
            if(running && id==generation && latest.isNull()){stop();error("No video. Check camera permissions and close other camera apps.");}
        });
    }
    void display(){
        const auto &shown=diagnostic.isNull()?last:diagnostic;
        if(!shown.isNull()) preview->setPixmap(QPixmap::fromImage(shown.scaled(preview->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation)));
    }
    void present(){
        if(!running||submitted!=generation) return;
        auto frame=pending.result();
        last=frame.output;
        diagnostic=frame.view==settings.inspection?frame.inspection:QImage();
        if(last.isNull()){stop();error("Frame processing failed. Check the installed model and media.");return;}
        if(cleanWindow.isVisible()){cleanWindow.frame=last;cleanWindow.update();}
        display();
        if(!output.label.isEmpty() && !output.send(last)){
            live->setChecked(false);error("Camera disconnected. Start virtual output again.");
        }
        if(recorder.recorderState()==QMediaRecorder::RecordingState){
            QVideoFrame f(last);
            f.setStartTime(clock.nsecsElapsed()/1000);
            f.setEndTime(f.startTime()+1000000/fps);
            input.sendVideoFrame(f);
        }
    }
    void toggleRecording(){
        if(recorder.recorderState()!=QMediaRecorder::StoppedState){recorder.stop();return;}
        QString path=QFileDialog::getSaveFileName(this,"Save recording",
            QDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)).filePath(
                "VeylumaCam-"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")+".mp4"),"MP4 (*.mp4)");
        if(path.isEmpty()||!running) return;
        if(!path.endsWith(".mp4",Qt::CaseInsensitive)) path+=".mp4";
        if(QFile::exists(path)){error("Choose a new filename to avoid replacing a file.");return;}
        beginRecording(path);
    }
    void beginRecording(QString file){
        QMediaFormat format(QMediaFormat::MPEG4);
        auto codecs=format.supportedVideoCodecs(QMediaFormat::Encode);
        if(codecs.contains(QMediaFormat::VideoCodec::H264)) format.setVideoCodec(QMediaFormat::VideoCodec::H264);
        else if(codecs.contains(QMediaFormat::VideoCodec::MPEG4))format.setVideoCodec(QMediaFormat::VideoCodec::MPEG4);
        recorder.setMediaFormat(format);recorder.setVideoResolution(settings.size);
        recorder.setVideoFrameRate(fps);recorder.setVideoBitRate(kbps->value()*1000);
        recorder.setEncodingMode(QMediaRecorder::AverageBitRateEncoding);
        recorder.setOutputLocation(QUrl::fromLocalFile(file));
        clock.restart();recorder.record();
    }
    void closeEvent(QCloseEvent *e) override {
        if(recorder.recorderState()!=QMediaRecorder::StoppedState){
            closing=true;e->ignore();recorder.stop();return;
        }
        stop(); pending.waitForFinished();e->accept();
    }
    void resizeEvent(QResizeEvent *e) override { QWidget::resizeEvent(e);display(); }
public:
    Studio(){
        setWindowTitle("VeylumaCam");setWindowIcon(QIcon(":/logo.png"));resize(1160,790);
        setStyleSheet(R"(
            QWidget{background:#101622;color:#e9f1fb;font:14px 'Segoe UI',sans-serif}
            #panel{background:#151f30;border-radius:12px}
            #panel QLabel,#panel QSlider,#panel QCheckBox{background:transparent}
            QPushButton,QComboBox,QSpinBox{padding:7px;background:#233248;border-radius:6px}
            QPushButton:hover{background:#364d69}
            QPushButton:checked,#go{background:#79e6c6;color:#102334;font-weight:bold}
            QWidget:disabled{color:#7889a1}
            QLabel#sub{font-size:13px;color:#abbeda}
            QSlider::groove:horizontal{height:4px;background:#344760}
            QSlider::sub-page:horizontal{background:#79e6c6}
            QSlider::handle:horizontal{width:14px;margin:-5px 0;border-radius:7px;background:#79e6c6}
            QSlider::handle:horizontal:disabled,QSlider::sub-page:horizontal:disabled{background:#435975}
        )");
        auto root=new QVBoxLayout(this);root->setContentsMargins(18,12,18,18);root->setSpacing(12);
        auto mark=new QLabel;mark->setPixmap(windowIcon().pixmap(52));mark->setFixedSize(56,52);
        auto name=new QLabel("VeylumaCam");name->setStyleSheet("color:#79e6c6;font-weight:bold;font-size:25px");
        state->setAlignment(Qt::AlignRight|Qt::AlignVCenter);state->setObjectName("sub");
        row(root,mark,name,state);
        preview->setAlignment(Qt::AlignCenter);
        preview->setText("Choose a camera and click Start");
        preview->setStyleSheet("background:#080e18;color:#97acc8;border-radius:12px");
        preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);preview->setMinimumHeight(135);
        root->addWidget(preview,1);root->addLayout(controls);controls->setSpacing(12);
        auto vey=panel("Vey","Veil · Background","#79e6c6");
        auto luma=panel("Luma","Light & framing","#ffce91");
        auto cam=panel("Cam","Camera & output","#8ebffd");
        mode->addItems({"Original","Blur","Image, GIF or video"});vey->addWidget(mode);
        auto inspect=new QComboBox;
        inspect->addItems({"Preview: Output","Preview: Cutout mask","Preview: Head & body"});
        vey->addWidget(inspect);
        legend->setWordWrap(true);legend->hide();vey->addWidget(legend);
        connect(inspect,&QComboBox::currentIndexChanged,this,[this](int index){
            settings.inspection=index;
            diagnostic={};display();
            cut->setEnabled(settings.mode || index==1);
            legend->setVisible(index!=0);
            legend->setText(index==1 ? "Local only · White stays, black is replaced, gray blends." :
                "Local only · <b style='color:#ffb64c'>Head</b> · <b style='color:#37e1c7'>Body + clothes</b> · <b style='color:#c587ff'>Accessories</b>");
        });
        cut=slider(vey,"Cutout %",settings.cut,0,100);
        blur=slider(vey,"Blur strength",settings.blur,1,60);
        choose->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        auto overlay=new QVBoxLayout(preview);
        countdown->setStyleSheet("background:#101c2b;color:#7be6c5;padding:12px;font-size:22px;font-weight:bold");
        overlay->addWidget(countdown,0,Qt::AlignCenter);
        countdown->hide();
        row(vey,learn,forget);forget->setEnabled(false);
        learn->setToolTip("Step out within 5 seconds and stay out for 3 seconds. Live output and recording continue.");
        connect(&progress,&QTimer::timeout,this,&Studio::updateLearning);
        connect(learn,&QPushButton::clicked,this,[this]{
            if(learning.isValid()){finishLearning("Canceled");return;}
            learning.start();learn->setText("Cancel");forget->setEnabled(false);
            updateLearning();countdown->show();progress.start(50);
        });
        connect(forget,&QPushButton::clicked,this,[this]{settings.room={};finishLearning("Background cleared");});
        vey->addWidget(choose);hint->setObjectName("sub");hint->setWordWrap(true);vey->addWidget(hint);
        slider(luma,"Brightness",settings.light,-100,100);
        slider(luma,"Contrast",settings.contrast,0,200);
        slider(luma,"Zoom %",settings.zoom,100,400);
        slider(luma,"Horizontal",settings.x,0,100);
        slider(luma,"Vertical",settings.y,0,100);
        auto reset=new QPushButton("Reset image");row(luma,mirror,reset);
        for(const auto &d:QMediaDevices::videoInputs())if(!d.description().contains("VeylumaCam",Qt::CaseInsensitive)){
            devices<<d;source->addItem(d.description());
        }
        source->addItem("Test pattern");source->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        source->setMinimumWidth(120);go->setObjectName("go");go->setMinimumWidth(78);
        row(cam,source,go);
        for(int w:{1280,1920,640}){int h=w*9/16;res->addItem(QString("%1 × %2").arg(w).arg(h),QSize(w,h));}
        for(int n:{30,25,15}) rate->addItem(QString::number(n)+" FPS",n);
        row(cam,res,rate);
        backend->addItems({"Automatic","V4L2","PipeWire"});
#ifdef Q_OS_LINUX
        share=new QPushButton("Share window");
        row(cam,backend,share);
        connect(share,&QPushButton::clicked,this,[this]{
            cleanWindow.frame=last;cleanWindow.showNormal();cleanWindow.raise();cleanWindow.update();
        });
#else
        backend->setParent(this);backend->hide();
#endif
        live->setCheckable(true);cam->addWidget(live);
        auto tip=new QLabel;
#ifdef Q_OS_MACOS
        if(!QFile::exists(QCoreApplication::applicationDirPath()+"/../Frameworks/libveyluma.dylib")){
            live->hide();tip->setText("Preview and recording only. Camera output needs a signed extension.");
        }
#elif defined(Q_OS_LINUX)
        tip->setText("Discord: click Share window, then share VeylumaCam Live in your call.");
#else
        tip->setText("Select VeylumaCam in your calling app after starting output.");
#endif
        tip->setObjectName("sub");tip->setWordWrap(true);cam->addWidget(tip);
        kbps->setRange(250,50000);kbps->setSingleStep(250);kbps->setValue(5000);kbps->setSuffix(" kbit/s");
        row(cam,kbps,record);
        connect(mode,&QComboBox::currentIndexChanged,this,&Studio::setMode);
        connect(mirror,&QCheckBox::toggled,this,[this](bool on){settings.mirror=on;});
        connect(reset,&QPushButton::clicked,this,[this]{
            for(auto pair:defaults)pair.first->setValue(pair.second);
            mirror->setChecked(false);mode->setCurrentIndex(0);
        });
        connect(choose,&QPushButton::clicked,this,[this]{
            loadMedia(QFileDialog::getOpenFileName(this,"Background",{},"Media (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.mp4 *.mov *.mkv *.webm *.avi *.m4v)"));
        });
        player.setVideoSink(&video);player.setLoops(QMediaPlayer::Infinite);
        connect(&video,&QVideoSink::videoFrameChanged,this,[this](const QVideoFrame &f){
            if(f.isValid() && !player.source().isEmpty()) settings.backdrop=f.toImage();
        });
        connect(&player,&QMediaPlayer::errorOccurred,this,[this](auto,QString msg){error(msg);});
        connect(&gif,&QMovie::frameChanged,this,[this]{settings.backdrop=gif.currentImage();});
        connect(&gif,&QMovie::finished,this,[this]{if(settings.mode==2&&!gif.fileName().isEmpty())gif.start();});
        capture.setVideoSink(&feed);
        connect(&feed,&QVideoSink::videoFrameChanged,this,[this](const QVideoFrame &f){
            if(camera && f.isValid()){
                latest=f.toImage();
                if(learning.isValid()) roomCapture.sample(latest,int(learning.elapsed()));
            }
        });
        connect(go,&QPushButton::clicked,this,[this]{if(running)stop();else start();});
        connect(live,&QPushButton::toggled,this,[this](bool on){
            if(!on)output.close();
            else {
                QString msg=output.start(settings.size,fps,backend->currentIndex());
                if(!msg.isEmpty()){live->setChecked(false);error(msg);}
            }
            refresh();
        });
        writer.setVideoFrameInput(&input);writer.setRecorder(&recorder);
        connect(record,&QPushButton::clicked,this,&Studio::toggleRecording);
        connect(&recorder,&QMediaRecorder::recorderStateChanged,this,[this](auto s){
            refresh();
            if(closing&&s==QMediaRecorder::StoppedState)QTimer::singleShot(0,this,&QWidget::close);
        });
        connect(&recorder,&QMediaRecorder::errorOccurred,this,[this](auto,QString msg){error(msg);});
        connect(&pending,&QFutureWatcher<RenderedFrame>::finished,this,&Studio::present);
        tick.setTimerType(Qt::PreciseTimer);
        connect(&tick,&QTimer::timeout,this,[this]{
            if(latest.isNull()||pending.isRunning()) return;
            submitted=generation;
            pending.setFuture(QtConcurrent::run([this,frame=latest,config=settings]{
                try{
                    RenderedFrame result;
                    result.view=config.inspection;
                    result.output=engine.apply(frame,config,result.inspection);
                    return result;
                }
                catch(const std::exception &e){qWarning()<<e.what();return RenderedFrame{};}
            }));
        });
        setMode(0);refresh();
    }
    ~Studio(){pending.waitForFinished();}
    void demo(){
        source->setCurrentIndex(devices.size());start();
    }
    void testRecording(QString path){
        demo();
        connect(&recorder,&QMediaRecorder::recorderStateChanged,this,[this,path](auto state){
            if(state==QMediaRecorder::StoppedState) {
                QTimer::singleShot(100,this,[this,path]{
                    QFile videoFile(path);
                    bool valid=videoFile.open(QIODevice::ReadOnly) && videoFile.size()>1000 &&
                               videoFile.read(128).contains("ftyp");
                    qInfo()<<"MP4 bytes"<<videoFile.size();
                    stop();QCoreApplication::exit(valid?0:8);
                });
            }
        });
        QTimer::singleShot(250,this,[this,path]{beginRecording(path);});
        QTimer::singleShot(2300,this,[this]{recorder.stop();});
        QTimer::singleShot(12000,this,[]{QCoreApplication::exit(7);});
    }
    void smoke(){
        RoomCapture capture;
        QImage room(320,180,QImage::Format_RGB32);room.fill(Qt::black);
        capture.sample(room,4999);
        if(capture.count || !capture.finish().isNull()){QCoreApplication::exit(14);return;}
        for(int ms=5000;ms<8000;ms+=200) capture.sample(room,ms);
        Settings test;test.room=capture.finish();
        QImage a(256,256,QImage::Format_Grayscale8);a.fill(128);
        refineRoom(a,room,test);
        if(a.constBits()[0]>=100){QCoreApplication::exit(15);return;}
        room.fill(Qt::white);a.fill(128);refineRoom(a,room,test);
        if(a.constBits()[0]<=160){QCoreApplication::exit(16);return;}
        QImage edge(128,64,QImage::Format_RGB32);edge.fill(Qt::black);
        {QPainter p(&edge);p.fillRect(64,0,64,64,Qt::white);}
        auto soft=softFocus(edge,8);
        QSet<int> tones;
        for(int x=0;x<128;x++) tones.insert(qRed(soft.pixel(x,32)));
        float shirt[]={.6f,0,0,0,.4f,0},arm[]={.6f,0,.4f,0,0,0};
        if(tones.size()<20 || personAlpha(shirt,1,0)<210 || personAlpha(arm,1,0)<210 ||
           personAlpha(shirt,1,1)>10){QCoreApplication::exit(11);return;}
        demo();
        settings.inspection=1;
        if(share) share->click();
        mode->setCurrentIndex(1);
        QTimer::singleShot(25000,this,[]{QCoreApplication::exit(5);});
        connect(&pending,&QFutureWatcher<RenderedFrame>::finished,this,[this]{
            if(last.isNull()){QCoreApplication::exit(6);return;}
            if(share && (!cleanWindow.isVisible() || cleanWindow.frame!=last)){QCoreApplication::exit(12);return;}
            if(diagnostic.size()!=last.size() || diagnostic==last){QCoreApplication::exit(13);return;}
            if(settings.mode==1){
                settings.inspection=2;
                settings.backdrop=QImage(320,180,QImage::Format_RGB32);
                settings.backdrop.fill(QColor(250,15,164));mode->setCurrentIndex(2);
            } else if(last.pixelColor(120,100).red()>190 && last.pixelColor(120,100).green()<80) {
                qInfo()<<"Native preview, offline blur and replacement passed";
                stop();QCoreApplication::exit(0);
            }
        });
    }
};

int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setApplicationName("VeylumaCam");app.setApplicationVersion("0.3.3");
    auto args=app.arguments();
    if(args.contains("--test-camera")){
        Output o;
        QString error=o.start({1280,720},30,args.contains("--v4l2")?1:2);
        if(!error.isEmpty()){qWarning()<<error;return 3;}
        QImage test(1280,720,QImage::Format_RGB32);test.fill(QColor(227,51,19));
        QTimer timer;
        QObject::connect(&timer,&QTimer::timeout,[&]{if(!o.send(test))app.exit(4);});
        timer.start(33);QTimer::singleShot(9000,&app,&QCoreApplication::quit);
        return app.exec();
    }
    Studio studio;studio.show();
    if(args.contains("--test-record"))studio.testRecording(args.last());
    if(args.contains("--smoke-test"))studio.smoke();
    if(args.contains("--screenshot")){
        studio.demo();
        QTimer::singleShot(750,&studio,[&]{studio.grab().save("studio.png");studio.close();});
    }
    return app.exec();
}

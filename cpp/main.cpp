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

struct RenderedFrame { QImage output,inspection,raw; Pose pose; int view=0; };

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
    QPushButton *setup=nullptr,*clearPaint=new QPushButton("Clear strokes");
    QComboBox *brush=new QComboBox,*layer=new QComboBox;
    QLabel *trackingState=new QLabel;
    QPushButton *reattach=new QPushButton("Reattach");
    Pose pose;
    QPointF lastLocal;
    QImage drawing;
    bool follows() const {return layer->currentIndex()==0;}
    void updateTools(){
        bool linked=pose.valid() && (settings.moving.empty() || settings.moving.track==pose.track);
        bool draw=running && !drawing.isNull() && (!follows() || linked);
        brush->setEnabled(draw);
        clearPaint->setEnabled(follows()?!settings.moving.empty():!settings.paint.isNull());
        reattach->setVisible(follows() && !settings.moving.empty() && !linked);
        reattach->setEnabled(pose.valid());
        trackingState->setText(!follows() ? "Fixed Keep exposes the room when you move." :
            !pose.valid() ? "Paused · Show one face" : !linked ? "Paused · Check the person" : "Tracking · One person");
        if(!draw) stroke={-1,-1};
    }
    QSpinBox *diameter=new QSpinBox;
    QPoint stroke{-1,-1};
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
    QSlider *blur,*cut,*softness;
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
            if(room.isNull()){finishLearning(roomCapture.enough()?"Scene moved · Try again":"Too few frames · Try again");return;}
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
        if(setup) setup->setEnabled(!live->isChecked());
        updateTools();
        record->setEnabled(running);
        backend->setEnabled(!live->isChecked());
        kbps->setEnabled(recorder.recorderState()==QMediaRecorder::StoppedState);
        record->setText(kbps->isEnabled()?"Record MP4":"Stop recording");
    }
#ifdef Q_OS_LINUX
    void rescan(){
        auto old=backend->currentData(Qt::UserRole+1).toString();
        while(backend->count()>2) backend->removeItem(2);
        for(auto pair:Output::sinks()){
            int i=backend->count();
            backend->addItem(pair.second+" · "+pair.first,1);
            backend->setItemData(i,pair.first,Qt::UserRole+1);
            backend->setItemData(i,pair.second+" · "+pair.first,Qt::ToolTipRole);
            if(pair.first==old) backend->setCurrentIndex(i);
        }
    }
    void cameraSetup(){
        rescan();
        if(backend->count()>2){
            QStringList names;
            for(int i=2;i<backend->count();++i) names<<backend->itemText(i);
            bool ok=false;
            auto item=QInputDialog::getItem(this,"Discord camera",
                "Select an unused loopback device. Start Virtual camera, then reopen Discord and choose this camera under Voice & Video.",
                names,0,false,&ok);
            if(ok) backend->setCurrentIndex(2+names.indexOf(item));
            return;
        }
        bool loaded=QFileInfo::exists("/sys/module/v4l2loopback");
        QString modprobe=QFileInfo::exists("/usr/sbin/modprobe")?"/usr/sbin/modprobe":"/usr/bin/modprobe";
        bool available=!loaded && QFileInfo::exists("/usr/bin/pkexec") &&
            QFileInfo::exists(modprobe) && QProcess::execute(modprobe,{"--dry-run","--ignore-install","v4l2loopback"})==0;
        QMessageBox box(this);
        box.setWindowTitle("Linux camera setup");
        box.setText(loaded ? "No writable loopback camera was detected. Close other camera producers and check device permissions." :
            available ? "Load the existing v4l2loopback module for this boot? The system will request administrator approval. No software is installed." :
            "No usable loopback camera found. Apps that only list /dev/video devices need a compatible v4l2loopback module.");
        box.setInformativeText("PipeWire works with compatible camera clients. Start Virtual camera before opening Discord Web in a browser with PipeWire camera support. Allow camera access and choose VeylumaCam.");
        auto enable=available?box.addButton("Load module",QMessageBox::AcceptRole):nullptr;
        auto pw=box.addButton("Select PipeWire",QMessageBox::ActionRole);
        box.addButton(QMessageBox::Cancel);box.exec();
        if(box.clickedButton()==pw){backend->setCurrentIndex(1);return;}
        if(!enable || box.clickedButton()!=enable) return;
        // Only the system module loader runs elevated. No user-supplied paths
        // or arguments, no package install and no persistent configuration.
        auto loader=new QProcess(this);
        loader->setWorkingDirectory("/");
        setup->setEnabled(false);live->setEnabled(false);
        connect(loader,&QProcess::errorOccurred,this,[this,loader](QProcess::ProcessError code){
            if(code==QProcess::FailedToStart){
                loader->deleteLater();refresh();error("Unable to start system authorization.");
            }
        });
        connect(loader,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,
            [this,loader](int code,QProcess::ExitStatus status){
                loader->deleteLater();refresh();
                if(status!=QProcess::NormalExit || code!=0){
                    error("Module was not loaded. Check authorization and kernel compatibility.");return;
                }
                QTimer::singleShot(900,this,[this]{
                    if(live->isChecked()) return;
                    rescan();
                    for(int i=2;i<backend->count();++i)
                        if(backend->itemText(i).startsWith("VeylumaCam · ")){backend->setCurrentIndex(i);return;}
                    error("Camera not ready. Check device access, then reopen Camera setup.");
                });
            });
        loader->start("/usr/bin/pkexec",{modprobe,"--ignore-install","v4l2loopback",
            "devices=1","exclusive_caps=1","card_label=VeylumaCam"});
    }
#endif
    void setMode(int n) {
        settings.mode=n;
        cut->setEnabled(n || (settings.inspection==1 || settings.inspection==3));
        softness->setEnabled(cut->isEnabled());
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
        settings.paint={};settings.moving={};pose={};drawing={};brush->setCurrentIndex(0);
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
        settings.sessionId=++generation;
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
    bool eventFilter(QObject *watched,QEvent *event) override {
        if(watched!=preview || !brush->isEnabled() || !brush->currentIndex() || !running || last.isNull())
            return QWidget::eventFilter(watched,event);
        if(event->type()==QEvent::MouseButtonRelease){stroke={-1,-1};return true;}
        if(event->type()!=QEvent::MouseButtonPress && event->type()!=QEvent::MouseMove)
            return QWidget::eventFilter(watched,event);
        auto mouse=static_cast<QMouseEvent*>(event);
        if(!(mouse->buttons()&Qt::LeftButton)) return false;
        if(event->type()==QEvent::MouseButtonPress) stroke={-1,-1};
        QRect frame=QStyle::alignedRect(Qt::LeftToRight,Qt::AlignCenter,
            last.size().scaled(preview->size(),Qt::KeepAspectRatio),preview->rect());
        QPoint pos=mouse->position().toPoint();
        if(!frame.contains(pos)){stroke={-1,-1};return true;}
        pos-=frame.topLeft();
        QPoint p(pos.x()*last.width()/frame.width(),pos.y()*last.height()/frame.height());
        if(follows()){
            auto local=pose.local(p);
            if(std::abs(local.x())>2 || local.y()<-1 || local.y()>5){
                stroke={-1,-1};return true;
            }
            settings.moving.draw(pose,drawing,stroke.x()<0?local:lastLocal,local,
                                 diameter->value(),brush->currentData().toInt());
            stroke=p;lastLocal=local;updateTools();
            return true;
        }
        if(settings.paint.isNull()){
            settings.paint=QImage(last.size(),QImage::Format_Grayscale8);
            settings.paint.fill(128);
            clearPaint->setEnabled(true);
        }
        int v=brush->currentData().toInt();
        QPainter paint(&settings.paint);
        paint.setPen(QPen(QColor(v,v,v),diameter->value(),Qt::SolidLine,Qt::RoundCap));
        if(stroke.x()<0) paint.drawPoint(p);else paint.drawLine(stroke,p);
        stroke=p;
        return true;
    }
    void display(){
        const auto &shown=diagnostic.isNull()?last:diagnostic;
        if(!shown.isNull()) preview->setPixmap(QPixmap::fromImage(shown.scaled(preview->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation)));
    }
    void present(){
        if(!running||submitted!=generation) return;
        auto frame=pending.result();
        last=frame.output;
        pose=frame.pose;
        drawing=frame.view==settings.inspection?frame.raw:QImage();
        updateTools();
        diagnostic=frame.view==settings.inspection?frame.inspection:QImage();
        if(last.isNull()){stop();error("Frame processing failed. Check the installed model and media.");return;}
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
        auto version=new QLabel("v"+QCoreApplication::applicationVersion());
        version->setObjectName("appVersion");
        version->setStyleSheet("background:#1d3040;color:#a6dace;border-radius:6px;padding:3px 8px;font-size:13px");
        auto header=new QHBoxLayout;
        header->setSpacing(10);
        header->addWidget(mark);
        header->addWidget(name);
        header->addWidget(version,0,Qt::AlignVCenter);
        header->addStretch();
        header->addWidget(state);
        root->addLayout(header);
        preview->setAlignment(Qt::AlignCenter);
        preview->setText("Choose a camera and click Start");
        preview->setStyleSheet("background:#080e18;color:#97acc8;border-radius:12px");
        preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);preview->setMinimumHeight(135);
        root->addWidget(preview,1);root->addLayout(controls);controls->setSpacing(12);
        auto vey=panel("Vey","Veil · Background","#79e6c6");
        auto luma=panel("Luma","Light & framing","#ffce91");
        auto cam=panel("Cam","Camera & output","#8ebffd");
        mode->addItems({"Original","Blur","Image, GIF or video"});
        auto engineChoice=new QComboBox;
        engineChoice->addItems({"Portrait","Classic","Landscape"});
        engineChoice->setToolTip("Portrait detects people as a whole. Classic combines hair, face, skin, clothing and accessories. Landscape uses a 16:9 mask for video calls.");
        mode->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        row(vey,mode,engineChoice);
        connect(engineChoice,&QComboBox::currentIndexChanged,this,[this](int i){settings.model=static_cast<Segmenter>(i);});
        auto inspect=new QComboBox;
        inspect->addItems({"Preview: Output","Preview: Cutout mask","Preview: Head & body","Draw on camera"});
        vey->addWidget(inspect);
        legend->setWordWrap(true);legend->hide();vey->addWidget(legend);
        connect(inspect,&QComboBox::currentIndexChanged,this,[this](int index){
            settings.inspection=index;
            diagnostic={};drawing={};updateTools();display();
            cut->setEnabled(settings.mode || index==1 || index==3);
            softness->setEnabled(cut->isEnabled());
            legend->setVisible(index!=0);
            legend->setText(index==3 ? "Local camera · Red marks the removed background." : index==1 ? "Local only · White stays, black is replaced, gray blends." :
                "Local only · <b style='color:#ffb64c'>Head</b> · <b style='color:#37e1c7'>Body + clothes</b> · <b style='color:#c587ff'>Accessories</b>");
        });
        auto tools=new QWidget;
        auto bar=new QHBoxLayout(tools);bar->setContentsMargins(0,0,0,0);
        brush->addItem("View only",128);brush->addItem("Keep",255);
        brush->addItem("Remove",0);brush->addItem("Restore AI",128);
        diameter->setRange(4,240);diameter->setValue(48);diameter->setSuffix(" px");
        layer->addItems({"Follow person","Fixed area"});
        bar->addWidget(layer);bar->addWidget(brush);bar->addWidget(diameter);
        bar->addWidget(clearPaint);bar->addStretch();
        bar->addWidget(reattach);bar->addWidget(trackingState);
        connect(layer,&QComboBox::currentIndexChanged,this,[this]{
            brush->setCurrentIndex(0);stroke={-1,-1};updateTools();
        });
        connect(reattach,&QPushButton::clicked,this,[this]{
            if(pose.valid()){settings.moving.track=pose.track;stroke={-1,-1};updateTools();}
        });
        root->insertWidget(2,tools);tools->hide();
        preview->installEventFilter(this);
        connect(inspect,&QComboBox::currentIndexChanged,this,[this,tools](int index){
            tools->setVisible(index==1 || index==3);
            if(index!=1) brush->setCurrentIndex(0);
        });
        connect(brush,&QComboBox::currentIndexChanged,this,[this](int n){
            stroke={-1,-1};preview->setCursor(n?Qt::CrossCursor:Qt::ArrowCursor);
        });
        connect(clearPaint,&QPushButton::clicked,this,[this]{
            if(follows()) settings.moving={};else settings.paint={};
            stroke={-1,-1};updateTools();
        });
        auto stability=slider(vey,"Stability %",settings.stability,0,100);
        stability->setToolTip("Smooth changing edges. Lower for faster response.");
        cut=slider(vey,"Cutout %",settings.cut,0,100);
        softness=slider(vey,"Edge softness",settings.softness,0,100);
        softness->setToolTip("Lower for crisp outlines. Raise for softer transitions at hair and shoulders.");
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
        backend->addItem("Automatic",0);
#ifdef Q_OS_LINUX
        backend->addItem("PipeWire",2);
        setup=new QPushButton("Camera setup");
        backend->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        row(cam,backend,setup);
        rescan();
        connect(setup,&QPushButton::clicked,this,[this]{cameraSetup();});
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
        tip->setText("Discord desktop: check Camera setup. Enable Virtual camera before opening Discord.");
#else
        tip->setText("Select VeylumaCam in your calling app after starting output.");
#endif
        tip->setObjectName("sub");tip->setWordWrap(true);cam->addWidget(tip);
        kbps->setRange(250,50000);kbps->setSingleStep(250);kbps->setValue(5000);kbps->setSuffix(" kbit/s");
        row(cam,kbps,record);
        connect(mode,&QComboBox::currentIndexChanged,this,&Studio::setMode);
        connect(mirror,&QCheckBox::toggled,this,[this](bool on){settings.mirror=on;});
        connect(reset,&QPushButton::clicked,this,[this,engineChoice]{
            engineChoice->setCurrentIndex(0);
            for(auto pair:defaults)pair.first->setValue(pair.second);
            settings.paint={};settings.moving={};updateTools();brush->setCurrentIndex(0);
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
                QString msg=output.start(settings.size,fps,backend->currentData().toInt(),backend->currentData(Qt::UserRole+1).toString());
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
                    result.output=engine.apply(frame,config,result.inspection,&result.raw);
                    result.pose=engine.currentPose();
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
        auto badge=findChild<QLabel*>("appVersion");
        if(!badge || !badge->isVisible() || QCoreApplication::applicationVersion().isEmpty() ||
           badge->text()!="v"+QCoreApplication::applicationVersion()){
            qWarning()<<"Application version missing from the header";
            QCoreApplication::exit(22);return;
        }
        // A crisp color boundary offset from the mask grid should pull
        // the guided edge toward the matching color without changing solids.
        QImage boundary(16,12,QImage::Format_Grayscale8);boundary.fill(0);
        QImage guide(16,12,QImage::Format_RGB888);guide.fill(Qt::black);
        for(int y=0;y<12;y++){
            auto a=boundary.scanLine(y);
            a[7]=85;a[8]=170;
            memset(a+9,255,7);memset(guide.scanLine(y)+24,255,24);
        }
        QImage sample(160,120,QImage::Format_RGB32);sample.fill(Qt::black);
        {QPainter draw(&sample);draw.fillRect(82,0,78,120,Qt::white);}
        auto hard=refineEdges(boundary,guide,sample,0);
        auto feathered=refineEdges(boundary,guide,sample,100);
        int crispBand=0,softBand=0;
        auto h=hard.constScanLine(50),f=feathered.constScanLine(50);
        for(int i=0;i<160;i++){crispBand+=h[i]>0 && h[i]<255;softBand+=f[i]>0 && f[i]<255;}
        if(h[81]>=128 || h[82]<128 || f[15]!=0 || f[145]!=255 || softBand<=crispBand){
            qWarning()<<"Guided edge check failed"<<h[81]<<h[82]<<crispBand<<softBand;
            QCoreApplication::exit(46);return;
        }
        // Stable surfaces should tolerate noisy scores. Motion and a new
        // camera session must discard old foreground decisions.
        Settings opts;
        QImage probe(16,16,QImage::Format_RGB888);
        probe.fill(Qt::black);
        Matte filter;
        QImage alpha(16,16,QImage::Format_Grayscale8);
        alpha.fill(151);filter.process(alpha,probe,opts);
        for(int i=0;i<20;++i){
            alpha.fill(i%2?145:98);filter.process(alpha,probe,opts);
            if(alpha.constBits()[0]!=255){QCoreApplication::exit(17);return;}
        }
        probe.fill(Qt::white);alpha.fill(0);filter.process(alpha,probe,opts);
        if(alpha.constBits()[0]){QCoreApplication::exit(18);return;}
        ++opts.sessionId;alpha.fill(150);filter.process(alpha,probe,opts);
        if(alpha.constBits()[0]!=255){QCoreApplication::exit(19);return;}
        alpha.fill(128);
        opts.paint=QImage(16,16,QImage::Format_Grayscale8);opts.paint.fill(128);
        opts.paint.bits()[0]=255;opts.paint.bits()[1]=0;
        applyPaint(alpha,opts.paint);
        if(alpha.constBits()[0]!=255 || alpha.constBits()[1] || alpha.constBits()[2]!=128){
            QCoreApplication::exit(20);return;
        }
        // Simulate a seated person, lateral movement, standing up, an
        // empty scene, two people and a new subject entering later.
        PersonTracker tracker;
        auto headAt=[](int x,int y,bool two=false){
            QImage head(256,256,QImage::Format_Grayscale8);head.fill(0);
            for(int j=y;j<y+32;++j){
                memset(head.scanLine(j)+x,2,28);
                if(two) memset(head.scanLine(j)+195,2,28);
            }
            return head;
        };
        auto seated=tracker.locate(headAt(64,100),{256,256});
        QImage garment(256,256,QImage::Format_RGB32);garment.fill(QColor(21,27,42));
        BodyPaint strokes;
        if(!seated.valid()){QCoreApplication::exit(30);return;}
        strokes.draw(seated,garment,{0,1},{0,1},14,255);
        auto standing=tracker.locate(headAt(78,78),garment.size());
        QImage mask(256,256,QImage::Format_Grayscale8);mask.fill(0);
        strokes.apply(mask,standing,garment,{});
        if(mask.constScanLine(138)[92]!=255 || mask.constScanLine(160)[78]){
            QCoreApplication::exit(31);return;
        }
        mask.fill(0);
        QImage empty=mask;
        strokes.apply(mask,standing,garment,empty);
        if(mask!=empty){QCoreApplication::exit(32);return;}
        auto ambiguous=tracker.locate(headAt(78,78,true),garment.size());
        if(ambiguous.valid()){QCoreApplication::exit(33);return;}
        for(int i=0;i<6;i++) {
            auto gone=tracker.locate(empty,garment.size());
            strokes.apply(mask,gone,garment,{});
            if(gone.valid() || mask!=empty){QCoreApplication::exit(34);return;}
        }
        auto next=tracker.locate(headAt(78,78),garment.size());
        strokes.apply(mask,next,garment,{});
        if(!next.valid() || next.track==seated.track || mask!=empty){QCoreApplication::exit(35);return;}
        RoomCapture shaky;
        for(int ms=5000;ms<8000;ms+=200){
            garment.fill(ms%400?Qt::white:Qt::black);shaky.sample(garment,ms);
        }
        if(!shaky.finish().isNull()){QCoreApplication::exit(36);return;}
        Settings learned;
        learned.size={320,180};
        learned.room=QImage(320,180,QImage::Format_RGB32);
        learned.room.fill(QColor(125,125,125));
        QImage scene=learned.room;
        scene.fill(QColor(139,139,139));
        { QPainter draw(&scene); draw.fillRect(135,100,50,80,QColor(35,35,35)); }
        QImage testMask(320,180,QImage::Format_Grayscale8);testMask.fill(0);
        testMask.scanLine(30)[42]=255;
        refineRoom(testMask,scene,learned,{{160,90},50,1});
        if(testMask.constScanLine(130)[160]<150 || testMask.constScanLine(30)[42]>40){
            QCoreApplication::exit(37);return;
        }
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
        settings.model=Segmenter::Landscape;
        mode->setCurrentIndex(1);
        QTimer::singleShot(25000,this,[]{QCoreApplication::exit(5);});
        connect(&pending,&QFutureWatcher<RenderedFrame>::finished,this,[this]{
            if(last.isNull()){QCoreApplication::exit(6);return;}
            if(diagnostic.size()!=last.size() || diagnostic==last){QCoreApplication::exit(13);return;}
            if(settings.mode==1){
                settings.inspection=2;
                settings.model=Segmenter::Portrait;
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
    app.setApplicationName("VeylumaCam");app.setApplicationVersion(QStringLiteral(VEYLUMACAM_VERSION));
    auto args=app.arguments();
    if(args.contains("--test-person")){
        QImage photo(args.last());
        if(photo.isNull()) return 40;
        Effects effects;
        Settings s;s.size={896,504};s.inspection=3;
        QImage scene(s.size,QImage::Format_RGB32),inspection;
        auto move=[&](int x,int y){
            scene.fill(QColor(132,137,141));
            QPainter p(&scene);
            p.drawImage(x,y,photo);p.end();
            effects.apply(scene,s,inspection);
            auto result=effects.currentPose();
            qInfo()<<"Photo test: chin, width, track"<<result.chin<<result.width<<result.track;
            return result;
        };
        auto first=move(170,38);
        if(!first.valid()) return 41;
        auto second=move(205,4);
        if(second.track!=first.track || second.chin.x()<first.chin.x()+12 ||
           second.chin.y()>first.chin.y()-12) return 42;
        scene.fill(Qt::gray);
        effects.apply(scene,s,inspection);
        if(effects.currentPose().valid()) return 43;
        qInfo()<<"Person position, upward movement and departure passed";
        // Evaluate selected test areas with and without artificial dimming.
        // These are region checks, not a population-wide accuracy metric.
        s.inspection=1;s.stability=0;
        auto coverage=[&](QRect rect){
            int count=0;
            for(int y=rect.top();y<=rect.bottom();++y){
                const uchar *row=inspection.constScanLine(y);
                for(int x=rect.left();x<=rect.right();++x) count+=row[x]>127;
            }
            return count*100.0/(rect.width()*rect.height());
        };
        for(bool dark:{false,true}){
            QImage subject=photo.convertToFormat(QImage::Format_RGB32);
            if(dark) for(int y=180;y<subject.height();++y){
                auto row=reinterpret_cast<QRgb*>(subject.scanLine(y));
                const float f=std::min(1.f,(y-180)/65.f);
                for(int x=0;x<subject.width();++x){
                    auto c=row[x];
                    int gray=6+qGray(c)/9;
                    row[x]=qRgb(int(qRed(c)*(1-f)+gray*f),int(qGreen(c)*(1-f)+gray*f),
                                int(qBlue(c)*(1-f)+(gray+3)*f));
                }
            }
            scene.fill(QColor(132,137,141));
            {QPainter draw(&scene);draw.drawImage(192,0,subject);}
            for(int cut:{0,50}) for(auto model:{Segmenter::Classic,Segmenter::Portrait,Segmenter::Landscape}){
                s.model=model;s.cut=cut;
                effects.apply(scene,s,inspection);
                double face=coverage({395,85,40,44}), chest=coverage({312,260,134,112});
                double outside=coverage({760,0,120,490});
                qInfo()<<"Fixture: dark"<<dark<<"cut"<<cut<<"model"<<int(model)
                       <<"face"<<face<<"chest"<<chest<<"outside"<<outside;
                if(model!=Segmenter::Classic && (face<85 || chest<90 || outside>5)) return 44;
            }
        }
        // Stress case: closer framing, a near-black shirt and a dark room.
        // All models see exactly the same synthetic occlusion.
        scene.fill(QColor(48,52,54));
        {
            QPainter p(&scene);
            p.drawImage(QRect(64,0,768,768),photo);
            p.fillRect(scene.rect(),QColor(0,0,0,68));
            QPainterPath shirt;
            shirt.moveTo(98,504);shirt.quadTo(128,322,315,285);
            shirt.cubicTo(340,337,442,331,462,279);
            shirt.quadTo(630,302,678,504);shirt.closeSubpath();
            QLinearGradient fabric(95,0,680,0);
            fabric.setColorAt(0,QColor(19,22,25));fabric.setColorAt(.55,QColor(5,6,9));
            fabric.setColorAt(1,QColor(14,17,20));p.fillPath(shirt,fabric);
        }
        for(int cut:{0,50}) for(auto model:{Segmenter::Classic,Segmenter::Portrait,Segmenter::Landscape}){
            s.model=model;s.cut=cut;
            effects.apply(scene,s,inspection);
            double center=coverage({310,357,155,128});
            double shoulder=coverage({206,369,82,86});
            double outside=coverage({839,8,50,490});
            qInfo()<<"Fixture: black top cut"<<cut<<"model"<<int(model)
                   <<"center"<<center<<"shoulder"<<shoulder<<"outside"<<outside;
            if(model==Segmenter::Portrait && (center<85 || shoulder<75 || outside>5)) return 45;
        }
        return 0;
    }
    if(args.contains("--test-camera")){
        Output o;
        QString selected;
#ifdef Q_OS_LINUX
        if(args.contains("--v4l2")){
            for(auto pair:Output::sinks()) if(pair.second=="VeylumaCam") selected=pair.first;
            if(selected.isEmpty()){qWarning()<<"No V4L2 output found";return 21;}
        }
#endif
        QString error=o.start({1280,720},30,args.contains("--v4l2")?1:2,selected);
        if(!error.isEmpty()){qWarning()<<error;return 3;}
        QImage test(1280,720,QImage::Format_RGB32);test.fill(QColor(149,90,79));
        Settings adjustment;adjustment.contrast=300;adjustment.light=36;
        Effects effects;QImage debug;
        test=effects.apply(test,adjustment,debug);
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
        for(auto combo:studio.findChildren<QComboBox*>())
            if(combo->findText("Landscape")>=0) combo->setCurrentText("Landscape");
        QTimer::singleShot(750,&studio,[&]{studio.grab().save("studio.png");studio.close();});
    }
    return app.exec();
}

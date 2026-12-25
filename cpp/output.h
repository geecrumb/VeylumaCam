#pragma once
#include <QtGui>
#ifdef Q_OS_LINUX
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#endif
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

class Output {
#ifdef Q_OS_LINUX
    int fd=-1;
    QProcess pipe;
    QByteArray packed;
    static QString loopback() {
        QDir nodes("/sys/class/video4linux");
        for(auto node:nodes.entryList({"video*"},QDir::Dirs)) {
            QFile name(nodes.filePath(node+"/name"));
            if(name.open(QIODevice::ReadOnly)&&name.readAll().trimmed()=="VeylumaCam") return "/dev/"+node;
        }
        return {};
    }
#elif defined(Q_OS_WIN)
    HANDLE mapping=nullptr;
    unsigned char *view=nullptr;
    quint64 index=0;
#elif defined(Q_OS_MACOS)
    QLibrary bridge;
    int (*sendMac)(const uchar*)=nullptr;
    void (*closeMac)()=nullptr;
#endif
public:
    QString label;
#ifdef Q_OS_LINUX
    // Discover loopbacks by querying their driver. Never select a physical
    // webcam as a sink, even if its display name matches a loopback.
    static QList<QPair<QString,QString>> sinks(){
        QList<QPair<QString,QString>> result;
        QDir nodes("/sys/class/video4linux");
        for(const auto &node:nodes.entryList({"video*"},QDir::Dirs)){
            if(!QFileInfo(nodes.filePath(node)).canonicalFilePath().startsWith("/sys/devices/virtual/")) continue;
            const auto path="/dev/"+node;
            int candidate=::open(path.toLocal8Bit(),O_RDONLY|O_NONBLOCK|O_CLOEXEC);
            if(candidate<0) continue;
            v4l2_capability cap{};
            if(ioctl(candidate,VIDIOC_QUERYCAP,&cap)==0 && QByteArray((char*)cap.driver)=="v4l2 loopback"){
                auto flags=(cap.capabilities&V4L2_CAP_DEVICE_CAPS)?cap.device_caps:cap.capabilities;
                if(flags&V4L2_CAP_VIDEO_OUTPUT)
                    result.append(qMakePair(path,QString::fromLocal8Bit((char*)cap.card)));
            }
            ::close(candidate);
        }
        return result;
    }
#endif
    ~Output(){ close(); }
    void close() {
#ifdef Q_OS_LINUX
        if(fd>=0) { ::close(fd); fd=-1; }
        if(pipe.state()!=QProcess::NotRunning) {
            pipe.closeWriteChannel();
            if(!pipe.waitForFinished(600)){pipe.kill();pipe.waitForFinished(600);}
        }
#elif defined(Q_OS_WIN)
        if(view) { SecureZeroMemory(view,1280*720*3+16); UnmapViewOfFile(view); view=nullptr; }
        if(mapping) {CloseHandle(mapping);mapping=nullptr;}
#elif defined(Q_OS_MACOS)
        if(closeMac) closeMac();
        closeMac=nullptr; sendMac=nullptr;
#endif
        label.clear();
    }
    QString start(QSize size,int fps,int backend,QString selected={}) {
        close();
#ifdef Q_OS_LINUX
        QString path=selected.isEmpty()?loopback():selected;
        if(backend==1 || (!backend && !path.isEmpty())){
            if(path.isEmpty()) return "No VeylumaCam V4L2 device. Open Camera setup or select PipeWire for a compatible app.";
            fd=::open(path.toLocal8Bit(),O_RDWR|O_NONBLOCK|O_CLOEXEC);
            if(fd<0) return path+": "+QString::fromLocal8Bit(strerror(errno));
            v4l2_capability cap{};
            if(ioctl(fd,VIDIOC_QUERYCAP,&cap)<0 || QByteArray((char*)cap.driver)!="v4l2 loopback" ||
               !((cap.capabilities&V4L2_CAP_DEVICE_CAPS ? cap.device_caps:cap.capabilities)&V4L2_CAP_VIDEO_OUTPUT)){
                close(); return "V4L2 output unavailable. Close other camera producers.";
            }
            v4l2_format f{};
            f.type=V4L2_BUF_TYPE_VIDEO_OUTPUT;
            auto &pix=f.fmt.pix;
            pix.width=size.width();pix.height=size.height();pix.pixelformat=V4L2_PIX_FMT_YUYV;
            pix.field=V4L2_FIELD_NONE;pix.bytesperline=pix.width*2;pix.sizeimage=pix.bytesperline*pix.height;
            pix.colorspace=V4L2_COLORSPACE_SMPTE170M;
            if(ioctl(fd,VIDIOC_S_FMT,&f)<0 || pix.pixelformat!=V4L2_PIX_FMT_YUYV ||
                int(pix.width)!=size.width() || int(pix.height)!=size.height() || pix.bytesperline!=pix.width*2){
                close();return "Camera format locked. Close receiving apps and try again.";
            }
            v4l2_streamparm rate{};
            rate.type=f.type;rate.parm.output.timeperframe={1,unsigned(fps)};
            ioctl(fd,VIDIOC_S_PARM,&rate);
            packed.resize(size.width()*size.height()*2);
            label=QString::fromLocal8Bit((char*)cap.card)+" · "+path;
        } else {
            pipe.start(QCoreApplication::applicationDirPath()+"/veylumacam-pw",
                {QString::number(size.width()),QString::number(size.height()),QString::number(fps),"--yuy2"});
            if(!pipe.waitForStarted(2500)||!pipe.waitForReadyRead(3000)||pipe.readLine().trimmed()!="READY"){
                close();return "PipeWire unavailable. Check your desktop session or use V4L2.";
            }
            packed.resize(size.width()*size.height()*2);
            label="VeylumaCam · PipeWire";
        }
#elif defined(Q_OS_WIN)
        QSettings key("HKEY_CLASSES_ROOT\\CLSID\\{922BEAB1-7373-419A-8E64-4787787816EA}\\InprocServer32",QSettings::NativeFormat);
        if(key.allKeys().isEmpty()) return "Run the Windows installer to register the camera.";
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,1280*720*3+16,L"Local\\VeylumaCam.video.v1");
        if(mapping) view=(uchar*)MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,1280*720*3+16);
        if(!view){close();return "Unable to open the camera frame buffer.";}
        label="VeylumaCam · 720p";
#elif defined(Q_OS_MACOS)
        bridge.setFileName(QCoreApplication::applicationDirPath()+"/../Frameworks/libveyluma.dylib");
        auto openMac=reinterpret_cast<int(*)()>(bridge.resolve("vey_open"));
        sendMac=reinterpret_cast<int(*)(const uchar*)>(bridge.resolve("vey_send"));
        closeMac=reinterpret_cast<void(*)()>(bridge.resolve("vey_close"));
        if(!openMac||!sendMac||!closeMac) return "This test build has no signed system extension.";
        if(openMac()){
            auto activate=reinterpret_cast<void(*)()>(bridge.resolve("vey_activate"));
            if(activate) activate();
            return "Approve the camera extension in System Settings and try again.";
        }
        label="VeylumaCam · 720p";
#endif
        return {};
    }
    bool send(const QImage &im){
#ifdef Q_OS_LINUX
        if(fd<0){
            if(pipe.state()!=QProcess::Running) return false;
            if(pipe.bytesToWrite()) return true;
        }
        if(im.width()%2 || packed.size()!=im.width()*im.height()*2) return false;
        {
            uchar *d=(uchar*)packed.data();
            for(int y=0;y<im.height();y++){
                const uchar *p=im.constScanLine(y);
                for(int x=0;x<im.width();x+=2,p+=8,d+=4){
                    int b=p[0]+p[4],g=p[1]+p[5],r=p[2]+p[6];
                    d[0]=16+((66*p[2]+129*p[1]+25*p[0]+128)>>8);
                    d[1]=128+((-38*r-74*g+112*b+256)>>9);
                    d[2]=16+((66*p[6]+129*p[5]+25*p[4]+128)>>8);
                    d[3]=128+((112*r-94*g-18*b+256)>>9);
                }
            }
            if(fd<0) return pipe.write(packed)==packed.size();
            auto n=::write(fd,packed.constData(),packed.size());
            return n==packed.size() || (n<0 && errno==EAGAIN);
        }
#elif defined(Q_OS_WIN)
        auto img=im.scaled(1280,720).convertToFormat(QImage::Format_BGR888);
        auto header=reinterpret_cast<volatile quint64*>(view);
        header[0]=++index; MemoryBarrier();
        for(int y=0;y<720;y++) memcpy(view+16+3840*y,img.constScanLine(719-y),3840);
        header[1]=GetTickCount64(); MemoryBarrier(); header[0]=++index;
        return true;
#else
        return sendMac && sendMac(im.scaled(1280,720).constBits())==0;
#endif
    }
};

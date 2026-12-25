#include "effects.h"
#include <cstdio>
#include <cstdint>
#include <cstring>

// A moving subject in front of a deliberately similar, high-backed chair.
// The lower half is measured separately so that the stable face cannot
// conceal problems at the shoulders. No real camera frames are required.
static QImage room,person;
static const QSize size(1280,720);
static QImage photograph(int frame,int scene,QImage &truth){
    int x=294,y=42;
    if(frame>=56 && frame<80)x+=4*(frame-55);
    if(frame>=80){x+=96-23*std::min(frame-79,11);y-=12*std::min(frame-79,11);}
    truth=QImage(size,QImage::Format_ARGB32_Premultiplied);
    truth.fill(Qt::transparent);
    if(frame<104 || frame>=112){
        QPainter p(&truth);
        p.drawImage(QRect(x,y,710,710),person);
    }
    // Move the head independently, leaving the measured torso fixed.
    if(frame<0){
        int shift=int(14*sin(frame*.37));
        for(int j=0;j<364;++j){
            int d=shift*std::min(80,364-j)/80;
            auto p=reinterpret_cast<QRgb*>(truth.scanLine(j));
            if(d)memmove(p+std::max(0,d),p+std::max(0,-d),(size.width()-std::abs(d))*sizeof(QRgb));
        }
    }
    QImage input(size,QImage::Format_RGB32);
    {
        QPainter p(&input);
        p.drawImage(input.rect(),room,QRect(scene%2*836+2,scene/2*470+2,832,467));
        if(scene!=1){
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(QColor(192,190,195),34));
            p.setBrush(QColor(19,22,25));
            p.drawRoundedRect(QRect(401,298,467,660),115,150);
            p.setPen(Qt::NoPen);p.setBrush(QColor(24,22,23));
            p.drawRoundedRect(QRect(420,265,388,101),32,32);
        }
        p.drawImage(0,0,truth);
        p.fillRect(input.rect(),QColor(0,0,0,scene==1?154:190));
    }
    // Sensor noise, a changing black level and a slow exposure drift.
    uint32_t seed=89361u+frame*107273u;
    auto random=[&](){seed=1664525u*seed+1013904223u;return int(seed>>28);};
    const int exposure=int(4*sin(.61*frame)+2*sin(1.81*frame));
    for(int y=0;y<size.height();++y){
        auto row=input.scanLine(y);
        for(int x=0;x<size.width();++x,row+=4){
            int noise=exposure+random()-random();
            for(int c=0;c<3;c++)row[c]=uchar(std::clamp(row[c]+noise+(random()-8)/3,0,255));
        }
    }
    return input;
}
struct Metric{
    double tp=0,fp=0,fn=0,jitter=0,flips=0,soft=0;
    int count=0;
    void add(const QImage &mask,const QImage &last,const QImage &truth){
        ++count;
        for(int y=370;y<size.height();++y){
            auto a=mask.constScanLine(y),b=last.constScanLine(y);
            auto t=reinterpret_cast<const QRgb*>(truth.constScanLine(y));
            for(int x=0;x<size.width();x++){
                bool in=qAlpha(t[x])>=128;
                tp+=in&&a[x]>=128;fp+=!in&&a[x]>=128;fn+=in&&a[x]<128;
                flips+=(a[x]>=128)!=(b[x]>=128);
                jitter+=abs(int(a[x])-b[x])/255.;
                soft+=a[x]>30 && a[x]<225;
            }
        }
    }
    double iou()const{return 100*tp/(tp+fp+fn);}
    void report(const char *title)const{
        printf("%s IoU %.3f%%, FP %.0f FN %.0f soft %.0f changes %.1f flips %.1f\n",title,iou(),fp/count,fn/count,soft/count,jitter/count,flips/count);
    }
};
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    room=QImage("assets/rooms.webp");person=QImage("tests/subject.webp");
    if(room.isNull()||person.isNull())return 2;
    Settings s;s.mode=2;s.inspection=1;s.model=Segmenter::Rvm;s.size=size;
    s.stability=100;s.cut=29;s.softness=70;s.trimFurniture=true;
    s.backdrop=QImage(size,QImage::Format_RGB32);s.backdrop.fill(Qt::black);
    Effects fx;
    int cases=argc>1?std::clamp(atoi(argv[1]),1,4):4;
    bool pass=true;
    for(int scene=0;scene<cases;++scene){
        s.sessionId++;
        QImage truth,mask,last;
        Metric still,slow,fast,talk,again;
        double memory=0,emptyPeak=0;
        qint64 ns=0;
        printf("Scene %d\n",scene);
        for(int i=0;i<144;++i){
            int f=i<56?i:i<80?i-80:i-24;
            auto src=photograph(f,scene,truth);
            QElapsedTimer clock;clock.start();
            fx.apply(src,s,mask);
            if(f>=8 && f<112)ns+=clock.nsecsElapsed();
            if(f<0)talk.add(mask,last,truth);
            if(f>=8 && f<56)still.add(mask,last,truth);
            if(f>=56 && f<80)slow.add(mask,last,truth);
            if(f>=80 && f<92)fast.add(mask,last,truth);
            if(f>=112)again.add(mask,last,truth);
            if(f>=104 && f<112){
                double cover=0;
                for(int y=0;y<size.height();++y){auto p=mask.constScanLine(y);for(int x=0;x<size.width();++x)cover+=p[x];}
                memory=cover/size.width()/size.height()/2.55;
                emptyPeak=std::max(emptyPeak,memory);
                printf(" %.3f",memory);
            }
            last=mask;
        }
        printf(" %% remaining, %.2f ms/frame\n",ns/104e6);
        still.report("Still");talk.report("Talk ");slow.report("Slow ");
        fast.report("Fast ");again.report("Again");fflush(stdout);
        // Check for over-smoothing and a stuck or fully erased silhouette.
        pass &= still.jitter/still.count<155 && talk.jitter/talk.count<155;
        pass &= still.iou()>95 && talk.iou()>95 && slow.iou()>96 && fast.iou()>86;
        pass &= emptyPeak<1 && again.iou()>74;
    }
    return pass?0:3;
}

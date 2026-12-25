#pragma once
#include <QtGui>
#include <algorithm>
#include <cmath>
#include <memory>
#ifndef PREVIEW_ONLY
#include <onnxruntime_cxx_api.h>
#endif

struct Settings {
    QSize size{1280,720};
    int light=0, contrast=100, zoom=100, x=50, y=50, mode=0, cut=50, blur=20;
    int inspection=0;
    bool mirror=false;
    QImage backdrop,room,paint;
    quint64 sessionId=0;
    int stability=75;
};

inline QImage fit(const QImage &src,QSize size,int zoom=100,int x=50,int y=50) {
    if(src.isNull()) return {};
    double k=std::min(double(src.width())/size.width(),double(src.height())/size.height())*100/zoom;
    QSize crop=size*k;
    return src.copy((src.width()-crop.width())*x/100,(src.height()-crop.height())*y/100,
                    crop.width(),crop.height()).scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_RGB32);
}

// Three separable box filters approximate a Gaussian. Transpose each pass
// so both sliding windows read contiguous pixels, independent of radius.
inline QImage blurPass(const QImage &src,int radius) {
    QImage dst(src.height(),src.width(),QImage::Format_RGB32);
    const int n=radius*2+1;
    auto out=reinterpret_cast<QRgb*>(dst.bits());
    for(int y=0;y<src.height();++y){
        auto row=reinterpret_cast<const QRgb*>(src.constScanLine(y));
        int r=0,g=0,b=0;
        auto add=[&](int x,int sign){
            QRgb v=row[std::clamp(x,0,src.width()-1)];
            r+=sign*qRed(v);g+=sign*qGreen(v);b+=sign*qBlue(v);
        };
        for(int i=-radius;i<=radius;++i) add(i,1);
        for(int x=0;x<src.width();++x){
            out[x*src.height()+y]=qRgb((r+radius)/n,(g+radius)/n,(b+radius)/n);
            add(x-radius,-1);add(x+radius+1,1);
        }
    }
    return dst;
}

inline QImage softFocus(const QImage &im,int strength){
    int scale=strength>=12 ? 4 : strength>=5 ? 2 : 1;
    QImage work=im.scaled(im.size()/scale,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                  .convertToFormat(QImage::Format_RGB32);
    for(int i=0;i<3;++i){
        int radius=std::max(1,(3*strength+i*scale)/(3*scale));
        work=blurPass(blurPass(work,radius),radius);
    }
    return work.scaled(im.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
               .convertToFormat(QImage::Format_RGB32);
}

// Softmax weights in model order. Favor ambiguous arms and clothing,
// while allowing a stricter cut to suppress accessories and furniture.
inline uchar personAlpha(const float *p,float sum,float t){
    float body=p[2]+p[4];
    float boost=1.6f*(1-std::abs(t))*body;
    float fg=(p[1]+body+p[3]+boost+(1-std::max(0.f,t))*p[5])/(sum+boost);
    float center=.44f+(t<0?.33f:.45f)*t;
    float width=.48f-.32f*std::abs(t);
    float u=std::clamp((fg-center)/width+.5f,0.f,1.f);
    return uchar(255*u*u*(3-2*u)+.5f);
}

inline QRgb regionColor(int category) {
    switch(category){
        case 1: case 3: return qRgb(255,182,76);
        case 2: case 4: return qRgb(55,225,199);
        case 5: return qRgb(197,135,255);
        default: return qRgb(12,18,30);
    }
}

struct RoomCapture {
    static constexpr int delay=5000, end=8000;
    int count=0,last=-1000,first=0;
    QSize size;
    std::vector<unsigned> sums;
    void sample(const QImage &frame,int ms){
        if(ms<delay || ms>=end || ms-last<150 || frame.isNull()) return;
        auto reduced=frame.scaledToWidth(320,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        if(!count){
            size=reduced.size();first=ms;
            sums.assign(reduced.sizeInBytes(),0);
        }
        if(size!=reduced.size()) return;
        for(size_t i=0;i<sums.size();++i) sums[i]+=reduced.constBits()[i];
        last=ms;++count;
    }
    QImage finish() const {
        if(count<8 || last-first<2000) return {};
        QImage room(size,QImage::Format_RGB32);
        auto p=room.bits();
        for(size_t i=0;i<sums.size();++i) p[i]=uchar((sums[i]+count/2)/count);
        return room;
    }
};

// Compare unedited camera pixels. Only revise uncertain predictions.
inline void refineRoom(QImage &alpha,const QImage &source,const Settings &s){
    if(s.room.isNull()) return;
    auto now=source.scaledToWidth(320,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    if(now.size()!=s.room.size()) return;
    auto diff=QImage(now.size(),QImage::Format_RGB32);
    for(int y=0;y<now.height();++y){
        auto a=now.constScanLine(y),b=s.room.constScanLine(y);
        auto dst=reinterpret_cast<QRgb*>(diff.scanLine(y));
        for(int x=0;x<now.width();++x,a+=4,b+=4){
            int d=(std::abs(a[0]-b[0])+std::abs(a[1]-b[1])+std::abs(a[2]-b[2]))/3;
            dst[x]=qRgb(d,d,d);
        }
    }
    diff=fit(diff,s.size.scaled(320,320,Qt::KeepAspectRatio),s.zoom,s.x,s.y).scaled(alpha.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    if(s.mirror) diff=diff.mirrored(true,false);
    for(int y=0;y<alpha.height();++y){
        auto p=alpha.scanLine(y);
        auto d=diff.constScanLine(y);
        for(int x=0;x<alpha.width();++x){
            int strength=std::clamp(int(d[4*x])-21,-12,12);
            int v=p[x];
            p[x]=uchar(v+strength*v*(255-v)/(12*255));
        }
    }
}

// Hold a separate history of scores and binary decisions. Never feed an
// already feathered edge back into the next mask.
class Matte {
    QImage scores,inside,previous;
    quint64 sessionId=0;
    qint64 roomKey=0;
    int cut=-1,zoom=0,x=0,y=0;
    bool mirror=false;
public:
    void reset(){scores={};inside={};previous={};}
    void process(QImage &alpha,const QImage &rgb,const Settings &s){
        const bool same=!scores.isNull() && scores.size()==alpha.size() &&
            sessionId==s.sessionId && cut==s.cut && roomKey==s.room.cacheKey() &&
            zoom==s.zoom && x==s.x && y==s.y && mirror==s.mirror;
        sessionId=s.sessionId;cut=s.cut;roomKey=s.room.cacheKey();
        zoom=s.zoom;x=s.x;y=s.y;mirror=s.mirror;
        QImage current(alpha.size(),QImage::Format_Grayscale8);
        for(int j=0;j<alpha.height();++j){
            auto a=alpha.scanLine(j),out=current.scanLine(j);
            auto old=same?scores.constScanLine(j):nullptr;
            auto was=same?inside.constScanLine(j):nullptr;
            auto src=rgb.constScanLine(j);
            auto last=same?previous.constScanLine(j):nullptr;
            for(int i=0;i<alpha.width();++i){
                int threshold=124;
                if(same && s.stability){
                    int motion=0;
                    for(int c=0;c<3;c++)
                        motion=std::max(motion,std::abs(src[3*i+c]-last[3*i+c]));
                    int hold=std::clamp(46-motion,0,36)*s.stability/36;
                    // Large color changes follow the new video immediately.
                    int weight=std::min(hold,86);
                    a[i]=uchar((a[i]*(100-weight)+old[i]*weight+50)/100);
                    threshold+=(was[i]?-1:1)*hold/3;
                }
                out[i]=a[i]>=threshold?255:0;
            }
        }
        scores=alpha;inside=current;previous=rgb;
        // Only boundary pixels can be translucent. Fill pinholes and reject
        // isolated foreground specks using the eight adjacent decisions.
        QImage matte(alpha.size(),QImage::Format_Grayscale8);
        for(int j=0;j<alpha.height();++j){
            auto a=current.constScanLine(std::max(0,j-1));
            auto b=current.constScanLine(j);
            auto c=current.constScanLine(std::min(alpha.height()-1,j+1));
            auto out=matte.scanLine(j);
            for(int i=0;i<alpha.width();++i){
                int l=std::max(i-1,0),r=std::min(i+1,alpha.width()-1);
                int n=(a[l]+a[i]+a[r]+b[l]+b[i]+b[r]+c[l]+c[i]+c[r])/255;
                out[i]=n<=2?0:n>=7?255:uchar((n-2)*51);
            }
        }
        alpha=matte;
    }
};

inline void applyPaint(QImage &alpha,const QImage &paint){
    if(paint.isNull() || paint.size()!=alpha.size()) return;
    for(int y=0;y<alpha.height();++y){
        auto a=alpha.scanLine(y);
        auto p=paint.constScanLine(y);
        for(int x=0;x<alpha.width();++x)
            if(p[x]!=128) a[x]=p[x];
    }
}

class Effects {
    Matte matte;
#ifndef PREVIEW_ONLY
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING,"VeylumaCam"};
    std::unique_ptr<Ort::Session> session;
#endif
    QImage mask(const QImage &src,int cut,QImage &regions,const Settings &roomSettings,const QImage &raw) {
        auto small=src.scaled(256,256,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB888);
        QImage alpha(256,256,QImage::Format_Grayscale8);
#ifdef PREVIEW_ONLY
        Q_UNUSED(src)
        Q_UNUSED(cut)
        alpha.fill(0);if(!regions.isNull()) regions.fill(regionColor(0));
#else
        if(!session) {
            QFile model(":/model.onnx");
            if(!model.open(QIODevice::ReadOnly)) throw std::runtime_error("Missing segmentation model");
            auto data=model.readAll();
            Ort::SessionOptions options;
            options.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount()/2,1,4));
            session=std::make_unique<Ort::Session>(env,data.constData(),size_t(data.size()),options);
        }
        std::vector<float> input(256*256*3);
        for(size_t i=0;i<input.size();i++) input[i]=small.constBits()[i]/255.f;
        int64_t dims[]={1,256,256,3};
        auto mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
        auto tensor=Ort::Value::CreateTensor<float>(mem,input.data(),input.size(),dims,4);
        Ort::AllocatorWithDefaultOptions allocator;
        auto in=session->GetInputNameAllocated(0,allocator), out=session->GetOutputNameAllocated(0,allocator);
        const char *names[]={in.get(),out.get()};
        auto result=session->Run(Ort::RunOptions{nullptr},names,&tensor,1,names+1,1);
        if(result[0].GetTensorTypeAndShapeInfo().GetShape()!=std::vector<int64_t>({1,256,256,6}))
            throw std::runtime_error("Unexpected segmentation output");
        auto p=result[0].GetTensorData<float>();
        float t=(cut-50)/50.f;
        auto a=alpha.bits();
        for(int i=0;i<256*256;i++,p+=6) {
            float peak=*std::max_element(p,p+6), sum=0, prob[6];
            for(int j=0;j<6;j++) sum+=(prob[j]=std::exp(p[j]-peak));
            if(!regions.isNull())
                regions.setPixel(i%256,i/256,regionColor(int(std::max_element(p,p+6)-p)));
            a[i]=personAlpha(prob,sum,t);
        }
#endif
        refineRoom(alpha,raw,roomSettings);
        matte.process(alpha,small,roomSettings);
        return alpha.scaled(src.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_Grayscale8);
    }

public:
    QImage apply(QImage src,const Settings &s,QImage &inspection) {
        QImage im=fit(src,s.size,s.zoom,s.x,s.y);
        if(im.isNull()) return {};
        if(s.mirror) im=im.mirrored(true,false);
        inspection={};
        QImage regions,alpha;
        if(!s.mode && !s.inspection) matte.reset();
        else {
            if(s.inspection==2) regions=QImage(256,256,QImage::Format_RGB32);
            alpha=mask(im,s.cut,regions,s,src);
            applyPaint(alpha,s.paint);
        }
        if(s.light || s.contrast!=100) {
            uchar lut[256];
            for(int i=0;i<256;i++) lut[i]=uchar(std::clamp((i-128)*s.contrast/100+128+s.light,0,255));
            for(int y=0;y<im.height();y++){
                auto row=im.scanLine(y);
                for(int x=0;x<im.width();x++,row+=4)
                    for(int c=0;c<3;c++) row[c]=lut[row[c]];
            }
        }
        if(s.inspection==1) inspection=alpha;
        if(s.inspection==2){
            inspection=im.copy();
            QPainter paint(&inspection);
            paint.setOpacity(.68);
            paint.drawImage(im.rect(),regions);
        }
        if(!s.mode) return im;
        QImage bg;
        if(s.mode==2 && !s.backdrop.isNull()) bg=fit(s.backdrop,s.size);
        else bg=softFocus(im,s.blur);
        if(bg.isNull()) throw std::runtime_error("Could not prepare background");
        for(int y=0;y<im.height();y++){
            auto row=im.scanLine(y);
            auto back=bg.constScanLine(y);
            auto a=alpha.constScanLine(y);
            for(int x=0;x<im.width();x++,row+=4,back+=4)
                for(int c=0;c<3;c++) row[c]=uchar((row[c]*a[x]+back[c]*(255-a[x])+127)/255);
        }
        return im;
    }
};

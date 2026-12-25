#pragma once
#include <QtGui>
#include <algorithm>
#include <cmath>
#include <memory>
#include "tracking.h"
#ifndef PREVIEW_ONLY
#include <onnxruntime_cxx_api.h>
#endif

enum class Segmenter { Portrait, Classic, Landscape };

struct Settings {
    QSize size{1280,720};
    int light=0, contrast=100, zoom=100, x=50, y=50, mode=0, cut=50, blur=20;
    int inspection=0;
    Segmenter model=Segmenter::Portrait;
    int softness=45;
    bool mirror=false;
    QImage backdrop,room,paint;
    BodyPaint moving;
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
    std::vector<QImage> samples;
    void sample(const QImage &frame,int ms){
        if(ms<delay || ms>=end || ms-last<150 || frame.isNull()) return;
        auto reduced=frame.scaledToWidth(320,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        if(!count) first=ms;
        if(count && reduced.size()!=samples.front().size()) return;
        last=ms;++count;samples.push_back(reduced);
    }
    bool enough() const {return count>=8 && last-first>=2000;}
    QImage finish() const {
        if(!enough()) return {};
        QImage room(samples.front().size(),QImage::Format_RGB32);
        auto p=room.bits();
        // Median rejects brief motion. Reject a changing scene rather than
        // making a reference from a person walking through the picture.
        int changing=0;
        std::vector<uchar> values(count);
        for(qsizetype i=0;i<room.sizeInBytes();i+=4){
            int variation=0;
            for(int c=0;c<3;c++){
                for(int j=0;j<count;++j) values[j]=samples[j].constBits()[i+c];
                std::sort(values.begin(),values.end());
                p[i+c]=values[count/2];
                variation+=values[count*3/4]-values[count/4];
            }
            p[i+3]=255;
            if(variation>60) ++changing;
        }
        if(changing>room.width()*room.height()/16) return {};
        return room;
    }
};

// Compare the raw frames in camera coordinates. Estimate a bounded per-channel
// exposure shift from the margins before transforming the difference map.
inline QImage refineRoom(QImage &alpha,const QImage &source,const Settings &s,Pose pose={}){
    if(s.room.isNull()) return {};
    auto now=source.scaledToWidth(320,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    if(now.size()!=s.room.size()) return {};
    int hist[3][51]={},offset[3]={},samples=0;
    for(int y=0;y<now.height();y+=3){
        auto a=now.constScanLine(y),b=s.room.constScanLine(y);
        for(int x=0;x<now.width();x+=3){
            if(x>now.width()/8 && x<now.width()*7/8 && y>now.height()/10) continue;
            for(int c=0;c<3;c++) ++hist[c][std::clamp(a[4*x+c]-b[4*x+c]+25,0,50)];
            samples++;
        }
    }
    for(int c=0;c<3;c++){
        int n=0;
        for(int k=0;k<51;k++) if((n+=hist[c][k])>samples/2){offset[c]=k-25;break;}
    }
    QImage diff(now.size(),QImage::Format_RGB32);
    for(int y=0;y<now.height();++y){
        auto a=now.constScanLine(y),b=s.room.constScanLine(y);
        auto dst=reinterpret_cast<QRgb*>(diff.scanLine(y));
        for(int x=0;x<now.width();++x,a+=4,b+=4){
            int d=0;
            for(int c=0;c<3;++c) d+=std::abs(a[c]-b[c]-offset[c]);
            d=std::min(d/3,255);
            dst[x]=qRgb(d,d,d);
        }
    }
    diff=fit(diff,s.size.scaled(320,320,Qt::KeepAspectRatio),s.zoom,s.x,s.y)
            .scaled(alpha.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
            .convertToFormat(QImage::Format_Grayscale8);
    if(s.mirror) diff=diff.mirrored(true,false);
    for(int y=0;y<alpha.height();++y){
        auto p=alpha.scanLine(y);
        auto d=diff.constScanLine(y);
        for(int x=0;x<alpha.width();++x){
            int v=p[x];
            if(pose.valid()){
                auto pos=pose.local({x*double(s.size.width())/alpha.width(),y*double(s.size.height())/alpha.height()});
                if(pos.y()>0 && pos.y()<3.2 && std::abs(pos.x())<.78 &&
                   d[x]>36 && s.cut<75) v=std::max(v,174);
            }
            // A strong match to the empty room can correct even a solid
            // false positive. Changes far from a person are never enough alone.
            if(d[x]<12) v=v*(d[x]+1)/15;
            else if(d[x]>=25) v+=v*(255-v)/255;
            p[x]=uchar(v);
        }
    }
    return diff;
}

// Hold a separate history of scores and binary decisions. Never feed an
// already feathered edge back into the next mask.
class Matte {
    QImage scores,inside,previous;
    quint64 sessionId=0;
    qint64 roomKey=0;
    int cut=-1,zoom=0,x=0,y=0;
    bool mirror=false;
    Segmenter model=Segmenter::Portrait;
public:
    void reset(){scores={};inside={};previous={};}
    void process(QImage &alpha,const QImage &rgb,const Settings &s){
        const bool same=!scores.isNull() && scores.size()==alpha.size() &&
            sessionId==s.sessionId && model==s.model && cut==s.cut && roomKey==s.room.cacheKey() &&
            zoom==s.zoom && x==s.x && y==s.y && mirror==s.mirror;
        sessionId=s.sessionId;model=s.model;cut=s.cut;roomKey=s.room.cacheKey();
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

// Joint upsampling: only refine the transition band. Neighboring mask
// samples that match the original full-resolution color carry more weight.
// Solid foreground/background and subsequent brush overrides stay exact.
inline QImage refineEdges(const QImage &alpha,const QImage &guide,
                          const QImage &frame,int softness){
    QImage result=alpha.scaled(frame.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                       .convertToFormat(QImage::Format_Grayscale8);
    const int w=alpha.width(),h=alpha.height();
    const float k=std::clamp(softness,0,100)*.01f;
    const float sigma=14+38*k,range=3*sigma*sigma;
    const float gain=1.f/(.28f+.72f*k);
    const float influence=.82f-.52f*k;
    for(int y=0;y<frame.height();++y){
        auto dst=result.scanLine(y);
        auto pixels=reinterpret_cast<const QRgb*>(frame.constScanLine(y));
        const float gy=(y+.5f)*h/frame.height()-.5f;
        const int cy=int(gy+.5f);
        for(int x=0;x<frame.width();++x){
            if(dst[x]==0 || dst[x]==255) continue;
            const float gx=(x+.5f)*w/frame.width()-.5f;
            const int cx=int(gx+.5f);
            float sum=0,weights=0;
            const QRgb pixel=pixels[x];
            for(int j=std::max(0,cy-1);j<=std::min(h-1,cy+1);++j){
                auto row=alpha.constScanLine(j);
                auto rgb=guide.constScanLine(j);
                const float wy=1.6f-std::abs(gy-j);
                for(int i=std::max(0,cx-1);i<=std::min(w-1,cx+1);++i){
                    int dr=qRed(pixel)-rgb[3*i],dg=qGreen(pixel)-rgb[3*i+1],db=qBlue(pixel)-rgb[3*i+2];
                    float weight=wy*(1.6f-std::abs(gx-i))/(range+dr*dr+dg*dg+db*db);
                    sum+=row[i]*weight;weights+=weight;
                }
            }
            float guided=dst[x]+influence*(sum/weights-dst[x]);
            dst[x]=uchar(std::clamp((guided-127.5f)*gain+128.f,0.f,255.f));
        }
    }
    return result;
}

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
    PersonTracker tracker;
    quint64 cameraSession=0;
    bool flipped=false;
    Pose pose;
#ifndef PREVIEW_ONLY
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING,"VeylumaCam"};
    std::unique_ptr<Ort::Session> session,portraitSession,landscapeSession;
    void openModel(std::unique_ptr<Ort::Session> &target,const char *path){
        if(target) return;
        QFile model(QString::fromLatin1(path));
        if(!model.open(QIODevice::ReadOnly)) throw std::runtime_error("Missing segmentation model");
        const auto data=model.readAll();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount()/2,1,4));
        options.AddConfigEntry("session.intra_op.allow_spinning","0");
        target=std::make_unique<Ort::Session>(env,data.constData(),size_t(data.size()),options);
    }
    void classify(const QImage &small,int cut,QImage &head,QImage &regions,QImage &alpha){
        openModel(session,":/model.onnx");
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
        auto labels=head.bits();
        for(int i=0;i<256*256;i++,p+=6) {
            float peak=*std::max_element(p,p+6), sum=0, prob[6];
            for(int j=0;j<6;j++) sum+=(prob[j]=std::exp(p[j]-peak));
            int category=int(std::max_element(p,p+6)-p);
            if((category==1 || category==3) && prob[category]>.48f*sum)
                labels[i]=category==3?2:1;
            if(!regions.isNull()) regions.setPixel(i%256,i/256,regionColor(category));
            a[i]=personAlpha(prob,sum,t);
        }
    }

    // MediaPipe Selfie Segmentation Landscape. The ONNX Community export
    // consumes sRGB floats in [0,1] and returns one foreground probability.
    QImage landscapeMask(const QImage &src,int cut){
        openModel(landscapeSession,":/landscape.onnx");
        constexpr int w=256,h=144,n=w*h;
        const auto shape=landscapeSession->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
        const bool planar=shape.size()==4 && shape[1]==3;
        if(shape.size()!=4 || (!planar && shape[3]!=3))
            throw std::runtime_error("Unexpected Landscape model input");
        const auto rgb=src.scaled(w,h,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                          .convertToFormat(QImage::Format_RGB888);
        auto pixels=rgb.constBits();
        std::vector<float> input(n*3);
        for(int i=0;i<n;++i) for(int c=0;c<3;++c)
            input[planar?c*n+i:i*3+c]=pixels[i*3+c]/255.f;
        int64_t dims[]={1,planar?3:h,planar?h:w,planar?w:3};
        auto mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
        auto tensor=Ort::Value::CreateTensor<float>(mem,input.data(),input.size(),dims,4);
        Ort::AllocatorWithDefaultOptions allocator;
        auto in=landscapeSession->GetInputNameAllocated(0,allocator);
        auto out=landscapeSession->GetOutputNameAllocated(0,allocator);
        const char *names[]={in.get(),out.get()};
        auto result=landscapeSession->Run(Ort::RunOptions{nullptr},names,&tensor,1,names+1,1);
        auto info=result[0].GetTensorTypeAndShapeInfo();
        auto spatial=info.GetShape();
        spatial.erase(std::remove(spatial.begin(),spatial.end(),1),spatial.end());
        if(info.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
           spatial!=std::vector<int64_t>({h,w})) throw std::runtime_error("Unexpected Landscape output");
        auto data=result[0].GetTensorData<float>();
        QImage confidence(w,h,QImage::Format_Grayscale8);
        auto dst=confidence.bits();
        float center=.46f+(cut-50)*.006f;
        for(int i=0;i<n;++i){
            if(!std::isfinite(data[i]) || data[i]<-.001f || data[i]>1.001f)
                throw std::runtime_error("Invalid Landscape score");
            float u=std::clamp((data[i]-center)/.32f+.5f,0.f,1.f);
            dst[i]=uchar(255*u*u*(3-2*u)+.5f);
        }
        // All masks share the same coordinates for tracking and room history.
        return confidence.scaled(256,256,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                         .convertToFormat(QImage::Format_Grayscale8);
    }

    // PP-HumanSeg uses planar RGB [-1,1] and two probability maps.
    QImage portraitMask(const QImage &src,int cut){
        openModel(portraitSession,":/portrait.onnx");
        constexpr int side=192,n=side*side;
        auto rgb=src.scaled(side,side,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_RGB888);
        std::vector<float> input(3*n);
        auto pixels=rgb.constBits();
        for(int i=0;i<n;++i) for(int c=0;c<3;++c)
            input[c*n+i]=pixels[3*i+c]/127.5f-1.f;
        int64_t dims[]={1,3,side,side};
        auto mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
        auto tensor=Ort::Value::CreateTensor<float>(mem,input.data(),input.size(),dims,4);
        Ort::AllocatorWithDefaultOptions allocator;
        auto in=portraitSession->GetInputNameAllocated(0,allocator);
        auto out=portraitSession->GetOutputNameAllocated(0,allocator);
        const char *names[]={in.get(),out.get()};
        auto result=portraitSession->Run(Ort::RunOptions{nullptr},names,&tensor,1,names+1,1);
        if(result[0].GetTensorTypeAndShapeInfo().GetShape()!=std::vector<int64_t>({1,2,side,side}))
            throw std::runtime_error("Unexpected portrait output shape");
        const float *p=result[0].GetTensorData<float>();
        QImage confidence(side,side,QImage::Format_Grayscale8);
        auto a=confidence.bits();
        const float center=.46f+(cut-50)*.006f;
        for(int i=0;i<n;++i){
            float fg=p[n+i];
            if(!std::isfinite(fg) || std::abs(p[i]+fg-1.f)>.01f)
                throw std::runtime_error("Invalid portrait confidence");
            float u=std::clamp((fg-center)/.32f+.5f,0.f,1.f);
            a[i]=uchar(255*u*u*(3-2*u)+.5f);
        }
        return confidence.scaled(256,256,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                         .convertToFormat(QImage::Format_Grayscale8);
    }
#endif
    QImage mask(const QImage &src,int cut,QImage &regions,const Settings &roomSettings,const QImage &raw) {
        auto small=src.scaled(256,256,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB888);
        QImage alpha(256,256,QImage::Format_Grayscale8);
        QImage head(alpha.size(),QImage::Format_Grayscale8);
        head.fill(0);
#ifdef PREVIEW_ONLY
        Q_UNUSED(src)
        Q_UNUSED(cut)
        alpha.fill(0);if(!regions.isNull()) regions.fill(regionColor(0));
#else
        // Keep the head tracker available for drawing and room calibration.
        // Plain Portrait or Landscape output only needs one model per frame.
        if(roomSettings.model==Segmenter::Classic || roomSettings.inspection>=1 ||
           !roomSettings.moving.empty() || !roomSettings.room.isNull())
            classify(small,cut,head,regions,alpha);
        if(roomSettings.model==Segmenter::Portrait) alpha=portraitMask(src,cut);
        if(roomSettings.model==Segmenter::Landscape) alpha=landscapeMask(src,cut);
#endif
        pose=tracker.locate(head,src.size());
        auto delta=refineRoom(alpha,raw,roomSettings,pose);
        matte.process(alpha,small,roomSettings);
        auto full=refineEdges(alpha,small,src,roomSettings.softness);
        roomSettings.moving.apply(full,pose,src,delta);
        return full;
    }

public:
    Pose currentPose() const {return pose;}
    QImage apply(QImage src,const Settings &s,QImage &inspection,QImage *drawing=nullptr) {
        if(cameraSession!=s.sessionId || s.mirror!=flipped){
            tracker.reset();cameraSession=s.sessionId;flipped=s.mirror;
        }
        pose={};
        QImage im=fit(src,s.size,s.zoom,s.x,s.y);
        if(im.isNull()) return {};
        if(s.mirror) im=im.mirrored(true,false);
        inspection={};
        QImage regions,alpha;
        if(!s.mode && !s.inspection){matte.reset();tracker.reset();}
        else {
            if(s.inspection==2) regions=QImage(256,256,QImage::Format_RGB32);
            alpha=mask(im,s.cut,regions,s,src);
            applyPaint(alpha,s.paint);
            if(drawing && (s.inspection==1 || s.inspection==3)) *drawing=im;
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
        if(s.inspection==3){
            inspection=im.copy();
            for(int y=0;y<im.height();++y){
                auto row=inspection.scanLine(y);
                auto a=alpha.constScanLine(y);
                for(int x=0;x<im.width();++x,row+=4){
                    int opacity=(255-a[x])*3/5;
                    const int tint[3]={114,47,210};
                    for(int c=0;c<3;c++) row[c]=uchar((row[c]*(255-opacity)+tint[c]*opacity)/255);
                }
            }
        }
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

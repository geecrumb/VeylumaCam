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
    bool mirror=false;
    QImage backdrop;
};

inline QImage fit(const QImage &src,QSize size,int zoom=100,int x=50,int y=50) {
    if(src.isNull()) return {};
    double k=std::min(double(src.width())/size.width(),double(src.height())/size.height())*100/zoom;
    QSize crop=size*k;
    return src.copy((src.width()-crop.width())*x/100,(src.height()-crop.height())*y/100,
                    crop.width(),crop.height()).scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_RGB32);
}

class Effects {
#ifndef PREVIEW_ONLY
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING,"VeylumaCam"};
    std::unique_ptr<Ort::Session> session;
#endif
    QImage mask(const QImage &src,int cut) {
        QImage alpha(256,256,QImage::Format_Grayscale8);
#ifdef PREVIEW_ONLY
        Q_UNUSED(src)
        Q_UNUSED(cut)
        alpha.fill(0);
#else
        if(!session) {
            QFile model(":/model.onnx");
            if(!model.open(QIODevice::ReadOnly)) throw std::runtime_error("Missing segmentation model");
            auto data=model.readAll();
            Ort::SessionOptions options;
            options.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount()/2,1,4));
            session=std::make_unique<Ort::Session>(env,data.constData(),size_t(data.size()),options);
        }
        auto small=src.scaled(256,256,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB888);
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
        float t=(cut-50)/50.f, center=.5f+.39f*t, width=.7f-.54f*std::abs(t);
        auto a=alpha.bits();
        for(int i=0;i<256*256;i++,p+=6) {
            float peak=*std::max_element(p,p+6), sum=0, prob[6];
            for(int j=0;j<6;j++) sum+=(prob[j]=std::exp(p[j]-peak));
            float fg=1-(prob[0]+std::max(0.f,t)*prob[5])/sum;
            a[i]=uchar(std::clamp((fg-center)/width+.5f,0.f,1.f)*255+.5f);
        }
#endif
        return alpha.scaled(src.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_Grayscale8);
    }

public:
    QImage apply(QImage src,const Settings &s) {
        QImage im=fit(src,s.size,s.zoom,s.x,s.y);
        if(im.isNull()) return {};
        if(s.mirror) im=im.mirrored(true,false);
        if(s.light || s.contrast!=100) {
            uchar lut[256];
            for(int i=0;i<256;i++) lut[i]=uchar(std::clamp((i-128)*s.contrast/100+128+s.light,0,255));
            for(int y=0;y<im.height();y++){
                auto row=im.scanLine(y);
                for(int x=0;x<im.width();x++,row+=4)
                    for(int c=0;c<3;c++) row[c]=lut[row[c]];
            }
        }
        if(!s.mode) return im;
        auto alpha=mask(im,s.cut);
        QImage bg;
        if(s.mode==2 && !s.backdrop.isNull()) bg=fit(s.backdrop,s.size);
        else {
            auto reduced=im.scaled(s.size/(1.+s.blur*.8),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
            bg=reduced.scaled(s.size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        }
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

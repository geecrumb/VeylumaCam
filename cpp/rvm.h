#pragma once
#include <QtGui>
#include <onnxruntime_cxx_api.h>
#include <array>
#include <cmath>
#include <algorithm>
#include <vector>

// The four tensors are per camera stream. Never share them between workers,
// profiles or crop geometries. Only the alpha channel is composited. This
// preserves the camera's own colors and all existing light controls.
class VideoMatte {
    std::vector<Ort::Value> history;
    std::vector<float> pixels;
    QSize resolution;
    float ratio=0;
public:
    void reset(){history.clear();}
    bool ready() const {return history.size()==5;}
    QImage predict(Ort::Session &session,const QImage &rgb,float scale){
        const int w=rgb.width(),h=rgb.height(),n=w*h;
        Q_ASSERT(rgb.format()==QImage::Format_RGB888);
        if(rgb.size()!=resolution || ratio!=scale) reset();
        resolution=rgb.size();ratio=scale;
        pixels.resize(3*n);
        for(int y=0;y<h;y++){
            const uchar *line=rgb.constScanLine(y);
            for(int x=0;x<w;x++){
                int i=y*w+x;
                pixels[i]=line[3*x]/255.f;
                pixels[i+n]=line[3*x+1]/255.f;
                pixels[i+n*2]=line[3*x+2]/255.f;
            }
        }
        auto memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
        const int64_t frameShape[]={1,3,h,w},zeroShape[]={1,1,1,1},ratioShape[]={1};
        float zeros[4]={};
        const char *names[]={"src","r1i","r2i","r3i","r4i","downsample_ratio"};
        const char *outputs[]={"pha","r1o","r2o","r3o","r4o"};
        std::vector<Ort::Value> inputs;
        inputs.reserve(6);
        inputs.push_back(Ort::Value::CreateTensor<float>(memory,pixels.data(),pixels.size(),frameShape,4));
        for(int k=0;k<4;++k){
            if(ready()) inputs.push_back(std::move(history[k+1]));
            else inputs.push_back(Ort::Value::CreateTensor<float>(memory,&zeros[k],1,zeroShape,4));
        }
        reset();
        inputs.push_back(Ort::Value::CreateTensor<float>(memory,&scale,1,ratioShape,1));
        auto results=session.Run(Ort::RunOptions{nullptr},names,inputs.data(),6,outputs,5);
        for(size_t k=0;k<results.size();++k){
            const auto info=results[k].GetTensorTypeAndShapeInfo();
            const auto shape=info.GetShape();
            if(info.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
               shape.size()!=4 || shape[0]!=1 || !info.GetElementCount() ||
               (!k && (shape[1]!=1 || shape[2]!=h || shape[3]!=w)))
                throw std::runtime_error("Invalid RVM output");
        }
        QImage alpha(rgb.size(),QImage::Format_Grayscale8);
        const float *pha=results[0].GetTensorData<float>();
        for(int y=0;y<h;y++){
            auto row=alpha.scanLine(y);
            for(int x=0;x<w;x++){
                float value=pha[y*w+x];
                if(!std::isfinite(value))throw std::runtime_error("Non-finite RVM alpha");
                row[x]=uchar(std::clamp(value,0.f,1.f)*255.f+.5f);
            }
        }
        history=std::move(results);
        return alpha;
    }
};

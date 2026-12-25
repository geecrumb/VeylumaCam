#pragma once
#include "effects.h"
#include <cstdio>

// --test-person runs this after creating a synthetic dark shirt over a
// public-domain test photograph. No camera, microphone or network is opened.
inline int checkProfiles(const QImage &sample){
    Settings s;s.mode=2;s.inspection=1;s.size=sample.size();
    s.backdrop=QImage(s.size,QImage::Format_RGB32);s.backdrop.fill(QColor(192,24,164));
    Effects e;QImage mask,raw;
    auto coverage=[](const QImage &img,QRect rect){
        qint64 sum=0;
        for(int y=rect.top();y<=rect.bottom();y++)
            for(int x=rect.left();x<=rect.right();x++)sum+=img.constScanLine(y)[x];
        return sum/(rect.width()*rect.height()*2.55);
    };
    for(auto model:{Segmenter::Portrait,Segmenter::Balanced,Segmenter::Rvm}){
        s.model=model;
        for(int i=0;i<5;i++)e.apply(sample.copy(),s,mask);
        double body=coverage(mask,{310,357,155,128}), wall=coverage(mask,{839,8,50,490});
        fprintf(stderr,"Black shirt. Engine %d, torso %.2f%%, wall %.2f%%\n",int(model),body,wall);
        if(body<78 || wall>5)return 50;
    }
    // A recurrent result must change with history, but a repeated input on
    // a timer tick must not count as another camera sample.
    s.stability=0;
    for(bool trim:{true,false}){
        s.trimFurniture=trim;
        ++s.sessionId;
        auto out=e.apply(sample,s,mask);auto initial=mask;
        if(e.apply(sample,s,mask)!=out || mask!=initial)return 51;
        for(int i=0;i<4;i++)e.apply(sample.copy(),s,mask);
        if(mask==initial)return 52;
        ++s.sessionId;e.apply(sample,s,mask);
        if(mask!=initial)return 53;
        s.model=Segmenter::Portrait;e.apply(sample,s,mask);
        s.model=Segmenter::Rvm;e.apply(sample,s,mask);
        if(mask!=initial)return 54;
        s.model=Segmenter::Balanced;e.apply(sample,s,mask);
        s.model=Segmenter::Rvm;e.apply(sample,s,mask);
        if(mask!=initial)return 64;
        s.mirror=true;e.apply(sample,s,mask);
        s.mirror=false;e.apply(sample,s,mask);
        if(mask!=initial)return 55;
        s.zoom=175;e.apply(sample,s,mask);
        s.zoom=100;e.apply(sample,s,mask);
        if(mask!=initial)return 56;
        QImage previous;
        for(int level=0;level<=100;level+=5){
            s.cut=level;e.apply(sample,s,mask);
            if(!previous.isNull()){
                auto a=mask.constBits(),b=previous.constBits();
                for(qsizetype i=0;i<mask.sizeInBytes();i++)if(a[i]>b[i]+1)return 57;
            }
            previous=mask;
        }
        s.cut=50;
        // The local comparison must never replace a program output.
        s.inspection=4;
        if(e.apply(sample,s,mask,&raw)!=out || !mask.isNull() || raw!=sample)return 58;
        s.inspection=1;s.stability=75;
        QImage empty(s.size,QImage::Format_RGB32);empty.fill(QColor(48,52,54));
        for(int i=0;i<8;i++)e.apply(empty.copy(),s,mask);
        auto remaining=coverage(mask,mask.rect());
        fprintf(stderr,"Empty scene with trim %d after eight frames %.2f%%\n",int(trim),remaining);
        if(remaining>1)return 59;
        s.stability=0;
    }
    fprintf(stderr,"All three modes, recurrent memory, cutout sweep, comparison and exit passed.\n");
    return 0;
}

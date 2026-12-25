#pragma once
#include "effects.h"

// Exercise the temporal filter independently of model versions and timing.
inline bool checkContours(){
    QImage rgb(96,60,QImage::Format_RGB888);
    QImage solid(rgb.size(),QImage::Format_Grayscale8);
    rgb.fill(QColor(21,24,27));solid.fill(255);
    QImage noisy=solid.copy();
    for(int y=15;y<45;y++)memset(noisy.scanLine(y)+48,0,8);
    for(auto model:{Segmenter::Rvm,Segmenter::Balanced}){
        Settings s;s.model=model;s.cut=29;s.stability=100;
        Matte m;
        QImage alpha=solid;
        m.process(alpha,rgb,s,1);
        // A mask spike with a small camera exposure change must not leave
        // a transparent strip. Repeated UI ticks cannot advance the filter.
        rgb.fill(QColor(25,28,31));
        alpha=noisy;m.process(alpha,rgb,s,2);
        if(alpha.constScanLine(20)[50]<240)return false;
        QImage reference=alpha;
        for(int i=0;i<30;i++){
            alpha=noisy;m.process(alpha,rgb,s,2);
            if(alpha!=reference)return false;
        }
        // Real motion or a fresh camera must take effect at once.
        QImage moving=rgb.copy();
        for(int y=15;y<45;y++)memset(moving.scanLine(y)+48*3,194,8*3);
        alpha=noisy;m.process(alpha,moving,s,3);
        if(alpha.constScanLine(20)[50]>10)return false;
        ++s.sessionId;alpha=solid;m.process(alpha,moving,s,4);
        if(alpha!=solid)return false;
        s.cut=50;alpha=noisy;m.process(alpha,moving,s,4);
        if(alpha!=noisy)return false;
        s.stability=0;alpha=solid;m.process(alpha,moving,s,5);
        if(alpha!=solid)return false;
        // A persistent correction to a still scene must eventually win.
        s.stability=100;alpha=solid;m.process(alpha,rgb,s,6);
        for(int i=7;i<=90;i++){alpha=noisy;m.process(alpha,rgb,s,i);}
        if(alpha.constScanLine(20)[50]>12)return false;
    }
    return true;
}

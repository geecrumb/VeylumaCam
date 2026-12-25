#pragma once
#include <QtGui>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Stabilize the final camera-space matte *after* the independent furniture
// and empty-room decisions. Keep continuous probabilities for fine detail.
// The background, preview and manual strokes are never used as motion input.
class ContourHistory {
    QImage guide,observed,average,result;
    qint64 key=0;
    int setting=-1;

    static int light(const uchar *rgb){return (rgb[0]+2*rgb[1]+rgb[2]+2)>>2;}
    static int exposureChange(const QImage &rgb,const QImage &old){
        std::array<int,33> histogram{};
        int n=0;
        for(int y=1;y<rgb.height();y+=5){
            auto a=rgb.constScanLine(y),b=old.constScanLine(y);
            for(int x=1;x<rgb.width();x+=5){
                int d=light(a+3*x)-light(b+3*x);
                ++histogram[std::clamp(d+16,0,32)];++n;
            }
        }
        int count=0;
        for(int k=0;k<33;++k) if((count+=histogram[k])>n/2)return k-16;
        return 0;
    }
    // During a lean, dim fabric often moves without enough local contrast.
    // Let it follow immediately if most of the silhouette also translates.
    bool translating(const QImage &alpha) const {
        const int w=alpha.width();
        int left=0,right=0,total=0;
        for(int y=1;y<alpha.height();y+=4){
            auto a=alpha.constScanLine(y),b=observed.constScanLine(y);
            int sizeA=0,sizeB=0,posA=0,posB=0;
            for(int x=0;x<w;x++){
                sizeA+=a[x];posA+=x*a[x];
                sizeB+=b[x];posB+=x*b[x];
            }
            int mass=std::min(sizeA,sizeB);
            if(mass<8*w)continue;
            double offset=double(posA)/sizeA-double(posB)/sizeB;
            total+=mass;
            if(offset>w*.001)right+=mass;
            if(offset<-w*.001)left+=mass;
        }
        return std::max(left,right)*100>total*65;
    }
    // A block needs evidence in the camera pixels, not just a different
    // prediction. Cover both sides of a moving edge, including dark fabric.
    QImage motion(const QImage &rgb,const QImage &next) const {
        const int w=rgb.width(),h=rgb.height(),step=std::max(3,w/64);
        const int cols=(w+step-1)/step,rows=(h+step-1)/step;
        QImage cells(cols,rows,QImage::Format_Grayscale8);
        int exposure=exposureChange(rgb,guide);
        // Preserve independent motion for the face and shoulders. The
        // rolling totals measure how much of each horizontal band moved.
        struct Band{int changed=0,active=0,moved=0;};
        std::vector<Band> prefix(rows+1);
        for(int j=0;j<rows;j++){
            auto &totals=prefix[j+1];
            totals=prefix[j];
            auto line=cells.scanLine(j);
            for(int i=0;i<cols;i++){
                int x0=i*step,y0=j*step,x1=std::min(w,x0+step),y1=std::min(h,y0+step);
                int energy=0;
                for(int y=y0;y<y1;++y){
                    auto src=rgb.constScanLine(y),old=guide.constScanLine(y);
                    auto a=next.constScanLine(y),b=observed.constScanLine(y);
                    for(int x=x0;x<x1;++x){
                        int d=std::abs(light(src+3*x)-light(old+3*x)-exposure);
                        if(d<5){
                            // Allow isoluminant color changes to signal motion.
                            int maxDelta=0;
                            for(int c=0;c<3;c++)
                                maxDelta=std::max(maxDelta,std::abs(src[3*x+c]-old[3*x+c]-exposure));
                            d=std::max(d,maxDelta-3);
                        }
                        energy+=std::clamp(d-3,0,36);
                        totals.changed+=std::abs(a[x]-b[x]);
                        totals.active+=std::max(a[x],b[x]);
                    }
                }
                int mean16=16*energy/((x1-x0)*(y1-y0));
                line[i]=uchar(std::clamp((mean16-21)*5,0,255));
                totals.moved+=line[i]>80;
            }
        }
        // Large displacements must release even low-contrast areas. Sudden
        // changes to the whole subject also clear a stale silhouette on exit.
        const int area=w*h;
        const auto all=prefix.back();
        int change=all.changed/std::max(1,all.active/1000);
        int fraction=all.moved*1000/(cols*rows);
        if((change>450 && (fraction>10 || all.active<area*3)) ||
           (change>65 && fraction>25) ||
           (change>8 && fraction>4 && translating(next)))return {};
        QImage field(cells.size(),cells.format());
        for(int j=0;j<rows;++j){
            auto out=field.scanLine(j);
            int lo=std::max(0,j-3),hi=std::min(rows,j+4);
            auto lower=prefix[lo],upper=prefix[hi];
            int shift=(upper.changed-lower.changed)/std::max(1,(upper.active-lower.active)/1000);
            int evidence=(upper.moved-lower.moved)*1000/(cols*(hi-lo));
            int release=std::clamp(std::min((evidence-3)*20,(shift-5)*15),0,255);
            for(int i=0;i<cols;++i){
                int v=release;
                for(int y=std::max(j-1,0);y<=std::min(j+1,rows-1);++y){
                    auto a=cells.constScanLine(y);
                    v=std::max({v,int(a[std::max(0,i-1)]),int(a[i]),int(a[std::min(i+1,cols-1)])});
                }
                out[i]=uchar(v);
            }
        }
        return field.scaled(rgb.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_Grayscale8);
    }
public:
    void reset(){guide={};observed={};average={};result={};key=0;setting=-1;}
    void apply(QImage &alpha,const QImage &rgb,int stability,qint64 frame){
        if(!stability){reset();return;}
        if(frame && frame==key && stability==setting && !result.isNull()){
            alpha=result;return;
        }
        key=frame;setting=stability;
        QImage field;
        if(!guide.isNull() && rgb.size()==guide.size())field=motion(rgb,alpha);
        if(field.isNull()){
            result=average=observed=alpha;guide=rgb;return;
        }
        // Limit a solitary model jump. Persistent corrections still converge.
        // Never feed the sharpened display edge or the painted image back.
        const int hold=stability*(200-stability)*245/10000;
        QImage filtered(alpha.size(),alpha.format()),display(alpha.size(),alpha.format());
        for(int y=0;y<alpha.height();++y){
            auto a=alpha.constScanLine(y),last=observed.constScanLine(y),old=average.constScanLine(y);
            auto moving=field.constScanLine(y);
            auto avg=filtered.scanLine(y),out=display.scanLine(y);
            for(int x=0;x<alpha.width();++x){
                int weight=(hold*(255-moving[x])+127)/255;
                int value=a[x];
                if(weight && old[x]!=value){
                    int diff=value-old[x];
                    if(std::abs(diff)>64 && std::abs(value-last[x])>64)
                        weight+=((255-weight)*weight)/256;
                    value=(value*(256-weight)+old[x]*weight+128)>>8;
                }
                avg[x]=uchar(value);
                int sharp=(value-128)*weight/768;
                out[x]=uchar(std::clamp(value+sharp,0,255));
            }
        }
        guide=rgb;observed=alpha;average=filtered;result=alpha=display;
    }
};

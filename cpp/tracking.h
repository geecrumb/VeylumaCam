#pragma once
#include <QtGui>
#include <algorithm>
#include <cmath>

// All positions in the editor are in output pixels. Strokes live in a
// coordinate system measured in head widths below the chin.
struct Pose {
    QPointF chin;
    double width=0;
    quint64 track=0;
    bool valid() const { return width>0 && track; }
    QPointF local(QPointF p) const { return (p-chin)/width; }
    QPointF screen(QPointF p) const { return chin+p*width; }
};

class PersonTracker {
    Pose previous;
    quint64 next=0;
    int missing=0;
public:
    void reset(){previous={};missing=0;}
    // Require a coherent hair/face component with face evidence. A second
    // plausible head makes assignment ambiguous. Never reuse a stale pose.
    Pose locate(QImage head,QSize size){
        auto lost=[this](){
            if(++missing>4) reset();
            return Pose{};
        };
        int w=head.width(),h=head.height();
        if(w<2 || h<2) return lost();
        std::vector<int> todo;
        auto map=head.bits();
        const int stride=int(head.bytesPerLine());
        QRect best;
        int area=0,second=0;
        for(int y=0;y<h;++y) for(int x=0;x<w;++x){
            int offset=y*stride+x;
            if(!map[offset]) continue;
            todo.clear();todo.push_back(offset);
            int faces=map[offset]==2;
            map[offset]=0;
            int left=x,right=x,top=y,bottom=y;
            for(size_t i=0;i<todo.size();++i){
                int pos=todo[i],px=pos%stride,py=pos/stride;
                left=std::min(left,px);right=std::max(right,px);
                bottom=std::max(bottom,py);
                auto add=[&](int k){
                    if(!map[k]) return;
                    faces+=map[k]==2;map[k]=0;todo.push_back(k);
                };
                if(px) add(pos-1);
                if(px+1<w) add(pos+1);
                if(py) add(pos-stride);
                if(py+1<h) add(pos+stride);
            }
            int n=int(todo.size());
            if(n<100 || faces<40 || right-left<6 || bottom-top<6) continue;
            if(n>area){
                second=area;area=n;
                best=QRect(QPoint(left,top),QPoint(right,bottom));
            } else second=std::max(second,n);
        }
        if(!area || second>area/5) return lost();
        const double sx=double(size.width())/w,sy=double(size.height())/h;
        double span=best.width()*sx;
        QPointF chin((best.left()+best.width()*.5)*sx,(best.bottom()+1)*sy);
        if(previous.valid()){
            double d=QLineF(chin,previous.chin).length()/previous.width;
            if(d>1.25 || span<previous.width*.55 || span>previous.width*1.65) reset();
            else {
                double gain=std::clamp(d*4,.28,1.);
                chin=previous.chin+(chin-previous.chin)*gain;
                span=.8*previous.width+.2*span;
            }
        }
        missing=0;
        previous={chin,span,previous.valid()?previous.track:++next};
        return previous;
    }
};

struct BodyPaint {
    // Red channel stores Keep (255) / Remove (0), neutral = 128.
    QImage marks,colors;
    quint64 track=0;
    static constexpr int unit=128;
    static QPointF canvas(QPointF p){return (p+QPointF(2,1))*unit;}
    bool empty() const {return marks.isNull();}
    void draw(const Pose &pose,const QImage &raw,QPointF from,QPointF to,int diameter,int value){
        if(!pose.valid() || raw.isNull()) return;
        if(empty()){
            marks=QImage(4*unit,6*unit,QImage::Format_Grayscale8);marks.fill(128);
            colors=QImage(marks.size(),QImage::Format_RGB32);colors.fill(Qt::black);
        }
        track=pose.track;
        auto a=canvas(from),b=canvas(to);
        double radius=std::clamp(.5*diameter*unit/pose.width,1.,double(unit));
        QPainter brush(&marks);
        brush.setPen(QPen(QColor(value,value,value),radius*2,Qt::SolidLine,Qt::RoundCap));
        if(a==b) brush.drawPoint(b);else brush.drawLine(a,b);
        brush.end();
        if(value!=255) return;
        QPainter sample(&colors);
        QPainterPath line;line.moveTo(a);line.lineTo(b);
        QPainterPathStroker border;border.setWidth(radius*2+2);border.setCapStyle(Qt::RoundCap);
        auto clip=border.createStroke(line);
        clip.setFillRule(Qt::WindingFill);
        clip.addEllipse(b,radius+1,radius+1);
        sample.setClipPath(clip);
        sample.translate(canvas(pose.local(QPointF())));
        sample.scale(unit/pose.width,unit/pose.width);
        sample.drawImage(0,0,raw);
    }
    void apply(QImage &alpha,const Pose &pose,const QImage &raw,const QImage &delta) const {
        if(empty() || !pose.valid() || pose.track!=track) return;
        auto start=pose.screen({-2,-1});
        double scale=unit/pose.width;
        QRect box=QRectF(start,QSizeF(4*pose.width,6*pose.width)).toAlignedRect() & alpha.rect();
        for(int y=box.top();y<=box.bottom();++y){
            int v=int((y-start.y())*scale);
            if(v<0 || v>=marks.height()) continue;
            auto line=marks.constScanLine(v);
            auto ref=reinterpret_cast<const QRgb*>(colors.constScanLine(v));
            auto now=reinterpret_cast<const QRgb*>(raw.constScanLine(y));
            auto out=alpha.scanLine(y);
            auto diff=delta.isNull()?nullptr:delta.constScanLine(y*delta.height()/alpha.height());
            for(int x=box.left();x<=box.right();++x){
                int u=int((x-start.x())*scale);
                if(u<0 || u>=marks.width() || line[u]==128) continue;
                if(!line[u]){out[x]=0;continue;}
                // Reject areas that now show the learned room or a different garment.
                if(diff && diff[x*delta.width()/alpha.width()]<9) continue;
                QRgb a=ref[u],b=now[x];
                int distance=std::abs(qRed(a)-qRed(b))+std::abs(qGreen(a)-qGreen(b))+std::abs(qBlue(a)-qBlue(b));
                if(distance<135) out[x]=255;
            }
        }
    }
};

#include "effects.h"

#include <cstdio>
static double score(const QImage &a,QRect rect={}){
 if(rect.isNull())rect=a.rect();
 qint64 sum=0;
 for(int y=rect.top();y<=rect.bottom();y++)for(int x=rect.left();x<=rect.right();x++)sum+=a.constScanLine(y)[x];
 return sum/(rect.width()*rect.height()*2.55);
}
int main(int argc,char **argv){
 QCoreApplication app(argc,argv);
 Effects fx; Settings s;s.mode=2;s.stability=75;s.softness=45;s.size={1280,720};
 s.backdrop=QImage(s.size,QImage::Format_RGB32);s.backdrop.fill(Qt::black);
 QImage mask;
 QImage room("assets/rooms.webp");QImage person("tests/subject.webp");
 if(person.isNull()||room.isNull())return 2;
 auto fixture=[&](int i,bool visible){
   QImage img(s.size,QImage::Format_RGB32);
   QPainter draw(&img);
   draw.drawImage(img.rect(),room,QRect(i%2*836+2,i/2*470+2,832,467));
   if(visible)draw.drawImage(QRect(284,30,712,712),person);
   draw.fillRect(img.rect(),QColor(0,0,0,visible?211:143));
   return img;
 };
 const char *profiles[]={"Performance","Balanced","Quality (no trim)","Quality"};
 for(int trial=0;trial<4;trial++){
  s.sessionId++;
  s.model=trial<1?Segmenter::Portrait:trial<2?Segmenter::Balanced:Segmenter::Rvm;s.trimFurniture=trial!=2;
  s.inspection=0;
  auto im=fixture(2,true);fx.apply(im.copy(),s,mask);
  QElapsedTimer timer;timer.start();
  for(int j=0;j<50;j++)fx.apply(im.copy(),s,mask);
  printf("%s: %.1f ms at 720p. ",profiles[trial],timer.elapsed()/50.);
  s.inspection=1;
  double tp=0,fp=0,fn=0,total=0,totalMAE=0;
  for(int k=0;k<72;k++){
   QImage gt(s.size,QImage::Format_ARGB32_Premultiplied);
   gt.fill(Qt::transparent);
   int pos=k<6?284:284+int(145*sin((k-6)*.23)),height=k<6?30:30+int(40*sin((k-6)*.31));
   {QPainter draw(&gt);draw.drawImage(QRect(pos,height,712,712),person);}
   QImage img(s.size,QImage::Format_RGB32);
   {QPainter p(&img);int i=k/18;p.drawImage(img.rect(),room,QRect(i%2*836+2,i/2*470+2,832,467));p.drawImage(0,0,gt);p.fillRect(img.rect(),QColor(0,0,0,195));}
   fx.apply(img,s,mask);
   for(int y=0;y<720;y+=2)for(int x=0;x<1280;x+=2){
    int g=qAlpha(gt.pixel(x,y)); int v=mask.constScanLine(y)[x];
    if(g>127){if(v>127)tp++;else fn++;}else if(v>127)fp++;
    total++;totalMAE+=abs(g-v);
   }
  }
  printf("IoU %.3f%% FP %.3f%% FN %.3f%% MAE %.3f%%. Leave ",100*tp/(tp+fn+fp),100*fp/total,100*fn/total,100*totalMAE/(255*total));
  for(int i=0;i<5;i++){fx.apply(fixture(1,false),s,mask);printf("%.2f ",score(mask));}
  puts("");fflush(stdout);
 }
 return 0;
}

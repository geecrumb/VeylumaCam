#pragma once
#include <QtWidgets>

namespace StudioUi {
inline QIcon icon(QString name,QColor color){
    QPixmap pix(48,48);pix.fill(Qt::transparent);
    QPainter p(&pix);p.scale(2,2);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color,1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if(name=="Vey"){
        for(double y:{6.,12.,18.}){
            QPainterPath path({2.,y});path.cubicTo(9,y-9,15,y+9,22,y);p.drawPath(path);
        }
    }else if(name=="Luma"){
        p.drawEllipse(QPointF(12,12),5.,5.);
        p.translate(12,12);
        for(int i=0;i<8;i++){p.drawLine(8,0,10,0);p.rotate(45);}
    }else if(name=="Cam"){
        p.drawRoundedRect(QRectF(2,5,13,14),3,3);
        p.drawPolyline(QPolygonF{{15,10},{22,6},{22,18},{15,14}});
    }else if(name=="Output"){
        p.drawRoundedRect(QRectF(2,5,20,14),2,2);
        p.drawPolygon(QPolygonF{{10,9},{15,12},{10,15}});
    }else if(name=="Mask"){
        p.drawEllipse(QPointF(12,12),8.5,8.5);
        p.setBrush(color);p.drawPie(QRectF(3.5,3.5,17,17),90*16,180*16);
    }else if(name=="Paint"){
        p.drawPolyline(QPolygonF{{3,21},{5,15},{17,3},{21,7},{9,19},{3,21}});
        p.drawLine(14,6,18,10);
    }else if(name=="Compare"){
        p.drawLine(12,2,12,22);
        p.drawPolyline(QPolygonF{{8,5},{3,5},{3,19},{8,19}});
        p.drawPolyline(QPolygonF{{16,5},{21,5},{21,19},{16,19}});
    }else if(name=="Snapshot"){
        p.drawPolygon(QPolygonF{{2,7},{7,7},{9,4},{15,4},{17,7},{22,7},{22,20},{2,20}});
        p.drawEllipse(QPointF(12,13),4.,4.);
    }else if(name=="Power"){
        p.drawArc(QRectF(3,3,18,18),122*16,296*16);p.drawLine(12,2,12,11);
    }else{
        p.drawEllipse(QPointF(12,7),4.,4.);
        p.drawArc(QRectF(4,14,16,14),0,180*16);
    }
    return QIcon(pix);
}
inline const char *style=R"(
QWidget{background:transparent;color:#e8ecf3;font:13px 'Inter','Segoe UI',sans-serif}
QWidget#studio{background:#0d1016}
QFrame#card,QFrame#rail{background:#171c25;border:1px solid #2a3240;border-radius:16px}
#rail QWidget#page{background:#171c25}
#rail QScrollArea{border:0}
QLabel#sub{color:#9ba9bd;font-size:12px}
QLabel#metric{color:#97a9c1;font-size:11px;font-weight:600}
QLabel#cpuValue,QLabel#ramValue{color:#bdeadd;font-size:12px;font-weight:600}
QLabel#subtitle{color:#aab8ca;font-size:13px}
QLabel#section{font-size:16px;font-weight:650}
QLabel#level{color:#7ce6ce;background:#1a3534;border-radius:5px;font-weight:600;padding:3px}
QLabel#name{font-size:22px;font-weight:bold}
QLabel#appVersion{font-weight:600;color:#a9b8cb;background:#171d27;border:1px solid #303744;border-radius:6px;padding:4px 8px;font-size:11px}
QPushButton,QComboBox,QSpinBox{padding:8px 11px;background:#202733;border:1px solid #323b4b;border-radius:8px;min-height:17px}
QComboBox,QSpinBox{padding-right:22px}
QComboBox QAbstractItemView{background:#1b2230;border:1px solid #333c4b;selection-background-color:#294c49}
QListView::item{padding:6px}
QPushButton:hover,QComboBox:hover{background:#2b3444;border-color:#48566a}
QPushButton:checked{background:#203b3a;color:#83ebd4;border-color:#2b514d}
QPushButton#primary{background:#7de6cc;border-color:#7de6cc;color:#0c2222;font-weight:bold;padding:10px 18px}
QPushButton#primary:hover{background:#abf6e3}
QPushButton#primary:checked{color:#85ecd7;background:#1d3938;border-color:#447570}
QPushButton#record{background:#26232c;border-color:#44333e;color:#ffc2cb}
QPushButton#record:checked{background:#4a2732}
QPushButton#choice{font-weight:600;padding:7px 4px;border-radius:7px;font-size:12px;color:#a4b0c1;border:1px solid transparent;background:transparent}
QPushButton#choice:hover{color:white;background:#202735}
QPushButton#choice:checked{color:#87edd9;background:#213e3c;border-color:#2f514d}
QPushButton#nav{font-weight:600;padding:10px 3px;border-radius:9px;color:#a3afbf;border:1px solid transparent;background:transparent}
QPushButton#nav:hover,QPushButton#nav:checked{color:#f2f6fb;border-color:#323b4a;background:#202632}
QPushButton#tile{padding:2px;border-radius:9px;border:2px solid transparent;background:#10141c}
QPushButton#tile:checked{border-color:#7be6c6}
QPushButton#tile:hover{border-color:#596a81}
QPushButton#tile:checked:hover{border-color:#aef7e8}
QFrame#strip{background:#0e1219;border-radius:10px;border:1px solid #252c39}
QFrame#rule{background:#29303c}
QPushButton:focus,QComboBox:focus,QSpinBox:focus{border-color:#74b9ab}
QPushButton:disabled,QComboBox:disabled,QSpinBox:disabled,QCheckBox:disabled,QLabel:disabled{color:#758196}
QPushButton#primary:disabled{color:#728f8e;background:#203536;border-color:#2a4141}
QSlider{min-height:18px}
QSlider::groove:horizontal{height:4px;background:#364051;border-radius:2px}
QSlider::sub-page:horizontal{background:#76e5cb;border-radius:2px}
QSlider::handle:horizontal{width:14px;margin:-5px 0;border-radius:7px;background:#7de6cc}
QSlider::handle:horizontal:hover{background:#b6fbea}
QSlider::handle:horizontal:disabled,QSlider::sub-page:horizontal:disabled{background:#4a576b}
QCheckBox{spacing:8px}
QCheckBox::indicator{height:14px;width:14px;border:1px solid #47556c;border-radius:4px;background:#121721}
QCheckBox::indicator:checked{border:3px solid #28504c;background:#7de6cc;width:10px;height:10px}
QScrollBar:vertical{background:transparent;width:6px;border:0}
QScrollBar::handle:vertical{background:#475568;min-height:40px;border-radius:3px}
QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0}
QToolTip{background:#212837;color:white;border:1px solid #465368;padding:5px}
QMessageBox,QDialog,QMenu{background:#171c25}
)";
inline QFrame *card(QString id="card"){
    auto box=new QFrame;box->setObjectName(id);return box;
}
inline QLabel *label(const QString &text,QString id="sub"){
    auto value=new QLabel(text);value->setObjectName(id);return value;
}
inline void section(QVBoxLayout *box,QString text){
    auto divider=card("rule");divider->setFixedHeight(1);
    box->addSpacing(4);box->addWidget(divider);box->addSpacing(3);
    box->addWidget(label(text,"section"));
}
inline QFrame *selector(QComboBox *source,const QStringList &names,bool withIcons=false){
    auto bar=card("strip");
    auto row=new QHBoxLayout(bar);row->setContentsMargins(3,3,3,3);row->setSpacing(2);
    auto group=new QButtonGroup(bar);
    source->setParent(bar);source->hide();
    for(int i=0;i<names.size();i++){
        auto button=new QPushButton(names[i]);
        button->setObjectName("choice");button->setCheckable(true);button->setChecked(source->currentIndex()==i);
        if(withIcons)button->setIcon(icon(names[i],"#a4b6c8"));
        if(!withIcons)button->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        row->addWidget(button,1);group->addButton(button,i);
    }
    QObject::connect(group,&QButtonGroup::idClicked,source,&QComboBox::setCurrentIndex);
    QObject::connect(source,&QComboBox::currentIndexChanged,bar,[group](int i){
        if(group->button(i))group->button(i)->setChecked(true);
    });
    return bar;
}
}

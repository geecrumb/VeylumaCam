// Take actual window captures from a caller-supplied sample, without
// starting a physical camera or sending the image to a virtual device.
#define VEYLUMA_SCREENSHOTS
#define main veylumaMain
#include "../cpp/main.cpp"
#undef main
int main(int argc,char **argv){
    QApplication app(argc,argv);
    app.setApplicationVersion(QStringLiteral(VEYLUMACAM_VERSION));
    if(argc!=3)return 1;
    const QImage input(QString::fromLocal8Bit(argv[1]));
    QDir out(QString::fromLocal8Bit(argv[2]));
    if(input.isNull() || !out.exists())return 2;
    Studio studio;
    studio.resize(1300,800);studio.show();
    auto click=[&](QString text){
        for(auto b:studio.findChildren<QPushButton*>()){
            if(b->isVisible() && (b->text()==text || b->accessibleName()==text)){
                b->click();return;
            }
        }
        qFatal("Missing control %s",qPrintable(text));
    };
    auto save=[&](QString name){
        if(!studio.grab().save(out.filePath(name+".webp"),"WEBP",94))qFatal("Could not save screenshot");
    };
    QTimer::singleShot(50,&app,[&]{
        studio.sampleImage(input);
        click("Media");click("Quality");click("Mountain lake");
    });
    QTimer::singleShot(2400,&app,[&]{
        save("studio");click("Studio");click("Compare");click("Luma");
    });
    QTimer::singleShot(3800,&app,[&]{
        save("compare");click("Body");click("Cam");
    });
    QTimer::singleShot(5200,&app,[&]{
        save("body");click("Vey");click("Blur");click("Paint");
    });
    QTimer::singleShot(6550,&app,[&]{
        save("paint");studio.close();app.quit();
    });
    return app.exec();
}

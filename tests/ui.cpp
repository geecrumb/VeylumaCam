#define main veylumaMain
#include "../cpp/main.cpp"
#undef main
int main(int argc,char **argv){
 QApplication a(argc,argv);a.setApplicationVersion(QStringLiteral(VEYLUMACAM_VERSION));
 Studio studio;studio.show();
 auto click=[&](QString text){
  for(auto b:studio.findChildren<QPushButton*>())if(b->text()==text && b->isVisible()){
   if(!b->isEnabled())qFatal("Disabled: %s",qPrintable(text));
   b->click();return;
  }
  qFatal("Button missing %s",qPrintable(text));
 };
 auto check=[&](bool ok){if(!ok)qFatal("UI assertion failed");};
 QTimer::singleShot(100,&a,[&]{studio.resize(985,635);
    studio.demo();click("Media");click("Quality");click("Mask");});
 QTimer::singleShot(630,&a,[&]{
    check(studio.findChild<QComboBox*>("profile")->currentIndex()==2);
    check(studio.findChild<QComboBox*>("inspection")->currentIndex()==1);
    check(studio.findChild<QCheckBox*>("trim")->isVisible());
    click("Paint");
 });
 QTimer::singleShot(1000,&a,[&]{
    click("Balanced");click("Compare");
    check(!studio.findChild<QCheckBox*>("trim")->isVisible());click("Cam");});
 QTimer::singleShot(1550,&a,[&]{
    auto cpu=studio.findChild<QLabel*>("cpuValue"),ram=studio.findChild<QLabel*>("ramValue");
    check(cpu && ram && cpu->isVisible() && ram->isVisible());
    check(cpu->text().endsWith("%") && ram->text().endsWith(" MiB"));
    check(studio.width()<=1000);
    click("Luma");click("Reset all");click("Vey");
    check(studio.findChild<QComboBox*>("profile")->currentIndex()==0);
    check(studio.findChild<QComboBox*>("inspection")->currentIndex()==0);
    click("Blur");click("Quality");click("Body");});
 QTimer::singleShot(1940,&a,[&]{
    click("Output");click("Performance");click("Stop");
    studio.findChild<QLabel*>("cpuValue")->clear();
    studio.findChild<QLabel*>("ramValue")->clear();
 });
 QTimer::singleShot(3350,&a,[&]{
    check(studio.findChild<QLabel*>("cpuValue")->text().endsWith("%"));
    check(studio.findChild<QLabel*>("ramValue")->text().endsWith(" MiB"));
    studio.close();a.quit();});
 return a.exec();
}

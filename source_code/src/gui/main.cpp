// Pardus PowerTracker - Qt6 arayuzu (power-tracker-gui)
//
// Bu dosya simdilik yalnizca bos bir pencere acan baslangic iskeletidir.
// D-Bus baglantisi ve grafikler 3. asamada (Qt arayuzu) eklenecek.

#include <QApplication>
#include <QLabel>
#include <QMainWindow>

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  QApplication::setApplicationName("Pardus PowerTracker");

  QMainWindow window;
  window.setWindowTitle("Pardus PowerTracker");
  window.resize(800, 500);

  auto* label = new QLabel("Pardus PowerTracker arayuzu hazirlaniyor...");
  label->setAlignment(Qt::AlignCenter);
  window.setCentralWidget(label);

  window.show();
  return QApplication::exec();
}

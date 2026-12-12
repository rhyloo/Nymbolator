#include "window.hpp"
#include <QAction>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QMimeData>
#include <QStatusBar>
#include <QtTest>
#include <fstream>

namespace {
QString tmpProject(QTemporaryDir& d, std::initializer_list<std::pair<const char*, const char*>> files) {
  for (const auto& [n, t] : files) std::ofstream(d.filePath(QString::fromUtf8(n)).toStdString()) << t;
  return d.path();
}
QLabel* warnings(MainWindow& w) {
  for (auto* l : w.statusBar()->findChildren<QLabel*>())
    if (l->text().endsWith(QStringLiteral("avisos"))) return l;
  return nullptr;
}
struct Dnd : MainWindow {
  using MainWindow::dragEnterEvent;
  using MainWindow::dropEvent;
};
bool accepts(Dnd& w, const QList<QUrl>& urls, bool drop = false) {
  QMimeData m;
  m.setUrls(urls);
  if (drop) {
    QDropEvent e(QPointF(5, 5), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
    e.setAccepted(false);
    w.dropEvent(&e);
    return e.isAccepted();
  }
  QDragEnterEvent e(QPoint(5, 5), Qt::CopyAction, &m, Qt::LeftButton, Qt::NoModifier);
  e.setAccepted(false);
  w.dragEnterEvent(&e);
  return e.isAccepted();
}
}

class TWindow : public QObject {
  Q_OBJECT
private slots:
  void loadFixture() {
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    w.load(QStringLiteral(VV_FIXTURE));
    QCOMPARE(w.level().blocks.size(), std::size_t(9));
    QVERIFY(!w.view()->geometry().boxes.empty());
    QVERIFY(w.statusBar()->currentMessage().endsWith(QStringLiteral("(+2 más)")));
    QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("duplicada")));
    QLabel* l = warnings(w);
    QVERIFY(l && l->isVisible());
    QCOMPARE(l->text(), QStringLiteral("3 avisos"));
    QCOMPARE(l->toolTip().count(QLatin1Char('\n')), 2);
    QTemporaryDir d;
    tmpProject(d, {{"one.vhd", "entity one is port (a : in bit); end; architecture r of one is begin u : entity work.one port map (z => a); end;"}});
    w.load(d.filePath(QStringLiteral("one.vhd")));
    QCOMPARE(w.level().blocks.size(), std::size_t(0));
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("one.vhd:1: instanciación cíclica de one"));
    w.load(d.filePath(QStringLiteral("one.vhd")));
    QTemporaryDir ok;
    tmpProject(ok, {{"x.vhd", "entity x is port (a : in bit); end;"}});
    w.load(ok.path());
    QVERIFY(w.statusBar()->currentMessage().isEmpty());
    QVERIFY(!l->isVisible());
    QTemporaryDir empty;
    w.load(empty.path());
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("no hay ficheros VHDL"));
    QVERIFY(w.view()->geometry().boxes.empty());
  }
  void levelWarnings() {
    MainWindow w;
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity l is port (a : in bit); end; architecture r of l is begin end;\n"
                                    "entity t is port (a : in bit); end; architecture r of t is begin u : entity work.l port map (q => a); end;"}}));
    QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("asociación sin puerto q")));
    w.setTop(w.design().find("t"));
    QCOMPARE(warnings(w)->text(), QStringLiteral("1 avisos"));
  }
  void tie() {
    MainWindow w;
    w.show();
    QTemporaryDir d;
    const QString path = tmpProject(d, {{"a.vhd", "entity b is port (a : in bit); end; entity a is port (a : in bit); end;"}});
    w.load(path);
    auto* dlg = w.findChild<QInputDialog*>();
    QVERIFY(dlg && dlg->isVisible());
    QVERIFY(w.view()->geometry().ports.empty());
    Q_EMIT dlg->textValueSelected(QStringLiteral("b"));
    QCOMPARE(w.level().ent, w.design().find("b"));
    QCOMPARE(w.level().ports.size(), std::size_t(1));
    dlg->reject();
    QTRY_VERIFY(w.findChild<QInputDialog*>() == nullptr);
    w.load(path);
    w.findChild<QInputDialog*>()->reject();
    QCOMPARE(w.level().ent, -1);
    QVERIFY(w.view()->geometry().ports.empty());
  }
  void dialogs() {
    MainWindow w;
    w.show();
    w.findChild<QAction*>(QStringLiteral("openFolder"))->trigger();
    auto* fd = w.findChild<QFileDialog*>();
    QVERIFY(fd && fd->fileMode() == QFileDialog::Directory);
    Q_EMIT fd->fileSelected(QStringLiteral(VV_FIXTURE));
    QCOMPARE(w.level().blocks.size(), std::size_t(9));
    fd->reject();
    QTRY_VERIFY(w.findChild<QFileDialog*>() == nullptr);
    w.findChild<QAction*>(QStringLiteral("openFile"))->trigger();
    fd = w.findChild<QFileDialog*>();
    QVERIFY(fd && fd->fileMode() == QFileDialog::ExistingFile);
    QCOMPARE(fd->nameFilters().front(), QStringLiteral("VHDL (*.vhd *.vhdl)"));
    Q_EMIT fd->fileSelected(QStringLiteral(VV_FIXTURE "/rtl/sseg/sseg_controller.vhd"));
    QCOMPARE(w.level().blocks.size(), std::size_t(3));
    fd->reject();
    const QTransform t = w.view()->view();
    QWheelEvent up(QPointF(50, 50), QPointF(50, 50), {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(w.view(), &up);
    QVERIFY(w.view()->view() != t);
    w.findChild<QAction*>(QStringLiteral("fit"))->trigger();
    QCOMPARE(w.view()->view(), t);
  }
  void dragAndDrop() {
    Dnd w;
    QTemporaryDir d;
    tmpProject(d, {{"a.VHDL", "entity a is port (x : in bit); end;"}, {"b.txt", "x"}, {"c.vhd", "entity c is end;"}});
    const QUrl dir = QUrl::fromLocalFile(d.path());
    QVERIFY(accepts(w, {dir}));
    QVERIFY(accepts(w, {QUrl::fromLocalFile(d.filePath(QStringLiteral("a.VHDL")))}));
    QVERIFY(accepts(w, {QUrl::fromLocalFile(d.filePath(QStringLiteral("c.vhd")))}));
    QVERIFY(!accepts(w, {QUrl::fromLocalFile(d.filePath(QStringLiteral("b.txt")))}));
    QVERIFY(!accepts(w, {dir, dir}));
    QVERIFY(!accepts(w, {QUrl(QStringLiteral("https://example.com/a.vhd"))}));
    QVERIFY(!accepts(w, {}));
    QVERIFY(!accepts(w, {QUrl::fromLocalFile(d.filePath(QStringLiteral("b.txt")))}, true));
    QVERIFY(accepts(w, {QUrl::fromLocalFile(d.filePath(QStringLiteral("a.VHDL")))}, true));
    QCOMPARE(w.level().ent, w.design().find("a"));
  }
};

QTEST_MAIN(TWindow)
#include "t_window.moc"

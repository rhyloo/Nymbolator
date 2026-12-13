#include "diagram.hpp"
#include <QSignalSpy>
#include <QToolTip>
#include <QtTest>

using vv::Dir;

namespace {
vv::Pin pin(std::string_view n, Dir d, bool bus = false) { return {n, d, bus, bus ? "[3:0]" : ""}; }
vv::Block blk(std::string label, std::vector<vv::Pin> pins, int parent = -1, vv::BlockKind k = vv::BlockKind::Inst) {
  vv::Block b;
  b.kind = k;
  b.label = std::move(label);
  b.pins = std::move(pins);
  b.parent = parent;
  return b;
}
vv::End end(int b, int p, vv::AssocKind k = vv::AssocKind::Resolved, std::string_view t = {}) { return {b, p, k, t}; }
const vv::Ip ip;

vv::Level sample() {
  vv::Level l;
  l.ports = {pin("a", Dir::In), pin("z", Dir::Out, true), pin("io", Dir::Inout)};
  l.blocks.push_back(blk("A : a", {pin("i", Dir::In), pin("o", Dir::Out, true), pin("io", Dir::Inout), pin("b", Dir::Buffer), pin("u", Dir::Unknown)}));
  l.blocks.push_back(blk("B : ip", {pin("i", Dir::In, true), pin("o", Dir::Out)}, -1, vv::BlockKind::BlackBox));
  l.blocks[1].bind.ip = &ip;
  l.blocks.push_back(blk("C : bb", {pin("i", Dir::In)}, -1, vv::BlockKind::BlackBox));
  l.blocks.push_back(blk("g: for i in 0 to 1", {}, -1, vv::BlockKind::Group));
  l.blocks.push_back(blk("D : d", {pin("i", Dir::In)}, 3));
  l.nets = {{"a", {end(-1, 0), end(0, 0)}},
            {"n1", {end(0, 1), end(1, 0, vv::AssocKind::Partial, "n1(0)")}},
            {"n2", {end(1, 1), end(-1, 1)}},
            {"back", {end(1, 1), end(0, 4)}},
            {"d", {end(1, 1), end(4, 0)}},
            {"io", {end(0, 2), end(-1, 2)}},
            {{}, {end(2, 0, vv::AssocKind::Open, "open")}},
            {{}, {end(0, 3, vv::AssocKind::Expr, "'1'")}}};
  return l;
}

QPoint centerOf(const DiagramView& v, int b) {
  const auto& r = v.geometry().boxes[b];
  return v.view().map(QPoint(r.x + r.w / 2, r.y + r.h / 2));
}

void moveTo(QWidget& w, QPoint p, Qt::MouseButtons b) {
  QMouseEvent e(QEvent::MouseMove, QPointF(p), w.mapToGlobal(QPointF(p)), Qt::NoButton, b, Qt::NoModifier);
  QCoreApplication::sendEvent(&w, &e);
}

bool near(const QImage& img, QPoint p, const std::function<bool(QColor)>& ok) {
  for (int dx = -2; dx <= 2; ++dx)
    for (int dy = -2; dy <= 2; ++dy)
      if (img.rect().contains(p + QPoint(dx, dy)) && ok(img.pixelColor(p + QPoint(dx, dy)))) return true;
  return false;
}
}

class TDiagram : public QObject {
  Q_OBJECT
private slots:
  void paintsAndSelects() {
    DiagramView v;
    v.resize(900, 600);
    QImage img = v.grab().toImage();
    QCOMPARE(img.pixelColor(10, 10), QColor(0xF7, 0xF8, 0xFA));
    QVERIFY(v.textMetric().width("abc") > 0 && v.textMetric().height > 0);
    const vv::Level l = sample();
    v.setContent(&l, vv::layout(l, v.textMetric()), QStringLiteral("top"));
    v.show();
    QVERIFY(QTest::qWaitForWindowExposed(&v));
    img = v.grab().toImage();
    const auto& f = v.geometry().frame;
    const QPoint ftop = v.view().map(QPoint(f.x + f.w / 2, f.y));
    QVERIFY(near(img, ftop, [](QColor c) { return c.lightness() < 100; }));
    QVERIFY(img.rect().contains(v.view().map(QPoint(f.x, f.y))));
    const auto& rb = v.geometry().boxes[1];
    QCOMPARE(img.pixelColor(v.view().map(QPoint(rb.x + rb.w / 2, rb.y + rb.h - 2))), QColor(0xF4, 0xEF, 0xE7));
    const auto& ra = v.geometry().boxes[0];
    QCOMPARE(img.pixelColor(v.view().map(QPoint(ra.x + ra.w / 2, ra.y + ra.h - 2))), QColor(Qt::white));
    QSignalSpy sel(&v, &DiagramView::blockSelected);
    QSignalSpy ent(&v, &DiagramView::blockEntered);
    QTest::mouseClick(&v, Qt::LeftButton, {}, centerOf(v, 0));
    QCOMPARE(sel.count(), 1);
    QCOMPARE(sel.takeFirst().at(0).toInt(), 0);
    QCOMPARE(v.selected(), 0);
    img = v.grab().toImage();
    const auto& r0 = v.geometry().boxes[0];
    QVERIFY(near(img, v.view().map(QPoint(r0.x + r0.w / 2, r0.y)), [](QColor c) { return c.green() > 130 && c.red() < 80; }));
    QTest::mouseClick(&v, Qt::RightButton, {}, centerOf(v, 1));
    QCOMPARE(sel.count(), 0);
    QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(2, 2));
    QCOMPARE(sel.takeFirst().at(0).toInt(), -1);
    QCOMPARE(v.blockAt(centerOf(v, 4)), 4);
    v.select(3);
    v.grab();
    v.select(1);
    v.grab();
    QTest::mouseDClick(&v, Qt::LeftButton, {}, centerOf(v, 2));
    QCOMPARE(ent.count(), 1);
    QCOMPARE(ent.takeFirst().at(0).toInt(), 2);
    QTest::mouseDClick(&v, Qt::LeftButton, {}, QPoint(2, 2));
    QCOMPARE(ent.count(), 0);
  }

  void zoomAndPan() {
    DiagramView v;
    v.resize(900, 600);
    const vv::Level l = sample();
    v.setContent(&l, vv::layout(l, v.textMetric()), QStringLiteral("top"));
    v.show();
    QVERIFY(QTest::qWaitForWindowExposed(&v));
    const double s0 = v.view().m11();
    const QPoint at(300, 200);
    const QPointF before = v.view().inverted().map(QPointF(at));
    QWheelEvent up(at, v.mapToGlobal(at), {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&v, &up);
    QVERIFY(qAbs(v.view().m11() - s0 * 1.15) < 1e-9);
    const QPointF after = v.view().inverted().map(QPointF(at));
    QVERIFY(qAbs(before.x() - after.x()) < 1e-6 && qAbs(before.y() - after.y()) < 1e-6);
    for (int i = 0; i < 40; ++i) {
      QWheelEvent in(at, v.mapToGlobal(at), {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
      QCoreApplication::sendEvent(&v, &in);
    }
    QCOMPARE(v.view().m11(), 8.0);
    v.grab();
    for (int i = 0; i < 80; ++i) {
      QWheelEvent out(at, v.mapToGlobal(at), {}, {0, -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
      QCoreApplication::sendEvent(&v, &out);
    }
    QCOMPARE(v.view().m11(), 0.1);
    v.fit();
    QSignalSpy sel(&v, &DiagramView::blockSelected);
    const QTransform t0 = v.view();
    QTest::mousePress(&v, Qt::LeftButton, {}, QPoint(3, 3));
    moveTo(v, QPoint(53, 23), Qt::LeftButton);
    QTest::mouseRelease(&v, Qt::LeftButton, {}, QPoint(53, 23));
    QCOMPARE(v.view().dx() - t0.dx(), 50.0);
    QCOMPARE(v.view().dy() - t0.dy(), 20.0);
    QCOMPARE(sel.count(), 0);
    const QTransform t1 = v.view();
    QTest::mousePress(&v, Qt::LeftButton, {}, centerOf(v, 0));
    moveTo(v, centerOf(v, 0) + QPoint(40, 40), Qt::LeftButton);
    QTest::mouseRelease(&v, Qt::LeftButton, {}, centerOf(v, 0) + QPoint(40, 40));
    QCOMPARE(v.view(), t1);
    QCOMPARE(sel.count(), 1);
    QTest::mousePress(&v, Qt::RightButton, {}, QPoint(3, 3));
    moveTo(v, QPoint(30, 30), Qt::RightButton);
    QTest::mouseRelease(&v, Qt::RightButton, {}, QPoint(30, 30));
    QCOMPARE(v.view(), t1);
  }
  void nets() {
    DiagramView v;
    v.resize(400, 400);
    QSignalSpy ns(&v, &DiagramView::netSelected);
    QSignalSpy bs(&v, &DiagramView::blockSelected);
    QSignalSpy es(&v, &DiagramView::blockEntered);
    QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(5, 5));
    QCOMPARE(bs.takeFirst().at(0).toInt(), -1);
    QTest::mouseDClick(&v, Qt::LeftButton, {}, QPoint(5, 5));
    QVERIFY(es.isEmpty());
    vv::Level l;
    l.blocks = {blk("A : a", {pin("i", Dir::In)})};
    l.nets = {{"h", {end(0, 0)}}, {{}, {end(0, 0, vv::AssocKind::Expr, "'1'")}}};
    vv::Geometry g;
    g.frame = {0, 0, 100, 100};
    g.boxes = {{80, 80, 10, 10}};
    g.pins = {{{80, 85}}};
    g.pinSides = {{vv::Side::Left}};
    g.segs = {{{0, 50}, {100, 50}, 0}, {{50, 0}, {50, 100}, 1}};
    g.junctions = {{{50, 50}, 1}, {{50, 50}, 0}};
    g.labels = {{{60, 60, 20, 10}, "x", vv::LabelKind::Net, 1}, {{60, 70, 20, 10}, "y", vv::LabelKind::Net, 0}};
    v.setContent(&l, g, QStringLiteral("t"));
    v.show();
    QVERIFY(QTest::qWaitForWindowExposed(&v));
    const auto at = [&](double x, double y) { return v.view().map(QPointF(x, y)).toPoint(); };
    QTest::mouseClick(&v, Qt::LeftButton, {}, at(50, 50));
    QCOMPARE(ns.takeFirst().at(0).toInt(), 0);
    QTest::mouseClick(&v, Qt::LeftButton, {}, at(50, 51));
    QCOMPARE(ns.takeFirst().at(0).toInt(), 1);
    QTest::mouseClick(&v, Qt::LeftButton, {}, at(51, 50));
    QCOMPARE(ns.takeFirst().at(0).toInt(), 0);
    QTest::mouseClick(&v, Qt::LeftButton, {}, at(80, 85));
    QCOMPARE(ns.takeFirst().at(0).toInt(), 0);
    QCOMPARE(v.selectedNet(), 0);
    QCOMPARE(v.selected(), -1);
    QTest::mouseClick(&v, Qt::LeftButton, {}, at(86, 82));
    QCOMPARE(bs.takeFirst().at(0).toInt(), 0);
    QCOMPARE(v.selectedNet(), -1);
    QTest::mouseClick(&v, Qt::LeftButton, {}, at(20, 20));
    QCOMPARE(bs.takeFirst().at(0).toInt(), -1);
    v.selectNet(1);
    QCOMPARE(v.selected(), -1);
    QTest::mouseDClick(&v, Qt::LeftButton, {}, at(80, 85));
    QCOMPARE(v.selectedNet(), 0);
    QCOMPARE(es.takeLast().at(0).toInt(), 0);
    v.selectNet(1);
    const QImage img = v.grab().toImage();
    QVERIFY(near(img, at(50, 20), [](QColor c) { return c.green() > 130 && c.red() < 80 && c.blue() > 100; }));
    QVERIFY(near(img, at(20, 50), [](QColor c) { return c.blue() > c.green() + 5 || c.lightness() < 120; }));
    moveTo(v, at(50, 30), Qt::NoButton);
    QCOMPARE(QToolTip::text(), QStringLiteral("'1'"));
    moveTo(v, at(20, 20), Qt::NoButton);
    QTRY_VERIFY(!QToolTip::isVisible());
    v.setContent(&l, g, QStringLiteral("t"));
    QCOMPARE(v.selectedNet(), -1);
  }
  void styles() {
    DiagramView v;
    v.resize(400, 400);
    vv::Level l;
    l.ports = {pin("a", Dir::In), pin("z", Dir::Out), pin("io", Dir::Inout)};
    l.nets = {{"b", {}}, {"s", {}}, {{}, {}}, {{}, {}}};
    vv::Geometry g;
    g.frame = {0, 0, 100, 100};
    g.ports = {{0, 20}, {100, 20}, {50, 100}};
    g.portSides = {vv::Side::Left, vv::Side::Right, vv::Side::Bottom};
    g.segs = {{{10, 40}, {90, 40}, 0, true, false, false, true}, {{10, 60}, {90, 60}, 1}, {{10, 80}, {40, 80}, 2, false, true, true}, {{60, 80}, {90, 80}, 3, false, true}};
    v.setContent(&l, g, QStringLiteral("t"));
    v.show();
    QVERIFY(QTest::qWaitForWindowExposed(&v));
    const auto at = [&](double x, double y) { return v.view().map(QPointF(x, y)).toPoint(); };
    const QImage img = v.grab().toImage();
    const auto is = [](QRgb want) { return [want](QColor c) { return qAbs(c.red() - qRed(want)) < 12 && qAbs(c.green() - qGreen(want)) < 12 && qAbs(c.blue() - qBlue(want)) < 12; }; };
    QVERIFY(near(img, at(50, 40), is(0x1F5AA6)));
    QVERIFY(near(img, at(50, 60), is(0x3D4B5C)));
    QVERIFY(near(img, at(40, 80) + QPoint(3, 3), is(0xB05A00)));
    int warn = 0;
    for (int x = at(62, 80).x(); x < at(88, 80).x(); ++x) warn += static_cast<int>(is(0xB05A00)(img.pixelColor(x, at(62, 80).y())));
    QVERIFY(warn > 3 && warn < at(88, 80).x() - at(62, 80).x() - 3);
    const int bus = qRound(3 * v.view().m11());
    int thick = 0;
    for (int y = at(50, 36).y(); y < at(50, 44).y(); ++y) thick += static_cast<int>(is(0x1F5AA6)(img.pixelColor(at(50, 40).x(), y)));
    QVERIFY(thick >= bus - 2);
    QVERIFY(near(img, at(-12, 20), is(0x2B3440)));
    QVERIFY(near(img, at(112, 20), is(0x2B3440)));
    QVERIFY(near(img, at(50, 108), is(0x2B3440)));
    QVERIFY(!near(img, at(-12, 28), is(0x2B3440)));
  }
  void exports() {
    DiagramView v;
    v.resize(400, 400);
    QTemporaryDir d;
    QVERIFY(!v.exportTo(d.filePath(QStringLiteral("none.png"))));
    vv::Level l;
    l.blocks = {blk("A : a", {pin("i", Dir::In)})};
    l.nets = {{"h", {end(0, 0)}}, {"v", {end(0, 0)}}};
    vv::Geometry g;
    g.frame = {0, 0, 100, 100};
    g.boxes = {{80, 80, 10, 10}};
    g.pins = {{{80, 85}}};
    g.pinSides = {{vv::Side::Left}};
    g.segs = {{{0, 50}, {100, 50}, 0}, {{50, 0}, {50, 100}, 1}};
    v.setContent(&l, g, QStringLiteral("t"));
    v.selectNet(1);
    QWheelEvent in(QPointF(100, 100), v.mapToGlobal(QPointF(100, 100)), {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&v, &in);
    const QTransform before = v.view();
    QVERIFY(v.exportTo(d.filePath(QStringLiteral("a.png"))));
    QCOMPARE(v.view(), before);
    const QImage img(d.filePath(QStringLiteral("a.png")));
    QCOMPARE(img.size(), QSize(296, 296));
    QCOMPARE(img.pixelColor(2, 2), QColor(0xF7F8FA));
    QVERIFY(near(img, QPoint(148, 88), [](QColor c) { return c == QColor(0x11A090); }));
    QVERIFY(v.exportTo(d.filePath(QStringLiteral("b.PDF"))));
    QFile pdf(d.filePath(QStringLiteral("b.PDF")));
    QVERIFY(pdf.open(QIODevice::ReadOnly));
    const QByteArray bytes = pdf.readAll();
    QVERIFY(bytes.startsWith("%PDF"));
    QCOMPARE(QString::fromLatin1(bytes).count(QRegularExpression(QStringLiteral("/Type\\s*/Page[^s]"))), 1);
    QVERIFY(!v.exportTo(d.filePath(QStringLiteral("no/c.png"))));
    QVERIFY(!v.exportTo(d.filePath(QStringLiteral("no/c.pdf"))));
  }
  void tabSkipsHidden() {
    DiagramView v;
    v.resize(600, 400);
    const vv::Level l = sample();
    std::vector<bool> open(l.blocks.size(), true);
    open[3] = false;
    const vv::Level f = vv::fold(l, open);
    v.setContent(&f, vv::layout(f, v.textMetric()), QStringLiteral("top"));
    v.show();
    QVERIFY(QTest::qWaitForWindowExposed(&v));
    v.setFocus();
    v.select(3);
    QTest::keyClick(&v, Qt::Key_Tab);
    QCOMPARE(v.selected(), 0);
    QTest::keyClick(&v, Qt::Key_Backtab);
    QCOMPARE(v.selected(), 3);
    QCOMPARE(v.blockAt(QPoint(0, 0)), -1);
  }
  void coarseNames() {
    DiagramView v;
    v.resize(260, 180);
    vv::Level l = sample();
    l.blocks.push_back(blk(" : <=", {pin("x", Dir::In)}, -1, vv::BlockKind::Logic));
    v.setContent(&l, vv::layout(l, v.textMetric()), QStringLiteral("top"));
    v.show();
    QVERIFY(QTest::qWaitForWindowExposed(&v));
    v.fit();
    QVERIFY(v.view().m11() * v.fontMetrics().height() < 7);
    const QImage img = v.grab().toImage();
    QVERIFY(near(img, centerOf(v, 0), [](QColor c) { return c.lightness() < 120; }));
    v.select(0);
    QVERIFY(near(v.grab().toImage(), centerOf(v, 0), [](QColor c) { return c.green() > 130 && c.red() < 80; }));
    QVERIFY(v.exportTo(QDir::temp().filePath(QStringLiteral("coarse.png"))));
    QTest::mousePress(&v, Qt::LeftButton, {}, QPoint(3, 3));
    moveTo(v, QPoint(255, 175), Qt::LeftButton);
    QTest::mouseRelease(&v, Qt::LeftButton, {}, QPoint(255, 175));
    QVERIFY(!near(v.grab().toImage(), QPoint(130, 90), [](QColor c) { return c.lightness() < 120; }));
  }
  void fitClamps() {
    DiagramView v;
    v.resize(800, 600);
    vv::Level l;
    vv::Geometry g;
    g.frame = {0, 0, 100000, 100000};
    v.setContent(&l, g, {});
    QCOMPARE(v.view().m11(), 0.1);
    g.frame = {0, 0, 2, 2};
    v.setContent(&l, g, {});
    QCOMPARE(v.view().m11(), 8.0);
  }
};

QTEST_MAIN(TDiagram)
#include "t_diagram.moc"

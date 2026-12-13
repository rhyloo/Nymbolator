#include "window.hpp"
#include "palette.hpp"
#include <QApplication>
#include <QSettings>
#include <QStyle>
#include <QAction>
#include <QComboBox>
#include <QDockWidget>
#include <QMenu>
#include <QTreeWidget>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QStatusBar>
#include <QSignalSpy>
#include "palette.hpp"
#include <QSettings>
#include <QStyle>
#include <QtTest>
#include <fstream>

namespace {
QString cells(std::initializer_list<const char*> cs) {
  QString r = QStringLiteral("<tr>");
  for (const char* c : cs) r += QStringLiteral("<td>") + QString::fromUtf8(c) + QStringLiteral("</td>");
  return r + QStringLiteral("</tr>");
}
const QString tbl = QStringLiteral("<table cellspacing=\"0\" cellpadding=\"2\">");
const QString netHead = tbl + cells({"<b>Block</b>", "<b>Pin</b>"});
const QString fsmHead = tbl + cells({"<b>From</b>", "<b>To</b>", "<b>Condition</b>"});
const QString end = QStringLiteral("</table>");

QString tmpProject(QTemporaryDir& d, std::initializer_list<std::pair<const char*, const char*>> files) {
  for (const auto& [n, t] : files) std::ofstream(d.filePath(QString::fromUtf8(n)).toStdString()) << t;
  return d.path();
}
QLabel* warnings(MainWindow& w) {
  for (auto* l : w.statusBar()->findChildren<QLabel*>())
    if (l->text().startsWith(QStringLiteral("warnings: "))) return l;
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
  QTemporaryDir cfg_;

private slots:
  void initTestCase() { qputenv("XDG_CONFIG_HOME", cfg_.path().toUtf8()); }
  void loadFixture() {
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    w.load(QStringLiteral(VV_FIXTURE));
    QCOMPARE(w.level().blocks.size(), std::size_t(9 + 8));
    QVERIFY(!w.view()->geometry().boxes.empty());
    QVERIFY(w.statusBar()->currentMessage().endsWith(QStringLiteral("(+2 more)")));
    QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("duplicate entity")));
    QLabel* l = warnings(w);
    QVERIFY(l && l->isVisible());
    QCOMPARE(l->text(), QStringLiteral("warnings: 3"));
    QCOMPARE(l->toolTip().count(QLatin1Char('\n')), 2);
    QTemporaryDir d;
    tmpProject(d, {{"one.vhd", "entity one is port (a : in bit); end; architecture r of one is begin u : entity work.one port map (z => a); end;"}});
    w.load(d.filePath(QStringLiteral("one.vhd")));
    QCOMPARE(w.level().blocks.size(), std::size_t(0));
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("one.vhd:1: cyclic instantiation of one"));
    w.load(d.filePath(QStringLiteral("one.vhd")));
    QTemporaryDir ok;
    tmpProject(ok, {{"x.vhd", "entity x is port (a : in bit); end;"}});
    w.load(ok.path());
    QVERIFY(w.statusBar()->currentMessage().isEmpty());
    QVERIFY(!l->isVisible());
    QTemporaryDir empty;
    w.load(empty.path());
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("no VHDL files found"));
    QVERIFY(w.view()->geometry().boxes.empty());
  }
  void levelWarnings() {
    MainWindow w;
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity l is port (a : in bit); end; architecture r of l is begin end;\n"
                                    "entity t is port (a : in bit); end; architecture r of t is begin u : entity work.l port map (q => a); end;"}}));
    QVERIFY(w.statusBar()->currentMessage().contains(QStringLiteral("association without port q")));
    w.setTop(w.design().find("t"));
    QCOMPARE(warnings(w)->text(), QStringLiteral("warnings: 1"));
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
    QCOMPARE(w.level().blocks.size(), std::size_t(9 + 8));
    fd->reject();
    QTRY_VERIFY(w.findChild<QFileDialog*>() == nullptr);
    w.findChild<QAction*>(QStringLiteral("openFile"))->trigger();
    fd = w.findChild<QFileDialog*>();
    QVERIFY(fd && fd->fileMode() == QFileDialog::ExistingFile);
    QCOMPARE(fd->nameFilters().front(), QStringLiteral("VHDL (*.vhd *.vhdl)"));
    Q_EMIT fd->fileSelected(QStringLiteral(VV_FIXTURE "/rtl/sseg/sseg_controller.vhd"));
    QCOMPARE(w.level().blocks.size(), std::size_t(3 + 2));
    fd->reject();
    const QTransform t = w.view()->view();
    QWheelEvent up(QPointF(50, 50), QPointF(50, 50), {}, {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(w.view(), &up);
    QVERIFY(w.view()->view() != t);
    w.findChild<QAction*>(QStringLiteral("fit"))->trigger();
    QCOMPARE(w.view()->view(), t);
  }

  void keyboardNavigation() {
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    w.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w));
    w.load(QStringLiteral(VV_FIXTURE));
    DiagramView* v = w.view();
    v->setFocus();
    QCOMPARE(w.crumbs(), QStringLiteral("top"));
    for (int i = 0; i < 4; ++i) QTest::keyClick(v, Qt::Key_Tab);
    QCOMPARE(w.level().blocks[v->selected()].label, std::string("ov7670_configuration : ov7670_configuration"));
    QTest::keyClick(v, Qt::Key_Return);
    QCOMPARE(w.crumbs(), QStringLiteral("<a href=\"0\">top</a> / ov7670_configuration"));
    QTest::keyClick(v, Qt::Key_Tab);
    QTest::keyClick(v, Qt::Key_Tab);
    QTest::keyClick(v, Qt::Key_Enter);
    QCOMPARE(w.crumbs(), QStringLiteral("<a href=\"0\">top</a> / <a href=\"1\">ov7670_configuration</a> / i2c_master"));
    QCOMPARE(w.level().ent, w.design().find("i2c_master"));
    QTest::keyClick(v, Qt::Key_Backspace);
    QTest::keyClick(v, Qt::Key_Backspace);
    QCOMPARE(w.crumbs(), QStringLiteral("top"));
    QTest::keyClick(v, Qt::Key_Backspace);
    QCOMPARE(w.crumbs(), QStringLiteral("top"));
    QTest::keyClick(v, Qt::Key_Left, Qt::AltModifier);
    QCOMPARE(w.level().ent, w.design().find("ov7670_configuration"));
    QTest::keyClick(v, Qt::Key_Right, Qt::AltModifier);
    QCOMPARE(w.level().ent, w.design().find("top"));
    QTest::keyClick(v, Qt::Key_Right, Qt::AltModifier);
    QCOMPARE(w.level().ent, w.design().find("top"));
    QTest::keyClick(v, Qt::Key_Backtab, Qt::ShiftModifier);
    QCOMPARE(v->selected(), static_cast<int>(w.level().blocks.size()) - 1);
    QTest::keyClick(v, Qt::Key_Backtab, Qt::ShiftModifier);
    QCOMPARE(v->selected(), static_cast<int>(w.level().blocks.size()) - 2);
    QVERIFY(w.level().blocks[v->selected()].kind == vv::BlockKind::Logic);
    QTest::keyClick(v, Qt::Key_Return);
    QCOMPARE(w.level().ent, w.design().find("top"));
    QTest::mouseDClick(v, Qt::LeftButton, {}, v->view().map(QPoint(w.view()->geometry().boxes[v->selected()].x + 3, w.view()->geometry().boxes[v->selected()].y + 3)));
    QCOMPARE(w.level().ent, w.design().find("top"));
    v->select(7);
    QTest::keyClick(v, Qt::Key_Return);
    QCOMPARE(w.level().ent, w.design().find("uart_tx_own"));
    QTest::keyClick(v, Qt::Key_Return);
    QCOMPARE(w.level().ent, w.design().find("uart_tx_own"));
    QTest::keyClick(v, Qt::Key_A);
  }
  void mouseNavigation() {
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    w.back();
    w.forward();
    w.up();
    w.load(QStringLiteral(VV_FIXTURE));
    DiagramView* v = w.view();
    const auto center = [&](int b) {
      const auto& r = v->geometry().boxes[b];
      return v->view().map(QPoint(r.x + r.w / 2, r.y + r.h / 2));
    };
    QTest::mouseDClick(v, Qt::LeftButton, {}, center(0));
    QCOMPARE(w.level().ent, w.design().find("top"));
    QTest::mouseDClick(v, Qt::LeftButton, {}, center(2));
    QCOMPARE(w.level().ent, w.design().find("sseg_controller"));
    QTest::mouseClick(v, Qt::BackButton, {}, QPoint(5, 5));
    QCOMPARE(w.level().ent, w.design().find("top"));
    QTest::mouseClick(v, Qt::ForwardButton, {}, QPoint(5, 5));
    QCOMPARE(w.level().ent, w.design().find("sseg_controller"));
    QTest::mouseClick(&w, Qt::MiddleButton, {}, QPoint(5, 5));
    QTest::mouseDClick(v, Qt::LeftButton, {}, center(0));
    QCOMPARE(w.crumbs(), QStringLiteral("<a href=\"0\">top</a> / <a href=\"1\">SSEG_CONTROLLER</a> / hex_decoder1"));
    auto* crumbs = w.findChildren<QLabel*>().front();
    for (auto* l : w.findChildren<QLabel*>())
      if (l->text().contains(QStringLiteral("href"))) crumbs = l;
    Q_EMIT crumbs->linkActivated(QStringLiteral("0"));
    QCOMPARE(w.level().ent, w.design().find("top"));
    w.back();
    QCOMPARE(w.level().ent, w.design().find("hex_decoder"));
    w.load(QStringLiteral(VV_FIXTURE));
    w.back();
    w.forward();
    QCOMPARE(w.level().ent, w.design().find("top"));
    QTemporaryDir empty;
    w.load(empty.path());
    w.up();
    v->setFocus();
    QTest::keyClick(v, Qt::Key_Tab);
    QCOMPARE(v->selected(), -1);
  }

  void detailsPanel() {
    MainWindow w;
    w.resize(1400, 800);
    w.show();
    w.load(QStringLiteral(VV_FIXTURE));
    DiagramView* v = w.view();
    v->select(4);
    QString d = w.details();
    QVERIFY(d.startsWith(QStringLiteral("<b>frame_buffer : blk_mem_gen_1</b><br>Instance: top.vhd:175<br>Component: top.vhd:58<br>")));
    QVERIFY(d.contains(QStringLiteral("<b>IP</b> xilinx.com:ip:blk_mem_gen:8.4")));
    QCOMPARE(d.section(QStringLiteral("<b>Ports</b>"), 0, 0).count(QStringLiteral("<tr>")), 1 + 12);
    QVERIFY(d.contains(cells({"in", "addra", "STD_LOGIC_VECTOR(18 DOWNTO 0)", "19"})));
    v->select(2);
    d = w.details();
    QVERIFY(d.contains(QStringLiteral("Entity: rtl/sseg/sseg_controller.vhd:")));
    QVERIFY(d.contains(QStringLiteral("<b>Generics</b>") + tbl + cells({"<b>Name</b>", "<b>Value</b>"}) + QStringLiteral("<tr><td>clk_freq</td><td>")));
    QVERIFY(d.contains(cells({"out", "sseg_o", "STD_LOGIC_VECTOR(6 DOWNTO 0)", "7"})));
    w.enter(2);
    QVERIFY(w.details().isEmpty());
    v->select(2);
    QVERIFY(w.details().contains(cells({"clk_freq", "clk_freq"})));
    v->select(-1);
    QVERIFY(w.details().isEmpty());
    v->select(0);
    QVERIFY(!w.details().contains(QStringLiteral("Generics")));
    QTemporaryDir t;
    w.load(tmpProject(t, {{"a.vhd", "entity l is generic (A : integer := 1; B : integer := 2; C : integer); port (x : in bit); end; architecture r of l is begin end;\n"
                                    "entity t is port (q : in bit); end; architecture r of t is begin\n"
                                    "u : entity work.l generic map (7, C => 3) port map (x => q);\n"
                                    "g : entity work.ghost port map (p => q, '1');\n"
                                    "k : for i in 0 to 1 generate end generate; end;"}}));
    v->select(0);
    d = w.details();
    QVERIFY(d.contains(cells({"A", "7"}) + cells({"B", "2"}) + cells({"C", "3"})));
    v->select(1);
    d = w.details();
    QVERIFY(d.endsWith(QStringLiteral("Instance: a.vhd:4<br><br><b>Ports</b>") + tbl + cells({"<b>Direction</b>", "<b>Name</b>", "<b>Type</b>", "<b>Width</b>"}) + cells({"", "p", "", ""}) +
                       cells({"", "", "", ""}) + end));
    v->select(2);
    QCOMPARE(w.details(), QStringLiteral("<b>k: for i in 0 to 1</b><br>Instance: a.vhd:5<br>"));
  }

  void netPanel() {
    MainWindow w;
    w.resize(1400, 800);
    w.show();
    w.load(QStringLiteral(VV_FIXTURE));
    DiagramView* v = w.view();
    const auto& nets = w.level().nets;
    const int clk = static_cast<int>(std::find_if(nets.begin(), nets.end(), [](const vv::Net& n) { return n.name == "clk"; }) - nets.begin());
    const auto& labels = v->geometry().labels;
    const auto s = std::find_if(labels.begin(), labels.end(), [&](const vv::Label& x) { return x.net == clk && x.kind == vv::LabelKind::Stub; });
    QVERIFY(s != labels.end());
    QTest::mouseClick(v, Qt::LeftButton, {}, v->view().map(QPoint(s->r.x + s->r.w / 2, s->r.y + s->r.h / 2)));
    QCOMPARE(v->selectedNet(), clk);
    const QString d = w.details();
    QVERIFY(d.startsWith(QStringLiteral("<b>Net clk</b><br><br><b>Writers</b>") + netHead + cells({"(port)", "clk"}) + end + QStringLiteral("<br><b>Readers</b>") + netHead));
    QCOMPARE(d.section(QStringLiteral("<br><b>Path</b>"), 0, 0).count(QStringLiteral("<tr>")), 2 + 1 + 10);
    QVERIFY(d.contains(cells({"top", "clk"}) + cells({"top / SSEG_CONTROLLER", "clk"})));
    QVERIFY(d.contains(cells({"process", "clk"})));
    QVERIFY(d.contains(cells({"frame_buffer", "clka"})) && d.contains(cells({"xclk_pll", "clk_in1"})));
    const auto rec = [](const QString& t) { return t.mid(t.indexOf(QStringLiteral("<br><b>Path</b>"))); };
    w.enter(2);
    QVERIFY(w.details().startsWith(QStringLiteral("<b>Net clk</b>")));
    QCOMPARE(rec(w.details()), rec(d));
    QCOMPARE(v->netName(v->selectedNet()), QStringLiteral("clk"));
    w.up();
    QCOMPARE(v->selectedNet(), clk);
  }
  void netDirections() {
    MainWindow w;
    w.show();
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity leaf is port (a : in bit; y : out bit; z : inout bit); end;\n"
                                    "entity top is port (i : in bit; o : out bit; b : buffer bit; io : inout bit); end;\n"
                                    "architecture r of top is signal s, u : bit; begin\n"
                                    "u1 : entity work.leaf port map (a => i, y => s, z => io);\n"
                                    "u2 : nobox port map (s, u);\n"
                                    "o <= s; b <= i; end;"}}));
    const auto net = [&](std::string_view n) {
      const auto& nets = w.level().nets;
      w.view()->selectNet(static_cast<int>(std::find_if(nets.begin(), nets.end(), [&](const vv::Net& x) { return x.name == n; }) - nets.begin()));
      return w.details();
    };
    const auto red = [](const char* n) { return QStringLiteral("<b>Net %1</b><br><br><b>Writers</b>").arg(QString::fromUtf8(n)); };
    const QString leen = QStringLiteral("<br><b>Readers</b>");
    const QString other = QStringLiteral("<br><b>Inout or no direction</b>");
    const QString none = QStringLiteral("<br>none");
    QCOMPARE(net("i"), red("i") + netHead + cells({"(port)", "i"}) + end + leen + netHead + cells({"u1", "a"}) + cells({"&lt;=", "i"}) + end);
    QCOMPARE(net("s"), red("s") + netHead + cells({"u1", "y"}) + end + leen + netHead + cells({"&lt;=", "s"}) + end + other + netHead + cells({"u2", ""}) + end);
    QCOMPARE(net("u"), red("u") + none + leen + none + other + netHead + cells({"u2", ""}) + end);
    QCOMPARE(net("io"), red("io") + none + leen + none + other + netHead + cells({"u1", "z"}) + cells({"(port)", "io"}) + end);
    QCOMPARE(net("b"), red("b") + netHead + cells({"&lt;=", "b"}) + end + leen + netHead + cells({"(port)", "b"}) + end);
  }
  void netTrace() {
    MainWindow w;
    w.show();
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity leaf is port (a, b : in bit; q : out bit); end; architecture r of leaf is begin end;\n"
                                    "entity m is port (x : in bit; y : out bit); end;\n"
                                    "architecture r of m is signal i : bit; begin l : entity work.leaf port map (a => x, b => '1', q => i); y <= i; end;\n"
                                    "entity t is port (s : in bit; o : out bit); end;\n"
                                    "architecture r of t is signal z : bit; begin u : entity work.m port map (x => s, y => open);\n"
                                    "v : entity work.leaf port map (a => s, b => s, q => z); end;"}}));
    const auto pick = [&](std::string_view n) {
      const auto& ns = w.level().nets;
      w.view()->selectNet(static_cast<int>(std::find_if(ns.begin(), ns.end(), [&](const vv::Net& x) { return x.name == n; }) - ns.begin()));
      const QString t = w.details();
      const auto at = t.indexOf(QStringLiteral("<br><b>Path</b>"));
      return at < 0 ? QString() : t.mid(at);
    };
    const QString head = QStringLiteral("<br><b>Path</b>") + tbl + cells({"<b>Level</b>", "<b>Net</b>"});
    const QString all = head + cells({"t", "s"}) + cells({"t / u", "x"}) + cells({"t / u / l", "a"}) + cells({"t / v", "a"}) + cells({"t / v", "b"}) + end;
    QCOMPARE(pick("s"), all);
    QCOMPARE(pick("z"), head + cells({"t", "z"}) + cells({"t / v", "q"}) + end);
    w.enter(0);
    QCOMPARE(pick("x"), all);
    QCOMPARE(pick("y"), QString());
    QCOMPARE(pick("i"), head + cells({"t / u", "i"}) + cells({"t / u / l", "q"}) + end);
    QTemporaryDir e;
    QString wide = QStringLiteral("entity leaf is port (a : in bit); end; architecture r of leaf is begin end;\nentity t is port (s : in bit); end; architecture r of t is begin\n");
    for (int i = 0; i < 40; ++i) wide += QStringLiteral("u%1 : entity work.leaf port map (a => s);\n").arg(i);
    const QByteArray src = (wide + QStringLiteral("end;")).toUtf8();
    w.load(tmpProject(e, {{"a.vhd", src.constData()}}));
    const QString many = pick("s");
    QCOMPARE(many.count(QStringLiteral("<tr>")), 1 + 32);
    QVERIFY(many.endsWith(QStringLiteral("</table>… and 9 more")));
  }
  void globalWires() {
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    auto* a = w.findChild<QAction*>(QStringLiteral("wires"));
    QCOMPARE(a->shortcut(), QKeySequence(QStringLiteral("Ctrl+G")));
    a->trigger();
    QVERIFY(a->isChecked());
    a->trigger();
    w.load(QStringLiteral(VV_FIXTURE));
    const auto& nets = w.level().nets;
    const int clk = static_cast<int>(std::find_if(nets.begin(), nets.end(), [](const vv::Net& n) { return n.name == "clk"; }) - nets.begin());
    const auto stubs = [&] {
      const auto& ls = w.view()->geometry().labels;
      return std::count_if(ls.begin(), ls.end(), [&](const vv::Label& x) { return x.net == clk && x.kind == vv::LabelKind::Stub; });
    };
    QVERIFY(stubs() > 0);
    a->trigger();
    QCOMPARE(stubs(), 0);
    w.enter(2);
    w.up();
    QCOMPARE(stubs(), 0);
    a->trigger();
    QVERIFY(stubs() > 0);
  }
  void fsmDetails() {
    MainWindow w;
    w.show();
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity det is port (clk, x : in bit; y : out bit); end;\n"
                                     "architecture r of det is type st is (A, B); type m2 is (P, Q); signal cur : st := B; signal nxt : st; signal u : m2; begin\n"
                                     "comb : process (cur, x) begin case cur is when A => if x = '1' and x /= '0' then nxt <= B; end if; when B => nxt <= A; end case; end process;\n"
                                     "seq : process (clk) begin if rising_edge(clk) then cur <= nxt; end if; end process;\n"
                                     "two : process (clk) begin case u is when P => u <= Q; when Q => u <= P; end case; end process;\n"
                                     "wr : process begin u <= P; wait; end process;\n"
                                     "y <= x; end;"}}));
    DiagramView* v = w.view();
    const auto blockNamed = [&](const char* n) {
      const auto& bs = w.level().blocks;
      return static_cast<int>(std::find_if(bs.begin(), bs.end(), [&](const vv::Block& b) { return b.name() == n; }) - bs.begin());
    };
    v->select(blockNamed("comb"));
    QString t = w.details();
    QVERIFY2(t.endsWith(QStringLiteral("<br><br><b>State machine</b><br>cur : st<br>States: A, B (initial)") + fsmHead + cells({"A", "B", "x = '1' and x /= '0'"}) + cells({"B", "A", ""}) + end), qPrintable(t));
    QVERIFY(!t.contains(QStringLiteral("u : m2")));
    v->select(blockNamed("seq"));
    QVERIFY(w.details().contains(QStringLiteral("cur : st")));
    v->select(blockNamed("two"));
    t = w.details();
    QVERIFY(t.contains(QStringLiteral("u : m2<br>States: P (initial), Q") + fsmHead + cells({"P", "Q", ""}) + cells({"Q", "P", ""}) + end) && !t.contains(QStringLiteral("cur : st")));
    v->select(blockNamed("wr"));
    QVERIFY(w.details().contains(QStringLiteral("u : m2")));
    v->select(blockNamed("<="));
    QVERIFY(!w.details().contains(QStringLiteral("State machine")));
    w.enter(blockNamed("two"));
    QVERIFY(w.crumbs().endsWith(QStringLiteral(" / two (FSM)")));
    QCOMPARE(w.level().blocks[0].label, std::string(" : P (initial)"));
  }
  void fsmLevel() {
    MainWindow w;
    w.show();
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity det is port (clk, x : in bit; y : out bit); type st is (A, B, C); end;\n"
                                     "architecture r of det is signal cur : st := A; signal nxt : st; begin\n"
                                     "comb : process (cur, x) begin case cur is when A => if x = '1' then nxt <= B; end if; when B => nxt <= C; when others => nxt <= A; end case; end process;\n"
                                     "seq : process (clk) begin if rising_edge(clk) then cur <= nxt; end if; end process;\n"
                                     "y <= x; end;"}}));
    DiagramView* v = w.view();
    const auto blockNamed = [&](const char* n) {
      const auto& bs = w.level().blocks;
      return static_cast<int>(std::find_if(bs.begin(), bs.end(), [&](const vv::Block& b) { return b.name() == n; }) - bs.begin());
    };
    const QString top = w.crumbs();
    w.enter(blockNamed("<="));
    QCOMPARE(w.crumbs(), top);
    v->select(blockNamed("comb"));
    QTest::keyClick(v, Qt::Key_Return);
    QVERIFY(w.crumbs().endsWith(QStringLiteral(" / comb (FSM)")));
    QCOMPARE(w.level().blocks.size(), std::size_t(4));
    QCOMPARE(w.level().blocks[0].label, std::string(" : A (initial)"));
    QCOMPARE(w.level().nets.size(), std::size_t(3));
    QCOMPARE(w.level().nets[2].ends.size(), std::size_t(2));
    QCOMPARE(v->geometry().boxes.size(), std::size_t(4));
    w.enter(1);
    QVERIFY(w.crumbs().endsWith(QStringLiteral("(FSM)")));
    v->select(1);
    QCOMPARE(w.details(), QStringLiteral("<b>State B</b><br><br><b>Outgoing</b>") + fsmHead + cells({"B", "C", ""}) + end + QStringLiteral("<br><b>Incoming</b>") + fsmHead + cells({"A", "B", "x = '1'"}) + end);
    v->select(3);
    QCOMPARE(w.details(), QStringLiteral("<b>State others</b><br><br><b>Outgoing</b>") + fsmHead + cells({"others", "A", ""}) + end + QStringLiteral("<br><b>Incoming</b><br>none"));
    w.view()->selectNet(0);
    QVERIFY(w.details().startsWith(QStringLiteral("<b>Net ")) && !w.details().contains(QStringLiteral("Recorrido")));
    w.back();
    QCOMPARE(w.crumbs(), top);
    w.forward();
    QVERIFY(w.crumbs().endsWith(QStringLiteral("(FSM)")));
    w.up();
    QCOMPARE(w.crumbs(), top);
    w.enter(blockNamed("seq"));
    QVERIFY(w.crumbs().endsWith(QStringLiteral(" / seq (FSM)")));
    w.reload();
    QCOMPARE(w.crumbs(), top);
  }
  void followSignal() {
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity leaf is port (a, b : in bit; q : out bit); end; architecture r of leaf is begin end;\n"
                                     "entity m is port (x : in bit; y : out bit); end;\n"
                                     "architecture r of m is signal i : bit; begin l : entity work.leaf port map (a => x, b => '1', q => i); y <= i; end;\n"
                                     "entity t is port (s : in bit; o : out bit); end;\n"
                                     "architecture r of t is signal z : bit; begin u : entity work.m port map (x => s, y => o);\n"
                                     "v : entity work.leaf port map (a => s, b => s, q => z); end;"}}));
    DiagramView* v = w.view();
    const auto net = [&](std::string_view n) {
      const auto& ns = w.level().nets;
      return static_cast<int>(std::find_if(ns.begin(), ns.end(), [&](const vv::Net& x) { return x.name == n; }) - ns.begin());
    };
    QCOMPARE(w.level().ent, w.design().find("t"));
    v->selectNet(net("s"));
    w.enter(1);
    QCOMPARE(v->selectedNet(), -1);
    w.up();
    v->selectNet(net("s"));
    w.enter(0);
    QCOMPARE(v->netName(v->selectedNet()), QStringLiteral("x"));
    w.up();
    QCOMPARE(v->netName(v->selectedNet()), QStringLiteral("s"));
    v->select(-1);
    w.enter(0);
    QCOMPARE(v->selectedNet(), -1);
    const auto& ns = w.level().nets;
    v->selectNet(static_cast<int>(std::find_if(ns.begin(), ns.end(), [](const vv::Net& x) { return x.name.empty(); }) - ns.begin()));
    w.up();
    QCOMPARE(v->selectedNet(), -1);
    w.enter(0);
    v->selectNet(net("i"));
    w.up();
    QCOMPARE(v->selectedNet(), -1);
    v->selectNet(net("z"));
    w.enter(0);
    QCOMPARE(v->selectedNet(), -1);
  }
  void logicPanel() {
    MainWindow w;
    w.load(QStringLiteral(VV_FIXTURE));
    const auto& bs = w.level().blocks;
    const int p = static_cast<int>(std::find_if(bs.begin(), bs.end(), [](const vv::Block& b) { return b.label == " : process"; }) - bs.begin());
    w.view()->select(p);
    const QString d = w.details();
    QVERIFY(d.startsWith(QStringLiteral("<b>process</b> <br>Source: top.vhd:")));
    QVERIFY(d.contains(QStringLiteral("<b>Reads</b><br>clk, ov7670_vsync, buf1_vsync,")));
    QVERIFY(d.contains(QStringLiteral("<b>Writes</b><br>buf1_vsync, buf2_vsync, buf1_href")));
    const int a = static_cast<int>(std::find_if(bs.begin(), bs.end(), [](const vv::Block& b) { return b.label == " : <=" && b.pins.size() == 1; }) - bs.begin());
    w.view()->select(a);
    w.resize(1400, 800);
    w.show();
    const QImage img = w.view()->grab().toImage();
    const auto& r = w.view()->geometry().boxes[a];
    const QRect inner = w.view()->view().mapRect(QRect(r.x, r.y, r.w, r.h)).adjusted(3, 3, -3, -3);
    int fill = 0;
    for (int x = inner.left(); x < inner.right(); ++x)
      for (int y = inner.top(); y < inner.bottom(); ++y) fill += static_cast<int>(img.pixelColor(x, y) == QColor(0xE8, 0xEE, 0xF5));
    QVERIFY(fill > inner.width() * inner.height() / 2);
    QVERIFY(w.details().startsWith(QStringLiteral("<b>&lt;=</b> <br>Source: top.vhd:")));
    QVERIFY(w.details().contains(QStringLiteral("<b>Reads</b><br><br><br><b>Writes</b><br>rst")));
  }
  void search() {
    MainWindow w;
    w.resize(1400, 800);
    w.show();
    w.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w));
    w.load(QStringLiteral(VV_FIXTURE));
    auto* f = w.findChild<QLineEdit*>(QStringLiteral("find"));
    QVERIFY(f && !f->hasFocus());
    QTest::keyClick(&w, Qt::Key_F, Qt::ControlModifier);
    QVERIFY(f->hasFocus());
    const QString before = w.statusBar()->currentMessage();
    QTest::keyClick(f, Qt::Key_Return);
    QCOMPARE(w.statusBar()->currentMessage(), before);
    QCOMPARE(w.view()->selected(), -1);
    QTest::keyClicks(f, QStringLiteral("CLK"));
    int n = 0;
    for (const vv::Block& b : w.level().blocks) n += QString::fromStdString(b.name()).contains(QStringLiteral("clk"), Qt::CaseInsensitive) ? 1 : 0;
    for (const vv::Net& k : w.level().nets) n += QString::fromUtf8(k.name.data(), static_cast<qsizetype>(k.name.size())).contains(QStringLiteral("clk"), Qt::CaseInsensitive) ? 1 : 0;
    QVERIFY(n > 1);
    const QPointF mid = QRectF(w.view()->rect()).center();
    bool clk = false;
    bool block = false;
    for (int k = 1; k <= n; ++k) {
      QTest::keyClick(f, Qt::Key_Return);
      QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("match %1 of %2").arg(k).arg(n));
      const vv::Geometry& g = w.view()->geometry();
      QRect r;
      if (w.view()->selected() >= 0) {
        const vv::Rect& b = g.boxes[w.view()->selected()];
        r = QRect(b.x, b.y, b.w, b.h);
        block = true;
      } else {
        QVERIFY(w.view()->selectedNet() >= 0);
        clk = clk || w.view()->netName(w.view()->selectedNet()) == QStringLiteral("clk");
        for (const vv::Seg& s : g.segs)
          if (s.net == w.view()->selectedNet()) r |= QRect(QPoint(s.a.x, s.a.y), QPoint(s.b.x, s.b.y)).normalized();
      }
      const QPointF c = w.view()->view().map(QRectF(r).center());
      QVERIFY(std::abs(c.x() - mid.x()) < 1 && std::abs(c.y() - mid.y()) < 1);
    }
    QVERIFY(clk && block);
    QTest::keyClick(f, Qt::Key_Return);
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("match 1 of %1").arg(n));
    QTest::keyClick(f, Qt::Key_Return);
    const int sel = w.view()->selected();
    const int net = w.view()->selectedNet();
    QTest::keyClicks(f, QStringLiteral("zz"));
    QTest::keyClick(f, Qt::Key_Return);
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("no matches"));
    QCOMPARE(w.view()->selected(), sel);
    QCOMPARE(w.view()->selectedNet(), net);
    f->selectAll();
    QTest::keyClicks(f, QStringLiteral("clk"));
    QTest::keyClick(f, Qt::Key_Return);
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("match 1 of %1").arg(n));
    QTest::keyClick(f, Qt::Key_Return);
    int in = 0;
    while (!w.level().blocks[in].enterable()) ++in;
    w.enter(in);
    w.back();
    QTest::keyClick(f, Qt::Key_Return);
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("match 1 of %1").arg(n));
  }
  void searchAll() {
    MainWindow w;
    w.resize(1400, 800);
    w.show();
    w.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w));
    auto* f = w.findChild<QLineEdit*>(QStringLiteral("find"));
    f->setFocus();
    QTest::keyClicks(f, QStringLiteral("clk"));
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QVERIFY(w.statusBar()->currentMessage().isEmpty() || !w.statusBar()->currentMessage().startsWith(QStringLiteral("coincidencia")));
    w.load(QStringLiteral(VV_FIXTURE));
    f->clear();
    const QString before = w.statusBar()->currentMessage();
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QCOMPARE(w.statusBar()->currentMessage(), before);
    QTest::keyClicks(f, QStringLiteral("clk"));
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    const QString first = w.statusBar()->currentMessage();
    QVERIFY2(first.startsWith(QStringLiteral("match 1 of ")) && first.endsWith(QStringLiteral(" in the whole design: top")), qPrintable(first));
    const int n = first.section(QLatin1Char(' '), 3, 3).toInt();
    QVERIFY(n > 10);
    const auto selectedName = [&] {
      DiagramView* v = w.view();
      return v->selected() >= 0 ? QString::fromStdString(w.level().blocks[v->selected()].name()) : v->netName(v->selectedNet());
    };
    QVERIFY(selectedName().contains(QStringLiteral("clk"), Qt::CaseInsensitive));
    QSet<QString> levels;
    for (int k = 2; k <= n; ++k) {
      QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
      const QString m = w.statusBar()->currentMessage();
      QVERIFY2(m.startsWith(QStringLiteral("match %1 of %2 in the whole design: ").arg(k).arg(n)), qPrintable(m));
      QCOMPARE(m.section(QStringLiteral(": "), 1), w.crumbs().remove(QRegularExpression(QStringLiteral("<[^>]*>"))));
      QVERIFY2(selectedName().contains(QStringLiteral("clk"), Qt::CaseInsensitive), qPrintable(selectedName()));
      levels.insert(m.section(QStringLiteral(": "), 1));
    }
    QVERIFY(levels.size() >= 4);
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QCOMPARE(w.statusBar()->currentMessage(), first);
    QTest::keyClick(f, Qt::Key_Return);
    QVERIFY(w.statusBar()->currentMessage().startsWith(QStringLiteral("match 1 of ")));
    QVERIFY(!w.statusBar()->currentMessage().contains(QStringLiteral("whole design")));
    QTest::keyClicks(f, QStringLiteral("zz"));
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("no matches"));
    f->selectAll();
    QTest::keyClicks(f, QStringLiteral("clk"));
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QTest::keyClick(f, Qt::Key_Enter, Qt::ShiftModifier);
    QVERIFY(w.statusBar()->currentMessage().startsWith(QStringLiteral("match 2 of ")));
    w.reload();
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QVERIFY(w.statusBar()->currentMessage().startsWith(QStringLiteral("match 1 of ")));
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    w.setTop(w.design().top);
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QVERIFY(w.statusBar()->currentMessage().startsWith(QStringLiteral("match 1 of ")));
    QTemporaryDir d;
    w.load(tmpProject(d, {{"r.vhd", "entity p is port (a : in bit); end; architecture r of p is begin uu : entity work.q port map (a => a); end;\n"
                                     "entity q is port (a : in bit); end; architecture r of q is begin uu : entity work.p port map (a => a); end;"}}));
    w.setTop(w.design().find("p"));
    f->selectAll();
    QTest::keyClicks(f, QStringLiteral("uu"));
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QTest::keyClick(f, Qt::Key_Return, Qt::ShiftModifier);
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("match 2 of 2 in the whole design: p / uu"));
  }
  void themes() {
    const QString conf = qEnvironmentVariable("XDG_CONFIG_HOME") + QStringLiteral("/nymbolator/nymbolator.conf");
    QFile::remove(conf);
    {
      MainWindow w;
      w.show();
      auto* c = w.findChild<QComboBox*>(QStringLiteral("theme"));
      QCOMPARE(c->count(), 5);
      QCOMPARE(c->currentText(), QStringLiteral("Light"));
      w.load(QStringLiteral(VV_FIXTURE));
      c->setCurrentIndex(1);
      Q_EMIT c->activated(1);
      QCOMPARE(vv::pal::current().name, std::string("Dark"));
      QCOMPARE(QApplication::palette().color(QPalette::Window), QColor::fromRgb(0x1E2228));
      QCOMPARE(QApplication::palette().color(QPalette::Text), QColor::fromRgb(0xE6EDF3));
      QCOMPARE(w.view()->grab().toImage().pixelColor(2, 2), QColor::fromRgb(0x1E2228));
      QCOMPARE(QApplication::style()->name(), QStringLiteral("fusion"));
    }
    {
      MainWindow w;
      QCOMPARE(w.findChild<QComboBox*>(QStringLiteral("theme"))->currentText(), QStringLiteral("Dark"));
      QCOMPARE(vv::pal::current().name, std::string("Dark"));
    }
    const QString own = qEnvironmentVariable("XDG_CONFIG_HOME") + QStringLiteral("/nymbolator/themes");
    QDir().mkpath(own);
    QFile f(own + QStringLiteral("/z.ini"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("name = Mío\nbase = dark\nbus = #FF00FF\n");
    f.close();
    {
      MainWindow w;
      auto* c = w.findChild<QComboBox*>(QStringLiteral("theme"));
      QCOMPARE(c->count(), 6);
      QCOMPARE(c->itemText(5), QStringLiteral("Mío"));
      Q_EMIT c->activated(5);
      QCOMPARE(vv::pal::current().bus, 0xFF00FFU);
    }
    QDir(own).removeRecursively();
    QSettings(conf, QSettings::IniFormat).setValue(QStringLiteral("theme"), QStringLiteral("Inexistente"));
    {
      MainWindow w;
      QCOMPARE(w.findChild<QComboBox*>(QStringLiteral("theme"))->currentText(), QStringLiteral("Light"));
    }
    QFile::remove(conf);
  }
  void reload() {
    MainWindow w;
    w.show();
    w.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w));
    QTest::keyClick(&w, Qt::Key_F5);
    QCOMPARE(w.level().ent, -1);
    QTemporaryDir d;
    const auto src = [](const char* top, const char* inner) {
      return QStringLiteral("entity %1 is port (s : in bit); end; architecture r of %1 is begin x : entity work.none port map (s); u : entity work.m port map (s); end;\n"
                            "entity m is port (a : in bit); end; architecture r of m is begin %2 : entity work.l port map (a); end;\n"
                            "entity l is port (a : in bit); end; architecture r of l is begin end;\n")
          .arg(QString::fromLatin1(top), QString::fromLatin1(inner))
          .toStdString();
    };
    const QString path = tmpProject(d, {{"a.vhd", src("t", "v").c_str()}});
    w.load(path);
    w.enter(1);
    w.enter(0);
    QCOMPARE(w.level().ent, w.design().find("l"));
    QTest::keyClick(&w, Qt::Key_F5);
    QCOMPARE(w.level().ent, w.design().find("l"));
    QCOMPARE(w.crumbs(), QStringLiteral("<a href=\"0\">t</a> / <a href=\"1\">u</a> / v"));
    tmpProject(d, {{"a.vhd", src("t", "k").c_str()}});
    QTest::keyClick(&w, Qt::Key_F5);
    QCOMPARE(w.crumbs(), QStringLiteral("<a href=\"0\">t</a> / u"));
    tmpProject(d, {{"a.vhd", src("t2", "k").c_str()}});
    QTest::keyClick(&w, Qt::Key_F5);
    QCOMPARE(w.crumbs(), QStringLiteral("t2"));
    tmpProject(d, {{"a.vhd", "entity t2 is port (s : in bit); end; entity m is port (a : in bit); end; architecture r of m is begin v : entity work.l port map (a); end;\n"
                           "entity l is port (a : in bit); end; architecture r of l is begin end;"}});
    QTest::keyClick(&w, Qt::Key_F5);
    QCOMPARE(w.crumbs(), QStringLiteral("m"));
    QTemporaryDir e;
    w.load(tmpProject(e, {{"a.vhd", "entity b is port (a : in bit); end; architecture r of b is begin end; entity a is port (a : in bit); end; architecture r of a is begin end;"}}));
    w.findChild<QInputDialog*>()->reject();
    QTRY_VERIFY(w.findChild<QInputDialog*>() == nullptr);
    w.reload();
    auto* dlg = w.findChild<QInputDialog*>();
    QVERIFY(dlg);
    Q_EMIT dlg->textValueSelected(QStringLiteral("b"));
    dlg->reject();
    QTRY_VERIFY(w.findChild<QInputDialog*>() == nullptr);
    w.reload();
    QVERIFY(w.findChild<QInputDialog*>() == nullptr);
    QCOMPARE(w.level().ent, w.design().find("b"));
  }
  void watch() {
    MainWindow w;
    QSignalSpy spy(&w, &MainWindow::loaded);
    QTemporaryDir d;
    const char* one = "entity a is port (x : in bit); end; architecture r of a is begin end;";
    const char* two = "entity a is port (x, y : in bit); end; architecture r of a is begin end;";
    w.load(tmpProject(d, {{"a.vhd", one}}));
    QCOMPARE(spy.count(), 1);
    tmpProject(d, {{"a.vhd", two}});
    QTRY_COMPARE(w.level().ports.size(), std::size_t(2));
    QCOMPARE(spy.count(), 2);
    tmpProject(d, {{"b.vhd", "entity b is end;"}});
    QTRY_VERIFY(w.design().find("b") >= 0);
    QCOMPARE(spy.count(), 3);
    tmpProject(d, {{"a.vhd", one}, {"b.vhd", "entity b is port (q : in bit); end;"}});
    QTRY_COMPARE(spy.count(), 4);
    QTest::qWait(600);
    QCOMPARE(spy.count(), 4);
    QCOMPARE(w.level().ports.size(), std::size_t(1));
    QTemporaryDir f;
    tmpProject(f, {{"c.vhd", one}});
    w.load(f.filePath(QStringLiteral("c.vhd")));
    QCOMPARE(w.level().ports.size(), std::size_t(1));
    tmpProject(f, {{"c.vhd", two}});
    QTRY_COMPARE(w.level().ports.size(), std::size_t(2));
  }
  void start() {
    MainWindow w;
    QCOMPARE(w.windowTitle(), QStringLiteral("Nymbolator"));
    w.start({QStringLiteral("nymbolator")});
    QCOMPARE(w.level().ent, -1);
    w.start({QStringLiteral("nymbolator"), QStringLiteral(VV_FIXTURE)});
    QCOMPARE(w.level().ent, w.design().find("top"));
  }
  void exportAction() {
    MainWindow w;
    w.show();
    auto* a = w.findChild<QAction*>(QStringLiteral("export"));
    QVERIFY(a && !a->isEnabled());
    QCOMPARE(a->shortcut(), QKeySequence(QStringLiteral("Ctrl+E")));
    w.load(QStringLiteral(VV_FIXTURE));
    QVERIFY(a->isEnabled());
    QTemporaryDir d;
    a->trigger();
    auto* fd = w.findChild<QFileDialog*>();
    QVERIFY(fd && fd->acceptMode() == QFileDialog::AcceptSave);
    QCOMPARE(fd->defaultSuffix(), QStringLiteral("png"));
    QCOMPARE(fd->nameFilters(), QStringList({QStringLiteral("PNG (*.png)"), QStringLiteral("PDF (*.pdf)")}));
    const QString ok = d.filePath(QStringLiteral("top.png"));
    Q_EMIT fd->fileSelected(ok);
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("exported to ") + ok);
    QVERIFY(QFileInfo::exists(ok));
    fd->reject();
    QTRY_VERIFY(w.findChild<QFileDialog*>() == nullptr);
    a->trigger();
    fd = w.findChild<QFileDialog*>();
    const QString bad = d.filePath(QStringLiteral("no/top.png"));
    Q_EMIT fd->fileSelected(bad);
    QCOMPARE(w.statusBar()->currentMessage(), QStringLiteral("could not export ") + bad);
    fd->reject();
    QTRY_VERIFY(w.findChild<QFileDialog*>() == nullptr);
    QTemporaryDir e;
    w.load(tmpProject(e, {{"a.vhd", "entity b is port (a : in bit); end; entity a is port (a : in bit); end;"}}));
    w.findChild<QInputDialog*>()->reject();
    QVERIFY(!a->isEnabled());
  }
  void codePanel() {
    MainWindow w;
    w.resize(1400, 800);
    w.show();
    auto* c = w.findChild<QPlainTextEdit*>(QStringLiteral("code"));
    QVERIFY(c && c->isReadOnly() && c->toPlainText().isEmpty());
    const auto line = [&] { return c->textCursor().blockNumber() + 1; };
    w.load(QStringLiteral(VV_FIXTURE));
    QFile top(QStringLiteral(VV_FIXTURE "/top.vhd"));
    QVERIFY(top.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(top.readAll());
    QTRY_COMPARE(c->toPlainText(), text);
    QTRY_COMPARE(line(), 32);
    QVERIFY(c->extraSelections().isEmpty());
    int cfg = 0;
    while (w.level().blocks[cfg].label != "ov7670_configuration : ov7670_configuration") ++cfg;
    w.view()->select(cfg);
    QTRY_COMPARE(line(), 153);
    QCOMPARE(c->extraSelections().size(), 1);
    int lg = 0;
    while (w.level().blocks[lg].kind != vv::BlockKind::Logic) ++lg;
    w.view()->select(lg);
    const vv::Project& p = *w.design().p;
    QTRY_COMPARE(line(), static_cast<int>(p.files[p.ast.archs[w.level().arch].file].lines.line(w.level().blocks[lg].logic->off)));
    const int at = line();
    w.view()->selectNet(0);
    w.view()->select(-1);
    QTest::qWait(20);
    QCOMPARE(line(), at);
    QCOMPARE(c->extraSelections().size(), 1);
    w.enter(cfg);
    QTRY_VERIFY(c->toPlainText().contains(QStringLiteral("ARCHITECTURE Behavioral OF ov7670_configuration")));
    QTRY_COMPARE(line(), 22);
    QVERIFY(c->extraSelections().isEmpty());
    w.back();
    QTRY_COMPARE(line(), 32);
    w.load(QStringLiteral(VV_STRESS));
    int g = 0;
    while (w.level().blocks[g].kind != vv::BlockKind::Group) ++g;
    w.view()->select(g);
    QTRY_VERIFY(c->textCursor().block().text().trimmed().startsWith(QStringLiteral("stages : for")));
    QTemporaryDir e;
    w.load(tmpProject(e, {{"a.vhd", "entity b is port (a : in bit); end; entity a is port (a : in bit); end;"}}));
    w.findChild<QInputDialog*>()->reject();
    QTest::qWait(20);
    QVERIFY(c->toPlainText().isEmpty());
    QTemporaryDir f;
    w.load(tmpProject(f, {{"a.vhd", "-- x\n\nentity t is port (a : in bit); end;"}}));
    QTRY_COMPARE(line(), 3);
  }
  void codeColors() {
    MainWindow w;
    w.show();
    auto* c = w.findChild<QPlainTextEdit*>(QStringLiteral("code"));
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "ENTITY t is -- nota \"x\"\nport (a : in bit_vector(16#F# downto 0) := x\"0F\"; \xc3\xb1 b : in bit := '1'); end;"}}));
    QTRY_VERIFY(!c->toPlainText().isEmpty());
    const auto color = [&](int line, const char* at) {
      const QTextBlock b = c->document()->findBlockByNumber(line);
      const int col = static_cast<int>(b.text().indexOf(QString::fromUtf8(at)));
      for (const auto& r : b.layout()->formats())
        if (col >= r.start && col < r.start + r.length) return r.format.foreground().color().rgb() & 0xFFFFFFU;
      return 0U;
    };
    const auto check = [&] {
      const auto& t = vv::pal::current();
      QCOMPARE(color(0, "ENTITY"), t.keyword);
      QCOMPARE(color(0, "is"), t.keyword);
      QCOMPARE(color(0, "t "), 0U);
      QCOMPARE(color(0, "-- nota"), t.comment);
      QCOMPARE(color(0, "\"x\""), t.comment);
      QCOMPARE(color(1, "16#F#"), t.literal);
      QCOMPARE(color(1, "x\"0F\""), t.literal);
      QCOMPARE(color(1, "'1'"), t.literal);
      QCOMPARE(color(1, "downto"), t.keyword);
      QCOMPARE(color(1, "bit_vector"), 0U);
      QCOMPARE(color(1, "b :"), 0U);
    };
    check();
    auto* th = w.findChild<QComboBox*>(QStringLiteral("theme"));
    th->setCurrentIndex(2);
    Q_EMIT th->activated(2);
    check();
    th->setCurrentIndex(0);
    Q_EMIT th->activated(0);
  }
  void docks() {
    const QString conf = qEnvironmentVariable("XDG_CONFIG_HOME") + QStringLiteral("/nymbolator/nymbolator.conf");
    QFile::remove(conf);
    {
      MainWindow w;
      w.show();
      auto* tree = w.findChild<QDockWidget*>(QStringLiteral("Hierarchy"));
      auto* info = w.findChild<QDockWidget*>(QStringLiteral("Details"));
      auto* code = w.findChild<QDockWidget*>(QStringLiteral("Code"));
      QVERIFY(tree && info && code);
      QCOMPARE(tree->widget(), w.tree());
      QCOMPARE(code->widget()->objectName(), QStringLiteral("code"));
      QCOMPARE(w.dockWidgetArea(tree), Qt::LeftDockWidgetArea);
      QCOMPARE(w.dockWidgetArea(info), Qt::RightDockWidgetArea);
      QCOMPARE(w.dockWidgetArea(code), Qt::RightDockWidgetArea);
      QVERIFY(info->geometry().bottom() < code->geometry().top());
      std::unique_ptr<QMenu> menu(w.createPopupMenu());
      const QList<QAction*> acts = menu->actions();
      QVERIFY(std::any_of(acts.begin(), acts.end(), [](QAction* a) { return a->text() == QStringLiteral("Code"); }));
      w.addDockWidget(Qt::LeftDockWidgetArea, code);
      info->close();
      w.close();
    }
    MainWindow w;
    w.show();
    QCOMPARE(w.dockWidgetArea(w.findChild<QDockWidget*>(QStringLiteral("Code"))), Qt::LeftDockWidgetArea);
    QVERIFY(w.findChild<QDockWidget*>(QStringLiteral("Details"))->isHidden());
    w.close();
    QFile::remove(conf);
  }
  void hierarchyTree() {
    MainWindow w;
    w.resize(1400, 800);
    w.show();
    w.load(QStringLiteral(VV_FIXTURE));
    QTreeWidget* t = w.tree();
    QCOMPARE(t->topLevelItemCount(), 1);
    QTreeWidgetItem* root = t->topLevelItem(0);
    QCOMPARE(root->text(0), QStringLiteral("top"));
    QCOMPARE(root->childCount(), 9);
    QTreeWidgetItem* sseg = root->child(2);
    QCOMPARE(sseg->text(0), QStringLiteral("SSEG_CONTROLLER : sseg_controller"));
    QCOMPARE(sseg->childCount(), 3);
    QCOMPARE(root->child(0)->childCount(), 0);
    QCOMPARE(t->currentItem(), root);
    QTreeWidgetItem* i2c = root->child(3)->child(1);
    QCOMPARE(i2c->text(0), QStringLiteral("i2c_master : i2c_master"));
    Q_EMIT t->itemClicked(i2c, 0);
    QCOMPARE(w.crumbs(), QStringLiteral("<a href=\"0\">top</a> / ov7670_configuration"));
    QCOMPARE(w.level().blocks[w.view()->selected()].name(), std::string("i2c_master"));
    QCOMPARE(t->currentItem(), root->child(3));
    Q_EMIT t->itemActivated(i2c, 0);
    QCOMPARE(w.level().ent, w.design().find("i2c_master"));
    QCOMPARE(t->currentItem(), i2c);
    w.back();
    QCOMPARE(t->currentItem(), root->child(3));
    Q_EMIT t->itemActivated(root->child(0), 0);
    QCOMPARE(w.level().ent, w.design().find("top"));
    QCOMPARE(w.view()->selected(), 0);
    Q_EMIT t->itemClicked(root, 0);
    QCOMPARE(w.crumbs(), QStringLiteral("top"));
    QCOMPARE(t->currentItem(), root);
    w.enter(2);
    QCOMPARE(t->currentItem(), sseg);
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity p is port (a : in bit); end; architecture r of p is begin u : entity work.q port map (a); end;\n"
                                    "entity q is port (a : in bit); end; architecture r of q is begin v : entity work.p port map (a); g : for i in 0 to 1 generate x : entity work.q port map (a); end generate; end;\n"
                                    "entity t is port (a : in bit); end; architecture r of t is begin w : entity work.p port map (a); end;"}}));
    root = t->topLevelItem(0);
    QCOMPARE(root->text(0), QStringLiteral("t"));
    QTreeWidgetItem* q = root->child(0)->child(0);
    QCOMPARE(q->childCount(), 2);
    QCOMPARE(q->child(0)->childCount(), 0);
    QCOMPARE(q->child(1)->childCount(), 1);
    QCOMPARE(q->child(1)->child(0)->childCount(), 0);
    QTemporaryDir e;
    w.load(tmpProject(e, {{"b.vhd", "entity b is port (a : in bit); end; entity c is port (a : in bit); end;"}}));
    w.findChild<QInputDialog*>()->reject();
    QCOMPARE(t->topLevelItemCount(), 0);
  }
  void topSelector() {
    MainWindow w;
    w.show();
    auto* combo = w.findChild<QComboBox*>(QStringLiteral("tops"));
    QVERIFY(combo && combo->count() == 0);
    w.load(QStringLiteral(VV_FIXTURE));
    QCOMPARE(combo->count(), 11);
    QCOMPARE(combo->currentText(), QStringLiteral("top"));
    QCOMPARE(combo->itemText(1), QStringLiteral("sccb_master"));
    QVERIFY(combo->itemText(2).isEmpty());
    QCOMPARE(combo->itemText(3), QStringLiteral("axi_block_ram_tb"));
    QCOMPARE(combo->findText(QStringLiteral("vga_testpattern")), -1);
    w.enter(2);
    w.view()->select(0);
    Q_EMIT combo->activated(1);
    QCOMPARE(w.level().ent, w.design().find("sccb_master"));
    QCOMPARE(w.crumbs(), QStringLiteral("sccb_master"));
    QCOMPARE(combo->currentText(), QStringLiteral("sccb_master"));
    QVERIFY(w.details().isEmpty());
    w.back();
    QCOMPARE(w.level().ent, w.design().find("sccb_master"));
    const int tb = combo->findText(QStringLiteral("vga_testpattern_tb"));
    Q_EMIT combo->activated(tb);
    QCOMPARE(w.level().ent, w.design().find("vga_testpattern_tb"));
    QCOMPARE(w.level().blocks.size(), std::size_t(1 + 2));
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity b is port (a : in bit); end; entity a is port (a : in bit); end;"}}));
    QCOMPARE(combo->count(), 2);
    QCOMPARE(combo->currentIndex(), -1);
    Q_EMIT w.findChild<QInputDialog*>()->textValueSelected(QStringLiteral("b"));
    QCOMPARE(combo->currentText(), QStringLiteral("b"));
    QTemporaryDir only;
    w.load(tmpProject(only, {{"t.vhd", "entity t is end; architecture r of t is begin end;"}}));
    QCOMPARE(combo->count(), 1);
    QCOMPARE(combo->currentText(), QStringLiteral("t"));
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
  void folding() {
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QTemporaryDir d;
    std::string src = "entity l is port (a : in bit; b : out bit); end; architecture r of l is begin b <= a; end;\n"
                      "entity t is port (p : in bit; q : out bit); end;\n"
                      "architecture r of t is signal s0, s1, s2, x0, x1, x2, x3, x4, x5, x6, x7, x8, x9, xa, xb, xc, xd : bit; begin\n"
                      "g : for i in 0 to 1 generate u : entity work.l port map (a => p, b => s0);\n"
                      "  h : if true generate deep : entity work.l port map (a => s0, b => s1); end generate; end generate;\n"
                      "e : if true generate m : entity work.l port map (a => s1, b => s2); end generate;\n"
                      "k : entity work.l port map (a => s2, b => q);\n"
                      "x0 <= p; x1 <= x0; x2 <= x1; x3 <= x2; x4 <= x3; x5 <= x4; x6 <= x5; x7 <= x6; x8 <= x7; x9 <= x8; xa <= x9; xb <= xa; xc <= xb; xd <= xc;\n"
                      "end;";
    w.load(tmpProject(d, {{"a.vhd", src.c_str()}}));
    w.setTop(w.design().find("t"));
    const auto at = [&](const char* n) {
      const auto& bs = w.level().blocks;
      return static_cast<int>(std::find_if(bs.begin(), bs.end(), [&](const vv::Block& b) { return b.label.rfind(std::string(n) + ":", 0) == 0 || b.name() == n; }) - bs.begin());
    };
    const auto shown = [&](const char* n) { return w.view()->geometry().boxes[at(n)].w > 0; };
    DiagramView* v = w.view();
    QVERIFY(w.level().blocks.size() > 20);
    QVERIFY(shown("g") && shown("e") && shown("k") && !shown("u") && !shown("h") && !shown("deep") && !shown("m"));
    w.enter(at("g"));
    QVERIFY(shown("u") && shown("h") && !shown("deep"));
    QCOMPARE(v->selected(), at("g"));
    w.enter(at("g"));
    QVERIFY(!shown("u"));
    v->select(at("e"));
    QTest::keyClick(v, Qt::Key_Return);
    QVERIFY(shown("m"));
    const auto& re = v->geometry().boxes[at("e")];
    QTest::mouseDClick(v, Qt::LeftButton, {}, v->view().map(QPoint(re.x + 3, re.y + 3)));
    QVERIFY(!shown("m"));
    v->select(at("g"));
    QVERIFY(w.details().startsWith(QStringLiteral("<b>g: for i in 0 to 1</b>")));
    for (int n = 0; n < static_cast<int>(w.level().nets.size()); ++n)
      if (w.level().nets[n].name == "s1") v->selectNet(n);
    QVERIFY(w.details().contains(QStringLiteral("deep")) && w.details().contains(QStringLiteral("<td>m</td>")));
    w.enter(at("g"));
    w.enter(at("k"));
    w.back();
    QVERIFY(!shown("u"));
    auto* find = w.findChild<QLineEdit*>(QStringLiteral("find"));
    find->setText(QStringLiteral("deep"));
    QTest::keyClick(find, Qt::Key_Return);
    QVERIFY(shown("deep") && shown("u"));
    QCOMPARE(v->selected(), at("deep"));
    QTest::keyClick(find, Qt::Key_Return);
    QCOMPARE(v->selected(), at("deep"));
    w.setTop(w.design().find("t"));
    QVERIFY(!shown("deep"));
    for (QTreeWidgetItemIterator it(w.tree()); *it; ++it)
      if ((*it)->text(0).startsWith(QStringLiteral("deep"))) Q_EMIT w.tree()->itemClicked(*it, 0);
    QVERIFY(shown("deep"));
    QCOMPARE(v->selected(), at("deep"));
  }
  void english() {
    MainWindow w;
    w.show();
    QStringList seen;
    const auto grab = [&] {
      for (auto* l : w.findChildren<QLabel*>()) seen << l->text();
      for (auto* a : w.findChildren<QAction*>()) seen << a->text() << a->toolTip();
      for (auto* k : w.findChildren<QDockWidget*>()) seen << k->windowTitle();
      for (auto* e : w.findChildren<QLineEdit*>()) seen << e->placeholderText();
      for (auto* dl : w.findChildren<QDialog*>()) seen << dl->windowTitle();
      for (auto* i : w.findChildren<QInputDialog*>()) seen << i->labelText();
      seen << w.windowTitle() << w.statusBar()->currentMessage() << w.details();
    };
    for (int i = 0; i < static_cast<int>(vv::pal::builtins().size()); ++i) seen << w.findChild<QComboBox*>(QStringLiteral("theme"))->itemText(i);
    QTemporaryDir d;
    w.load(tmpProject(d, {{"a.vhd", "entity l is generic (n : natural := 1); port (a : in bit; b : out bit); end; architecture r of l is begin b <= a; end;\n"
                                    "entity t is port (clk, x : in bit; y : out bit; z : inout bit); end;\n"
                                    "architecture r of t is type st is (A, B); signal cur, nxt : st; signal s : bit; begin\n"
                                    "u : entity work.l port map (a => x, b => s, q => x); v : ghost port map (p => s);\n"
                                    "comb : process (cur, x) begin case cur is when A => nxt <= B; when others => nxt <= A; end case; end process;\n"
                                    "seq : process (clk) begin if rising_edge(clk) then cur <= nxt; end if; end process;\n"
                                    "y <= s; z <= s; end;\n"
                                    "entity t2 is port (k : in bit); end; architecture r of t2 is begin end; entity t2 is end; @"}}));
    if (auto* dlg = w.findChild<QInputDialog*>()) {
      grab();
      Q_EMIT dlg->textValueSelected(QStringLiteral("t"));
      dlg->reject();
    }
    grab();
    for (int b = 0; b < static_cast<int>(w.level().blocks.size()); ++b) {
      w.view()->select(b);
      grab();
    }
    for (int n = 0; n < static_cast<int>(w.level().nets.size()); ++n) {
      w.view()->selectNet(n);
      grab();
    }
    const auto& bs = w.level().blocks;
    w.enter(static_cast<int>(std::find_if(bs.begin(), bs.end(), [](const vv::Block& b) { return b.name() == "comb"; }) - bs.begin()));
    for (int b = 0; b < static_cast<int>(w.level().blocks.size()); ++b) {
      w.view()->select(b);
      grab();
    }
    auto* find = w.findChild<QLineEdit*>(QStringLiteral("find"));
    for (const char* q : {"zzz", "cur"}) {
      find->setText(QString::fromLatin1(q));
      QTest::keyClick(find, Qt::Key_Return);
      grab();
      QTest::keyClick(find, Qt::Key_Return, Qt::ShiftModifier);
      grab();
    }
    for (const char* a : {"openFolder", "openFile", "export"}) {
      w.findChild<QAction*>(QString::fromLatin1(a))->trigger();
      grab();
      for (auto* fd : w.findChildren<QFileDialog*>()) fd->reject();
      QTRY_VERIFY(w.findChild<QFileDialog*>() == nullptr);
    }
    const QRegularExpression spanish(QStringLiteral("[áéíóúñ¿¡]|\\b(de|del|sin|más|ninguno|ninguna|Abrir|Buscar|Tema|Red|Bloque|Puertos|avisos|Nivel|Fuente|Lee|Escribe|Estado|Exportar|Ajustar|Cables)\\b"),
                                   QRegularExpression::CaseInsensitiveOption);
    QVERIFY(seen.size() > 100);
    for (const auto& s : seen) QVERIFY2(!spanish.match(s).hasMatch(), qPrintable(s));
  }
};

QTEST_MAIN(TWindow)
#include "t_window.moc"

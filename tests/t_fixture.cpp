#include "geometry_checks.hpp"
#include "layout.hpp"
#include <QCryptographicHash>
#include <QDirIterator>
#include <QtTest>
#include <algorithm>
#include <map>

namespace {
std::string s(std::string_view v) { return std::string(v); }
std::string low(std::string_view v) {
  std::string r(v);
  std::transform(r.begin(), r.end(), r.begin(), vv::lower);
  return r;
}
int tw(std::string_view t) { return static_cast<int>(t.size()) * 7; }
const vv::TextMetrics metrics{tw, 14};
const char* cls(vv::AssocKind k) {
  static constexpr std::array<const char*, 4> names{"resolved", "partial", "open", "expr"};
  return names[static_cast<int>(k)];
}

struct Loaded {
  vv::Project p = vv::loadProject(VV_FIXTURE);
  vv::Design d = vv::elaborate(p);
};

void tree(const vv::Design& d, const vv::Bind& b, int depth, std::string& out) {
  const vv::Level l = vv::buildLevel(d, b);
  for (const auto& k : l.blocks) {
    if (k.kind == vv::BlockKind::Logic) continue;
    out += std::string(static_cast<std::size_t>(depth) * 2, ' ') + k.label;
    if (k.kind == vv::BlockKind::BlackBox) {
      out += " [caja negra";
      if (k.bind.ip) out += " " + s(k.bind.ip->vendor) + ":" + s(k.bind.ip->library) + ":" + s(k.bind.ip->ipName) + ":" + s(k.bind.ip->version) + " " + std::to_string(k.bind.ip->params.size());
      out += "]";
    }
    out += "\n";
    if (k.enterable()) tree(d, k.bind, depth + 1, out);
  }
}

std::map<QString, QByteArray> snapshot() {
  std::map<QString, QByteArray> m;
  QDirIterator it(QStringLiteral(VV_FIXTURE), QDir::Files, QDirIterator::Subdirectories);
  while (it.hasNext()) {
    QFile f(it.next());
    if (!f.open(QIODevice::ReadOnly)) return {};
    m[f.fileName()] = QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256) + QFileInfo(f).lastModified().toString(Qt::ISODateWithMs).toUtf8();
  }
  return m;
}
}

class TFixture : public QObject {
  Q_OBJECT
private slots:
  void candidates() {
    const Loaded x;
    const auto name = [&](int e) { return s(x.p.ast.entities[e].name); };
    QCOMPARE(name(x.d.top), std::string("top"));
    QCOMPARE(x.d.proposed.size(), std::size_t(2));
    QCOMPARE(name(x.d.proposed[1]), std::string("sccb_master"));
    std::vector<std::string> tbs;
    for (const int e : x.d.testbenches) tbs.push_back(name(e));
    QCOMPARE(tbs, (std::vector<std::string>{"axi_block_ram_tb", "blk_mem_axi_tb", "blk_mem_gen_tb", "dual_port_bram_tb", "ov7670_capture_tb",
                                            "vga_clk_tb", "vga_controller_tb", "vga_testpattern_tb"}));
    for (const int e : x.d.proposed) QVERIFY(!x.p.ast.entities[e].ports.empty());
  }
  void hierarchy() {
    const Loaded x;
    std::string out = "top\n";
    tree(x.d, x.d.root(x.d.top), 1, out);
    QCOMPARE(QString::fromStdString(out), QStringLiteral(
                                              "top\n"
                                              "  xclk_pll : clk_generator [caja negra xilinx.com:ip:clk_wiz:6.0 15]\n"
                                              "  vga_pll : vga_clk_gen [caja negra xilinx.com:ip:clk_wiz:6.0 6]\n"
                                              "  SSEG_CONTROLLER : sseg_controller\n"
                                              "    hex_decoder1 : hex_decoder\n"
                                              "    hex_decoder2 : hex_decoder\n"
                                              "    chip_select_gen : sseg_cs_generator\n"
                                              "  ov7670_configuration : ov7670_configuration\n"
                                              "    ov7670_fsm : ov7670_fsm\n"
                                              "    i2c_master : i2c_master\n"
                                              "  frame_buffer : blk_mem_gen_1 [caja negra xilinx.com:ip:blk_mem_gen:8.4 12]\n"
                                              "  ov7670_capture : ov7670_capture\n"
                                              "  EDGE_DETECT : debounce\n"
                                              "  UART_TX : uart_tx_own\n"
                                              "  vga_controller : vga_controller\n"));
  }
  void connections() {
    const Loaded x;
    QFile ref(QStringLiteral(VV_FIXTURE "/../../../ov7670_connections.txt"));
    QVERIFY(ref.open(QIODevice::ReadOnly));
    QStringList want = QString::fromUtf8(ref.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QStringList got;
    for (const int e : x.d.byName) {
      if (x.d.defaultArch(e) < 0) continue;
      const vv::Level l = vv::buildLevel(x.d, x.d.root(e));
      for (const bool wires : {false, true}) {
        const vv::Geometry g = vv::layout(l, metrics, wires);
        const std::string name = s(x.p.ast.entities[e].name) + (wires ? " (cables):\n" : ":\n");
        QVERIFY2(chk::overlaps(g).empty(), (name + chk::join(chk::overlaps(g))).c_str());
        QVERIFY2(chk::intoBoxes(g, l).empty(), (name + chk::join(chk::intoBoxes(g, l))).c_str());
        QVERIFY2(chk::collinear(g).empty(), (name + chk::join(chk::collinear(g))).c_str());
        QVERIFY2(chk::junctions(g).empty(), (name + chk::join(chk::junctions(g))).c_str());
        QVERIFY2(chk::pinsReached(g, l).empty(), (name + chk::join(chk::pinsReached(g, l))).c_str());
      }
      for (const auto& net : l.nets) {
        for (const auto& end : net.ends) {
          if (end.block < 0 || l.blocks[end.block].kind == vv::BlockKind::Logic) continue;
          const auto& k = l.blocks[end.block];
          got << QString::fromStdString(low(x.p.ast.entities[e].name) + "|" + s(k.inst->label) + "|" + low(k.pins[end.pin].name) + "|" + s(end.text) + "|" + cls(end.kind));
        }
      }
    }
    for (auto& w : want) {
      auto f = w.split(QLatin1Char('|'));
      f[2] = f[2].toLower();
      w = f.join(QLatin1Char('|'));
    }
    want.sort();
    got.sort();
    QCOMPARE(got.size(), 246);
    QCOMPARE(got, want);
  }
  void globalTop() {
    const Loaded x;
    const vv::Level l = vv::buildLevel(x.d, x.d.root(x.d.top));
    const auto length = [](const vv::Geometry& g) {
      long n = 0;
      for (const auto& s : g.segs) n += std::abs(s.b.x - s.a.x) + std::abs(s.b.y - s.a.y);
      return n;
    };
    const long stubs = length(vv::layout(l, metrics));
    const long wires = length(vv::layout(l, metrics, true));
    QVERIFY2(stubs * 5 <= wires * 4, (std::to_string(stubs) + " / " + std::to_string(wires)).c_str());
  }
  void largeFont() {
    const Loaded x;
    const vv::TextMetrics big{[](std::string_view t) { return static_cast<int>(t.size()) * 9; }, 19};
    for (const int e : x.d.byName) {
      if (x.d.defaultArch(e) < 0) continue;
      const vv::Level l = vv::buildLevel(x.d, x.d.root(e));
      for (const bool wires : {false, true}) {
        const vv::Geometry g = vv::layout(l, big, wires);
        const std::string all = chk::join(chk::overlaps(g)) + chk::join(chk::intoBoxes(g, l)) + chk::join(chk::collinear(g)) + chk::join(chk::junctions(g)) +
                                chk::join(chk::pinsReached(g, l));
        QVERIFY2(all.empty(), (s(x.p.ast.entities[e].name) + ":\n" + all).c_str());
      }
    }
  }
  void deterministic() {
    const Loaded a;
    const Loaded b;
    for (const int e : a.d.byName) {
      if (a.d.defaultArch(e) < 0) continue;
      QVERIFY(vv::layout(vv::buildLevel(a.d, a.d.root(e)), metrics) == vv::layout(vv::buildLevel(b.d, b.d.root(e)), metrics));
    }
  }
  void readOnly() {
    const auto before = snapshot();
    QVERIFY(before.size() > 20);
    {
      const Loaded x;
      for (const int e : x.d.byName) vv::layout(vv::buildLevel(x.d, x.d.root(e)), metrics);
    }
    QVERIFY(snapshot() == before);
  }
};

QTEST_GUILESS_MAIN(TFixture)
#include "t_fixture.moc"

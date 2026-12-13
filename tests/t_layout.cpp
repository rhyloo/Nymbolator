#include "geometry_checks.hpp"
#include "layout.hpp"
#include <QtTest>

using vv::Dir;
using vv::LabelKind;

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
int tw(std::string_view s) { return static_cast<int>(s.size()) * 7; }
const vv::TextMetrics metrics{tw, 14};
const vv::Ip ip;

vv::Level chain() {
  vv::Level l;
  l.ports = {pin("a", Dir::In), pin("z", Dir::Out, true), pin("io", Dir::Inout), pin("bf", Dir::Buffer), pin("b", Dir::In), pin("io2", Dir::Inout)};
  l.blocks.push_back(blk("A : a", {pin("i", Dir::In), pin("o", Dir::Out, true), pin("io", Dir::Inout), pin("i2", Dir::In), pin("x", Dir::Unknown)}));
  l.blocks.push_back(blk("B : b", {pin("i", Dir::In, true), pin("o", Dir::Out), pin("io", Dir::Inout)}, -1, vv::BlockKind::BlackBox));
  l.blocks[1].bind.ip = &ip;
  l.blocks.push_back(blk("C : c", {pin("i", Dir::In), pin("o", Dir::Buffer), pin("io", Dir::Inout), pin("i2", Dir::In), pin("o2", Dir::Out)}));
  l.blocks.push_back(blk("F : f", {pin("d", Dir::In)}));
  l.blocks.push_back(blk("g: for i in 0 to 1", {}, -1, vv::BlockKind::Group));
  l.blocks.push_back(blk("D : d", {pin("i", Dir::In), pin("q", Dir::Out)}, 4));
  l.blocks.push_back(blk("h: if x", {}, 4, vv::BlockKind::Group));
  l.blocks.push_back(blk("E : e", {pin("i", Dir::In)}, 6));
  l.nets = {{"a", {end(-1, 0), end(0, 0)}},
            {"n1", {end(1, 0, vv::AssocKind::Partial, "n1(3 downto 0)"), end(0, 1), end(5, 0), end(7, 0)}},
            {"n2", {end(1, 1), end(2, 0)}},
            {"z", {end(2, 1), end(-1, 1)}},
            {"io", {end(2, 2), end(-1, 2)}},
            {"back", {end(2, 4), end(0, 3)}},
            {"skip", {end(0, 1), end(2, 3)}},
            {"bus", {end(0, 2), end(1, 2)}},
            {"bf", {end(2, 1), end(-1, 3)}},
            {"q", {end(0, 4), end(-1, 4)}},
            {{}, {end(1, 2, vv::AssocKind::Open, "open")}},
            {{}, {end(5, 1, vv::AssocKind::Expr, "'0'")}},
            {"lonely", {end(2, 2, vv::AssocKind::Partial, "lonely(0)")}},
            {"multi", {end(1, 1, vv::AssocKind::Partial, "multi(0)"), end(2, 4)}},
            {"dup", {end(3, 0, vv::AssocKind::Partial, "dup(0)"), end(3, 0, vv::AssocKind::Partial, "dup(1)")}},
            {"io2", {end(0, 2), end(-1, 5)}}};
  return l;
}

void valid(const vv::Geometry& g, const vv::Level& l) {
  QVERIFY2(chk::overlaps(g).empty(), chk::join(chk::overlaps(g)).c_str());
  QVERIFY2(chk::intoBoxes(g, l).empty(), chk::join(chk::intoBoxes(g, l)).c_str());
  QVERIFY2(chk::collinear(g).empty(), chk::join(chk::collinear(g)).c_str());
  QVERIFY2(chk::junctions(g).empty(), chk::join(chk::junctions(g)).c_str());
  QVERIFY2(chk::pinsReached(g, l).empty(), chk::join(chk::pinsReached(g, l)).c_str());
}

const vv::Label* find(const vv::Geometry& g, std::string_view text, LabelKind k) {
  const auto it = std::find_if(g.labels.begin(), g.labels.end(), [&](const vv::Label& x) { return x.text == text && x.kind == k; });
  return it == g.labels.end() ? nullptr : &*it;
}

std::size_t segsOf(const vv::Geometry& g, int net) {
  return static_cast<std::size_t>(std::count_if(g.segs.begin(), g.segs.end(), [&](const vv::Seg& s) { return s.net == net; }));
}
}

class TLayout : public QObject {
  Q_OBJECT
private slots:
  void chainLayers() {
    const vv::Level l = chain();
    const vv::Geometry g = vv::layout(l, metrics);
    valid(g, l);
    QCOMPARE(g.boxes.size(), std::size_t(8));
    QVERIFY(g.boxes[0].x < g.boxes[1].x);
    QVERIFY(g.boxes[1].x < g.boxes[2].x);
    QCOMPARE(g.boxes[4].x, g.boxes[1].x);
    QVERIFY(g.boxes[4].contains({g.boxes[5].x, g.boxes[5].y}));
    QVERIFY(g.boxes[6].contains({g.boxes[7].x, g.boxes[7].y}));
    QCOMPARE(g.boxes[3].x, g.boxes[0].x);
    QVERIFY(g.frame.contains({g.boxes[2].x + g.boxes[2].w, g.boxes[2].y}));
    QCOMPARE(g.ports[0].x, g.frame.x);
    QCOMPARE(g.ports[1].x, g.frame.x + g.frame.w);
    QCOMPARE(g.ports[2].y, g.frame.y + g.frame.h);
    QVERIFY(g.ports[5].x > g.ports[2].x);
    QVERIFY(g.portSides[2] == vv::Side::Bottom && g.portSides[3] == vv::Side::Right);
    QCOMPARE(g.pins[0][0].x, g.boxes[0].x);
    QCOMPARE(g.pins[0][1].x, g.boxes[0].x + g.boxes[0].w);
    QVERIFY(g.pinSides[0][4] == vv::Side::Left);
    QVERIFY(find(g, "A", LabelKind::Instance) && find(g, "a", LabelKind::Entity) && find(g, "IP", LabelKind::Ip));
    QVERIFY(find(g, "o [3:0]", LabelKind::Pin) && find(g, "z [3:0]", LabelKind::Port) && find(g, "g: for i in 0 to 1", LabelKind::Group));
    const vv::Label* n1 = find(g, "n1[3:0]", LabelKind::Slice);
    QCOMPARE(n1->net, 1);
    QVERIFY(n1->r.x + n1->r.w < g.pins[1][0].x && n1->r.x + n1->r.w > g.pins[1][0].x - 3 * vv::geo::pad);
    QVERIFY(n1->r.y + n1->r.h <= g.pins[1][0].y && n1->r.y + n1->r.h > g.pins[1][0].y - 3 * vv::geo::pad);
    QVERIFY(find(g, "multi[0]", LabelKind::Slice) && find(g, "dup[0]", LabelKind::Slice) && !find(g, "dup[1]", LabelKind::Slice));
    QVERIFY(find(g, "open", LabelKind::Stub) && find(g, "'0'", LabelKind::Stub) && find(g, "lonely[0]", LabelKind::Stub));
    const auto stub = [&](std::string_view t) {
      const int n = find(g, t, LabelKind::Stub)->net;
      return *std::find_if(g.segs.rbegin(), g.segs.rend(), [&](const vv::Seg& s) { return s.net == n; });
    };
    QVERIFY(stub("open").marked && stub("open").cross);
    QVERIFY(stub("'0'").marked && !stub("'0'").cross && stub("'0'").b.x > stub("'0'").a.x);
    QVERIFY(!stub("lonely[0]").marked && !stub("lonely[0]").bus);
    QVERIFY(std::any_of(g.junctions.begin(), g.junctions.end(), [](const vv::Junction& j) { return j.net == 1; }));
    QCOMPARE(segsOf(g, 14), std::size_t(1));
    QVERIFY(std::any_of(g.segs.begin(), g.segs.end(), [](const vv::Seg& s) { return s.net == 1 && s.bus && s.tick; }));
    QVERIFY(std::none_of(g.labels.begin(), g.labels.end(), [](const vv::Label& x) { return x.kind == LabelKind::Net && x.text == "a"; }));
    QVERIFY(vv::layout(l, metrics) == g);
  }
  void crossings() {
    vv::Level l;
    for (const char* n : {"P : p", "Q : q", "R : r", "S : s"}) l.blocks.push_back(blk(n, {pin("i", Dir::In), pin("o", Dir::Out)}));
    l.nets = {{"ps", {end(0, 1), end(3, 0)}}, {"qr", {end(1, 1), end(2, 0)}}};
    const vv::Geometry g = vv::layout(l, metrics);
    valid(g, l);
    QVERIFY(g.boxes[2].x > g.boxes[0].x);
    QVERIFY(g.boxes[3].y < g.boxes[2].y);
    QVERIFY(g.boxes[0].y < g.boxes[1].y);
  }
  void bufferDrives() {
    vv::Level l;
    l.blocks = {blk("Y : y", {pin("i", Dir::In)}), blk("X : x", {pin("o", Dir::Buffer)})};
    l.nets = {{"n", {end(1, 0), end(0, 0)}}};
    const vv::Geometry g = vv::layout(l, metrics);
    valid(g, l);
    QVERIFY(g.boxes[0].x > g.boxes[1].x);
  }
  void skipLayers() {
    vv::Level l;
    for (const char* n : {"A : a", "B : b", "C : c", "D : d"}) l.blocks.push_back(blk(n, {pin("i", Dir::In), pin("o", Dir::Out)}));
    l.nets = {{"ab", {end(0, 1), end(1, 0)}}, {"bc", {end(1, 1), end(2, 0)}}, {"cd", {end(2, 1), end(3, 0)}}, {"ad", {end(0, 1), end(3, 0)}},
              {"da", {end(3, 1), end(0, 0)}}};
    const vv::Geometry g = vv::layout(l, metrics);
    valid(g, l);
    QVERIFY(g.boxes[0].x < g.boxes[1].x && g.boxes[1].x < g.boxes[2].x && g.boxes[2].x < g.boxes[3].x);
    QVERIFY(segsOf(g, 3) >= 7);
    QVERIFY(segsOf(g, 4) >= 11);
    for (const auto& s : g.segs) {
      if (s.net != 3 || s.a.y != s.b.y) continue;
      for (const auto& r : g.boxes) QVERIFY(s.a.y < r.y || s.a.y > r.y + r.h || std::max(s.a.x, s.b.x) <= r.x || std::min(s.a.x, s.b.x) >= r.x + r.w);
    }
  }
  void sizing() {
    vv::Level l;
    l.blocks = {blk("a_very_long_instance_name : e", {pin("i", Dir::In)}), blk("u : an_extremely_long_entity_name", {pin("i", Dir::In)}),
                blk("v : e", {pin("left_side_long_pin", Dir::In), pin("right_side_long_pin", Dir::Out, true)})};
    const vv::Geometry g = vv::layout(l, metrics);
    valid(g, l);
    QVERIFY(g.boxes[0].w >= tw("a_very_long_instance_name"));
    QVERIFY(g.boxes[1].w >= tw("an_extremely_long_entity_name") + 2 * vv::geo::pad);
    QVERIFY(g.boxes[2].w >= tw("left_side_long_pin") + tw("right_side_long_pin [3:0]") + 2 * (vv::geo::marker + vv::geo::gap));
    const vv::Label* inst = find(g, "a_very_long_instance_name", LabelKind::Instance);
    QVERIFY(inst->r.y + inst->r.h <= g.boxes[0].y);
    const vv::Label* ent = find(g, "an_extremely_long_entity_name", LabelKind::Entity);
    QVERIFY(g.boxes[1].contains({ent->r.x, ent->r.y}) && ent->r.x + ent->r.w <= g.boxes[1].x + g.boxes[1].w);
    vv::Level two;
    two.blocks = {blk("w : e", {pin("a", Dir::In), pin("b", Dir::In)})};
    const vv::Geometry small = vv::layout(two, metrics);
    const vv::Geometry big = vv::layout(two, {tw, 20});
    QVERIFY(small.pins[0][1].y - small.pins[0][0].y >= 14 + 4);
    QVERIFY(big.pins[0][1].y - big.pins[0][0].y >= 20 + 4);
    QVERIFY(big.pins[0][1].y - big.pins[0][0].y > small.pins[0][1].y - small.pins[0][0].y);
  }
  void longTexts() {
    vv::Level l;
    l.blocks = {blk("A : a", {pin("i", Dir::In), pin("o", Dir::Out)}), blk("B : b", {pin("i", Dir::In), pin("o", Dir::Out)})};
    l.nets = {{"n", {end(0, 1), end(1, 0)}},
              {{}, {end(0, 0, vv::AssocKind::Expr, "unsigned(pixel_data_byte_with_a_long_name)")}},
              {{}, {end(1, 1, vv::AssocKind::Open, "open")}},
              {"a_net_name_far_too_long_for_its_only_segment", {end(0, 1), end(1, 0)}}};
    const vv::Geometry g = vv::layout(l, metrics);
    valid(g, l);
    QVERIFY(find(g, "unsigned(pixel_data_byte_with_a_long_name)", LabelKind::Stub));
    QVERIFY(find(g, "n", LabelKind::Net));
    QVERIFY(!find(g, "a_net_name_far_too_long_for_its_only_segment", LabelKind::Net));
    QVERIFY(find(g, "unsigned(pixel_data_byte_with_a_long_name)", LabelKind::Stub)->r.x > g.frame.x);
  }
  void checkOverlaps() {
    vv::Geometry g;
    g.labels = {{{0, 0, 10, 10}, "a"}, {{10, 0, 10, 10}, "b"}, {{0, 10, 10, 10}, "c"}};
    g.segs = {{{0, 20}, {30, 20}, 0}, {{25, 0}, {25, 30}, 1}, {{0, 5}, {0, 30}, 2}};
    QVERIFY2(chk::overlaps(g).empty(), chk::join(chk::overlaps(g)).c_str());
    g.labels.push_back({{5, 5, 10, 10}, "d"});
    g.segs.push_back({{-5, 15}, {3, 15}, 3});
    g.segs.push_back({{5, 25}, {5, 12}, 4});
    const auto v = chk::overlaps(g);
    QCOMPARE(v.size(), std::size_t(5));
    QVERIFY(v[0].find("pisa") != std::string::npos);
  }
  void checkBoxes() {
    vv::Level l;
    l.blocks = {blk("A", {}), blk("G", {}, -1, vv::BlockKind::Group)};
    vv::Geometry g;
    g.boxes = {{10, 10, 20, 20}, {0, 0, 100, 100}};
    g.segs = {{{10, 15}, {0, 15}, 0}, {{40, 0}, {40, 50}, 1}, {{10, 10}, {30, 10}, 2}};
    QVERIFY(chk::intoBoxes(g, l).empty());
    g.segs.push_back({{0, 20}, {11, 20}, 3});
    g.segs.push_back({{20, 0}, {20, 50}, 4});
    QCOMPARE(chk::intoBoxes(g, l).size(), std::size_t(2));
  }
  void checkCollinear() {
    vv::Geometry g;
    g.segs = {{{0, 0}, {10, 0}, 0}, {{10, 0}, {20, 0}, 1}, {{0, 0}, {0, 10}, 2}, {{0, 0}, {10, 0}, 0}, {{5, 5}, {5, 9}, 1}, {{0, 1}, {9, 1}, 3}};
    QVERIFY(chk::collinear(g).empty());
    g.segs.push_back({{8, 0}, {3, 0}, 4});
    g.segs.push_back({{5, 0}, {5, 6}, 5});
    QCOMPARE(chk::collinear(g).size(), std::size_t(3));
  }
  void checkJunctions() {
    vv::Geometry g;
    g.segs = {{{0, 0}, {0, 20}, 0}, {{0, 10}, {10, 10}, 0}, {{-5, 5}, {5, 5}, 1}, {{20, 0}, {30, 0}, 2}, {{30, 0}, {30, 10}, 2}, {{3, 3}, {3, 3}, 3}};
    g.junctions = {{{0, 10}, 0}};
    QVERIFY2(chk::junctions(g).empty(), chk::join(chk::junctions(g)).c_str());
    g.junctions = {{{0, 5}, 0}, {{30, 0}, 2}, {{0, 10}, 0}, {{0, 10}, 0}};
    const auto v = chk::junctions(g);
    QCOMPARE(v.size(), std::size_t(4));
    g.junctions = {};
    QCOMPARE(chk::junctions(g).size(), std::size_t(1));
  }
  void checkPins() {
    vv::Level l;
    l.ports = {pin("a", Dir::In)};
    l.blocks = {blk("A", {pin("i", Dir::In)})};
    l.nets = {{"a", {end(-1, 0), end(0, 0)}}};
    vv::Geometry g;
    g.ports = {{0, 0}};
    g.pins = {{{10, 0}}};
    g.segs = {{{0, 0}, {10, 0}, 0}};
    QVERIFY(chk::pinsReached(g, l).empty());
    g.segs = {{{0, 0}, {5, 0}, 0}, {{5, 0}, {10, 0}, 1}};
    QCOMPARE(chk::pinsReached(g, l).size(), std::size_t(1));
  }
  void equality() {
    vv::Geometry a;
    a.segs = {{{0, 0}, {1, 0}, 0}};
    a.labels = {{{0, 0, 1, 1}, "x"}};
    vv::Geometry b = a;
    QVERIFY(a == b);
    b.labels[0].net = 1;
    QVERIFY(!(a == b));
    b = a;
    b.segs[0].cross = true;
    QVERIFY(!(a == b));
  }
  void rect() {
    const vv::Rect r{10, 10, 5, 5};
    QVERIFY(r.contains({10, 14}));
    QVERIFY(!r.contains({9, 12}));
    QVERIFY(!r.contains({15, 12}));
    QVERIFY(!r.contains({12, 9}));
    QVERIFY(!r.contains({12, 15}));
  }
  void globalNets() {
    const auto net = [](std::string_view n, std::size_t k) { return vv::Net{n, std::vector<vv::End>(k)}; };
    for (const char* n : {"clk", "CLK", "clock", "sys_clk", "pclk", "clk100", "rst", "rst_n", "resetn", "RESET", "sysclock", "a_reset_b"}) QVERIFY2(vv::global(net(n, 3)), n);
    for (const char* n : {"first", "burst", "data", "pixel_data", "", "_"}) QVERIFY2(!vv::global(net(n, 3)), n);
    QVERIFY(!vv::global(net("clk", 2)));
  }
  void globalStubs() {
    vv::Level l;
    l.ports = {pin("clk", Dir::In), pin("sclk", Dir::Out), pin("rst", Dir::Inout)};
    l.blocks = {blk("A : a", {pin("clk", Dir::In), pin("o", Dir::Out), pin("rst", Dir::In), pin("sclk", Dir::Out)}), blk("B : b", {pin("clk", Dir::In), pin("rst", Dir::In), pin("sclk", Dir::In)}),
                blk("C : c", {pin("clk", Dir::In), pin("i", Dir::In), pin("rst", Dir::In)})};
    l.nets = {{"clk", {end(-1, 0), end(0, 0, vv::AssocKind::Resolved, "clk"), end(1, 0, vv::AssocKind::Resolved, "clk"), end(2, 0, vv::AssocKind::Resolved, "clk")}},
              {"d", {end(0, 1), end(2, 1)}},
              {"sclk", {end(0, 3, vv::AssocKind::Resolved, "sclk"), end(1, 2, vv::AssocKind::Resolved, "sclk"), end(-1, 1)}},
              {"rst", {end(-1, 2), end(0, 2, vv::AssocKind::Resolved, "rst"), end(1, 1, vv::AssocKind::Resolved, "rst"), end(2, 2, vv::AssocKind::Resolved, "rst")}}};
    const vv::Geometry g = vv::layout(l, metrics);
    valid(g, l);
    QCOMPARE(segsOf(g, 0), std::size_t{4});
    QCOMPARE(segsOf(g, 2), std::size_t{3});
    QCOMPARE(segsOf(g, 3), std::size_t{4});
    QCOMPARE(std::count_if(g.labels.begin(), g.labels.end(), [](const vv::Label& x) { return x.kind == LabelKind::Stub && x.text == "clk" && x.net == 0; }), 3);
    QCOMPARE(g.boxes[1].x, g.boxes[0].x);
    QVERIFY(g.boxes[2].x > g.boxes[0].x);
    const vv::Geometry w = vv::layout(l, metrics, true);
    valid(w, l);
    QVERIFY(!find(w, "clk", LabelKind::Stub));
    QVERIFY(w.boxes[1].x > w.boxes[0].x);
    QVERIFY(vv::layout(chain(), metrics, true) == vv::layout(chain(), metrics));
  }
  void fsmTag() {
    vv::Level l;
    l.blocks = {blk("comb : process", {pin("x", Dir::In)}, -1, vv::BlockKind::Logic), blk("p : process", {pin("x", Dir::In)}, -1, vv::BlockKind::Logic)};
    l.blocks[0].fsm = true;
    const vv::Geometry g = vv::layout(l, metrics);
    valid(g, l);
    const vv::Label* t = find(g, "FSM", LabelKind::Ip);
    QVERIFY(t && g.boxes[0].contains({t->r.x, t->r.y}));
    QCOMPARE(std::count_if(g.labels.begin(), g.labels.end(), [](const vv::Label& x) { return x.kind == LabelKind::Ip; }), 1);
    QVERIFY(g.boxes[0].w >= tw("process") + tw("FSM") + 3 * vv::geo::pad);
  }
  void hidden() {
    const vv::Level l = chain();
    std::vector<bool> open(l.blocks.size(), true);
    open[6] = false;
    const vv::Level f = vv::fold(l, open);
    QVERIFY(f.blocks[7].hidden && !f.blocks[6].hidden);
    const vv::Geometry g = vv::layout(f, metrics);
    QCOMPARE(g.boxes.size(), l.blocks.size());
    QCOMPARE(g.boxes[7], vv::Rect{});
    QVERIFY(g.pins[7].empty() && g.pinSides[7].empty());
    vv::Level c = f;
    c.blocks.pop_back();
    const vv::Geometry e = vv::layout(c, metrics);
    valid(e, c);
    QVERIFY(std::equal(e.boxes.begin(), e.boxes.end(), g.boxes.begin()));
    QVERIFY(std::equal(e.pins.begin(), e.pins.end(), g.pins.begin()));
    QCOMPARE(g.segs, e.segs);
    QCOMPARE(g.frame, e.frame);
    vv::Level m = f;
    std::swap(m.blocks[0], m.blocks[7]);
    for (auto& n : m.nets)
      for (auto& k : n.ends) k.block = k.block == 0 ? 7 : k.block;
    m.blocks[0].parent = 6;
    const vv::Geometry h = vv::layout(m, metrics);
    QCOMPARE(h.boxes[0], vv::Rect{});
    QVERIFY(h.boxes[7].w > 0 && h.pins[7].size() == m.blocks[7].pins.size());
    const vv::Rect& in = h.boxes[5];
    const vv::Rect& out = h.boxes[4];
    QVERIFY(in.x > out.x && in.y > out.y && in.x + in.w < out.x + out.w && in.y + in.h < out.y + out.h);
  }
  void emptyLevel() {
    vv::Level l;
    l.ports = {pin("x", Dir::In)};
    const vv::Geometry g = vv::layout(l, metrics);
    QVERIFY(g.boxes.empty() && g.segs.empty());
    QVERIFY(g.frame.w > 0 && g.frame.h > 0);
    QVERIFY(!g.frame.contains({0, 0}));
  }
};

QTEST_GUILESS_MAIN(TLayout)
#include "t_layout.moc"

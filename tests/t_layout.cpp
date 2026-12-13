#include "geometry_checks.hpp"
#include "layout.hpp"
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
int tw(std::string_view s) { return static_cast<int>(s.size()) * 7; }

vv::Level chain() {
  vv::Level l;
  l.ports = {pin("a", Dir::In), pin("z", Dir::Out, true), pin("io", Dir::Inout), pin("bf", Dir::Buffer), pin("b", Dir::In)};
  l.blocks.push_back(blk("A : a", {pin("i", Dir::In), pin("o", Dir::Out, true), pin("io", Dir::Inout), pin("i2", Dir::In), pin("x", Dir::Unknown)}));
  l.blocks.push_back(blk("B : b", {pin("i", Dir::In, true), pin("o", Dir::Out), pin("io", Dir::Inout)}));
  l.blocks.push_back(blk("C : c", {pin("i", Dir::In), pin("o", Dir::Buffer), pin("io", Dir::Inout), pin("i2", Dir::In), pin("o2", Dir::Out)}));
  l.blocks.push_back(blk("F : f", {}));
  l.blocks.push_back(blk("g: for i in 0 to 1", {}, -1, vv::BlockKind::Group));
  l.blocks.push_back(blk("D : d", {pin("i", Dir::In)}, 4));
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
            {{}, {end(-1, 2, vv::AssocKind::Expr, "'0'")}},
            {"lonely", {end(2, 2, vv::AssocKind::Partial, "lonely(0)")}},
            {"solo", {end(-1, 0)}},
            {"multi", {end(1, 1, vv::AssocKind::Partial, "multi(0)"), end(2, 4)}}};
  return l;
}
}

class TLayout : public QObject {
  Q_OBJECT
private slots:
  void chainLayers() {
    const vv::Level l = chain();
    const vv::Geometry g = vv::layout(l, tw);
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
    QVERIFY(g.portSides[2] == vv::Side::Bottom && g.portSides[3] == vv::Side::Right);
    QCOMPARE(g.pins[0][0].x, g.boxes[0].x);
    QCOMPARE(g.pins[0][1].x, g.boxes[0].x + g.boxes[0].w);
    QVERIFY(g.pinSides[0][4] == vv::Side::Left);
    QCOMPARE(g.wires.size(), std::size_t(17));
    QCOMPARE(g.wires.back().label, std::string("multi[0]"));
    QVERIFY(g.wires.back().marked);
    const auto& w1 = g.wires[1];
    QCOMPARE(w1.label, std::string("n1[3:0]"));
    QVERIFY(w1.marked && w1.bus);
    QCOMPARE(w1.pts.size(), std::size_t(4));
    QCOMPARE(w1.pts.front(), g.pins[0][1]);
    QCOMPARE(w1.pts.back(), g.pins[1][0]);
    const auto io = std::find_if(g.wires.begin(), g.wires.end(), [](const vv::Wire& w) { return w.label == "io"; });
    QCOMPARE(io->pts.size(), std::size_t(3));
    const auto open = std::find_if(g.wires.begin(), g.wires.end(), [](const vv::Wire& w) { return w.label == "open"; });
    QVERIFY(open->marked && open->pts.size() == 2 && open->pts[1].x > open->pts[0].x);
    const auto expr = std::find_if(g.wires.begin(), g.wires.end(), [](const vv::Wire& w) { return w.label == "'0'"; });
    QVERIFY(expr->pts[1].y > expr->pts[0].y);
    QVERIFY(std::any_of(g.wires.begin(), g.wires.end(), [](const vv::Wire& w) { return w.label == "lonely[0]"; }));
    const auto solo = std::find_if(g.wires.begin(), g.wires.end(), [&](const vv::Wire& w) { return w.pts.size() == 2 && w.pts[0] == g.ports[0]; });
    QVERIFY(g.wires[2].label.empty());
    QVERIFY(!solo->marked && solo->pts[1].x < solo->pts[0].x);
    QVERIFY(vv::layout(l, tw) == g);
  }
  void crossings() {
    vv::Level l;
    for (const char* n : {"P", "Q", "R", "S"}) l.blocks.push_back(blk(n, {pin("i", Dir::In), pin("o", Dir::Out)}));
    l.nets = {{"ps", {end(0, 1), end(3, 0)}}, {"qr", {end(1, 1), end(2, 0)}}};
    const vv::Geometry g = vv::layout(l, tw);
    QVERIFY(g.boxes[2].x > g.boxes[0].x);
    QVERIFY(g.boxes[3].y < g.boxes[2].y);
    QVERIFY(g.boxes[0].y < g.boxes[1].y);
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
  void emptyLevel() {
    vv::Level l;
    l.ports = {pin("x", Dir::In)};
    const vv::Geometry g = vv::layout(l, tw);
    QVERIFY(g.boxes.empty() && g.wires.empty());
    QVERIFY(g.frame.w > 0 && g.frame.h > 0);
    QVERIFY(!g.frame.contains({0, 0}));
  }
};

QTEST_GUILESS_MAIN(TLayout)
#include "t_layout.moc"

#include "fsm.hpp"
#include "geometry_checks.hpp"
#include "model.hpp"
#include <QtTest>
#include <filesystem>
#include <fstream>
#include <memory>

namespace fs = std::filesystem;

namespace {
std::string s(std::string_view v) { return std::string(v); }

struct Fx {
  QTemporaryDir tmp;
  vv::Project p;
  vv::Design d;
  explicit Fx(std::initializer_list<std::pair<const char*, const char*>> files) {
    const fs::path r = tmp.path().toStdString();
    for (const auto& [n, t] : files) {
      fs::create_directories((r / n).parent_path());
      std::ofstream(r / n) << t;
    }
    p = vv::loadProject(r);
    d = vv::elaborate(p);
  }
  [[nodiscard]] std::string name(int e) const { return e < 0 ? "-" : s(p.ast.entities[e].name); }
  [[nodiscard]] std::string names(const std::vector<int>& v) const {
    std::string r;
    for (const int e : v) r += name(e) + " ";
    return r;
  }
};
}

class TModel : public QObject {
  Q_OBJECT
private slots:
  void fixtureTop() {
    const vv::Project p = vv::loadProject(VV_FIXTURE);
    const vv::Design d = vv::elaborate(p);
    QCOMPARE(d.top, d.find("top"));
    QVERIFY(d.tied.empty());
    QCOMPARE(d.proposed.size(), std::size_t(2));
    QCOMPARE(d.proposed[0], d.find("top"));
    QCOMPARE(d.proposed[1], d.find("sccb_master"));
    QCOMPARE(d.testbenches.size(), std::size_t(8));
    QCOMPARE(d.subtree[d.find("top")], 14);
    QCOMPARE(d.subtree[d.find("sccb_master")], 1);
    QVERIFY(std::find(d.proposed.begin(), d.proposed.end(), d.find("vga_testpattern")) == d.proposed.end());
    QCOMPARE(d.diags.size(), std::size_t(3));
    QVERIFY(d.diags[0].find("duplicate entity blk_mem_axi_tb") != std::string::npos);
    QVERIFY(d.diags[1].find("blk_mem_axi_lite_tb.vhd:11: architecture sim of an unknown entity") != std::string::npos);
    QVERIFY(d.diags[2].find("vga_own has no source") != std::string::npos);
    const auto& top = p.ast.archs[d.defaultArch(d.top)];
    std::vector<const vv::Instance*> is;
    vv::collect(top.body, is);
    QCOMPARE(is.size(), std::size_t(9));
    const auto& fb = d.binds[is[4]->id];
    QCOMPARE(s(is[4]->label), std::string("frame_buffer"));
    QVERIFY(fb.ent < 0 && fb.comp && fb.ip);
    QCOMPARE(s(fb.ip->ipName), std::string("blk_mem_gen"));
    QVERIFY(d.find("HEX_DECODER") >= 0);
    QCOMPARE(d.find("nada"), -1);
    QCOMPARE(d.find("zzzz"), -1);
  }
  void architectures() {
    const Fx f({{"a.vhd", "entity leaf is port (a : in bit); end; architecture one of leaf is begin end; architecture two of leaf is begin end;\n"
                          "entity solo is port (a : in bit); end; architecture r of solo is begin end;\n"
                          "entity bare is port (a : in bit); end;\n"
                          "architecture x of ghost is begin end;\n"
                          "entity top is port (a : in bit); end; architecture r of top is component bb port (q : out bit); end component; begin\n"
                          "u1 : entity work.leaf(ONE) port map (a);\nu2 : leaf port map (a => a);\nu3 : entity work.leaf(three);\n"
                          "u4 : solo;\nu5 : bb;\nu6 : entity work.missing;\nu7 : bare; end;"}});
    const auto& d = f.d;
    QCOMPARE(f.name(d.top), std::string("top"));
    QCOMPARE(d.diags.size(), std::size_t(4));
    QCOMPARE(d.diags[0], std::string("a.vhd:4: architecture x of an unknown entity"));
    QCOMPARE(d.diags[1], std::string("a.vhd:7: leaf: using the last analysed architecture"));
    QCOMPARE(d.diags[2], std::string("a.vhd:8: leaf: using the last analysed architecture"));
    QCOMPARE(d.diags[3], std::string("a.vhd:11: missing has no source and no component declaration"));
    const auto& as = f.p.ast.archs;
    QCOMPARE(s(as[d.binds[0].arch].name), std::string("one"));
    QCOMPARE(s(as[d.binds[1].arch].name), std::string("two"));
    QCOMPARE(s(as[d.binds[2].arch].name), std::string("two"));
    QCOMPARE(s(as[d.binds[3].arch].name), std::string("r"));
    QVERIFY(d.binds[4].ent < 0 && d.binds[4].comp && !d.binds[4].ip);
    QVERIFY(d.binds[5].ent < 0 && !d.binds[5].comp);
    QVERIFY(d.binds[6].ent >= 0 && d.binds[6].arch < 0);
    QCOMPARE(d.subtree[d.top], 7);
  }
  void duplicatesAndCycles() {
    const Fx f({{"a.vhd", "entity x is port (a : in bit); end; entity X is port (b : in bit); end;\n"
                          "entity p is port (a : in bit); end; architecture r of p is begin u : q; g : for i in 0 to 1 generate w : q; end generate; end;\n"
                          "entity q is port (a : in bit); end; architecture r of q is begin u : p; end;\n"
                          "entity tb is end; architecture s of tb is begin d : x; end;"}});
    const auto& d = f.d;
    QCOMPARE(d.diags.size(), std::size_t(2));
    QVERIFY(d.diags[0].find("duplicate entity X") != std::string::npos);
    QVERIFY(d.diags[1].find("cyclic instantiation of p") != std::string::npos);
    QCOMPARE(f.name(d.find("x")), std::string("X"));
    QCOMPARE(d.subtree[d.find("q")], 1);
    QCOMPARE(d.subtree[d.find("p")], 2 + 2);
    QCOMPARE(f.names(d.proposed), std::string("X "));
    QCOMPARE(f.names(d.testbenches), std::string("tb "));
    QCOMPARE(f.name(d.top), std::string("X"));
  }
  void logicBlocks() {
    const Fx f({{"a.vhd", "entity leaf is port (a : in bit; q : out bit); end; architecture r of leaf is begin end;\n"
                          "entity t is port (clk : in bit; d : in bit_vector(3 downto 0); y : out bit); end;\n"
                          "architecture r of t is signal s, cnt, tmp, own, e : bit; begin\n"
                          "p : process (clk) begin if rising_edge(clk) then tmp <= d(0); s <= tmp; cnt <= cnt + 1; own <= own; end if; end process;\n"
                          "u : entity work.leaf port map (a => s, q => open);\n"
                          "v : entity work.leaf port map (a => cnt, q => open);\n"
                          "w : entity work.leaf port map (a => not e, q => open);\n"
                          "y <= s;\n"
                          "e <= clk;\n"
                          "lone <= 1;\n"
                          "g : for i in 0 to 1 generate s <= d(1); end generate;\n"
                          "end;"}});
    const vv::Level l = vv::buildLevel(f.d, f.d.root(f.d.find("t")));
    QCOMPARE(l.blocks.size(), std::size_t(3 + 1 + 4));
    QCOMPARE(l.blocks[0].name(), std::string("u"));
    QCOMPARE(l.blocks[3].name(), std::string("g: for i in 0 to 1"));
    const auto pins = [&](int b) {
      std::string r;
      for (const auto& p : l.blocks[b].pins) r += (p.dir == vv::Dir::In ? "<" : ">") + std::string(p.name) + (p.bus ? p.width : "") + " ";
      return r;
    };
    const vv::Block& p = l.blocks[4];
    QVERIFY(p.kind == vv::BlockKind::Logic && p.logic && !p.inst && !p.enterable());
    QCOMPARE(p.label, std::string("p : process"));
    QCOMPARE(p.name(), std::string("p"));
    QCOMPARE(pins(4), std::string("<clk <d[3:0] >s >cnt "));
    QCOMPARE(l.blocks[5].label, std::string(" : <="));
    QCOMPARE(l.blocks[5].name(), std::string("<="));
    QCOMPARE(pins(5), std::string("<s >y "));
    QCOMPARE(pins(6), std::string("<clk >e "));
    QCOMPARE(l.blocks[7].parent, 3);
    QCOMPARE(pins(7), std::string("<d[3:0] >s "));
    const auto net = [&](std::string_view n) { return std::find_if(l.nets.begin(), l.nets.end(), [&](const vv::Net& x) { return x.name == n; }); };
    QCOMPARE(net("s")->ends.size(), std::size_t(4));
    QCOMPARE(net("cnt")->ends.size(), std::size_t(2));
    QVERIFY(net("tmp") == l.nets.end() && net("own") == l.nets.end() && net("lone") == l.nets.end());
    QCOMPARE(net("e")->ends.size(), std::size_t(1));
  }
  void localSignals() {
    const Fx f({{"a.vhd", "entity leaf is port (a : in bit; q : out bit_vector(3 downto 0)); end; architecture r of leaf is begin end;\n"
                          "entity t is port (d : in bit; y : out bit_vector(3 downto 0)); end;\n"
                          "architecture r of t is signal r : bit_vector(3 downto 0); signal c : bit; alias ra is r; begin\n"
                          "g : for i in 0 to 1 generate signal tmp : bit_vector(3 downto 0); begin\n"
                          "u : entity work.leaf port map (a => c, q => tmp); r <= tmp; end generate;\n"
                          "y <= ra; c <= d;\n"
                          "end;"}});
    const vv::Level l = vv::buildLevel(f.d, f.d.root(f.d.find("t")));
    const auto pins = [&](std::size_t b) {
      std::string r;
      for (const auto& p : l.blocks[b].pins) r += (p.dir == vv::Dir::In ? "<" : ">") + std::string(p.name) + (p.bus ? p.width : "") + " ";
      return r;
    };
    QCOMPARE(l.blocks.size(), std::size_t(2 + 3));
    QCOMPARE(pins(2), std::string("<r[3:0] >y[3:0] "));
    QCOMPARE(pins(3), std::string("<d >c "));
    QCOMPARE(pins(4), std::string("<tmp[3:0] >r[3:0] "));
    QCOMPARE(l.blocks[4].parent, 0);
    const auto tmp = std::find_if(l.nets.begin(), l.nets.end(), [&](const vv::Net& x) { return x.name == "tmp"; });
    QVERIFY(tmp != l.nets.end());
    QCOMPARE(tmp->ends.size(), std::size_t(2));
  }
  void stressDesign() {
    const vv::Project p = vv::loadProject(VV_STRESS);
    QVERIFY(p.diags.empty());
    const vv::Design d = vv::elaborate(p);
    QVERIFY(d.diags.empty());
    QCOMPARE(d.top, d.find("cpu"));
    const vv::Level l = vv::buildLevel(d, d.root(d.top));
    std::string groups;
    for (const auto& b : l.blocks)
      if (b.kind == vv::BlockKind::Group) groups += b.label + "|";
    QCOMPARE(QString::fromStdString(groups),
             QStringLiteral("stages: for i in 0 to STAGES-1|g_alu: if USE_ALU|g_alu: if not USE_ALU|g_alu: else|g_case: when 0|g_case: when others|blk: block|"));
    const auto net = [&](const vv::Level& lv, std::string_view n) {
      const auto it = std::find_if(lv.nets.begin(), lv.nets.end(), [&](const vv::Net& x) { return x.name == n; });
      return it == lv.nets.end() ? std::size_t(0) : it->ends.size();
    };
    QVERIFY(net(l, "acc") >= 2);
    QVERIFY(net(l, "dout") >= 2);
    QCOMPARE(net(l, "tmp"), std::size_t(2));
    const vv::Level a = vv::buildLevel(d, d.root(d.find("alu")));
    const auto y = std::find_if(a.blocks.begin(), a.blocks.end(), [](const vv::Block& b) {
      return b.kind == vv::BlockKind::Logic && b.pins.size() == 2 && b.pins[1].name == "y";
    });
    QVERIFY(y != a.blocks.end());
    QCOMPARE(std::string(y->pins[0].name), std::string("r"));
    QVERIFY(y->pins[0].bus);
    QCOMPARE(y->pins[0].width, std::string("[15:0]"));
  }
  void fixtureLogic() {
    const vv::Project p = vv::loadProject(VV_FIXTURE);
    const vv::Design d = vv::elaborate(p);
    const vv::Level l = vv::buildLevel(d, d.root(d.top));
    for (const char* n : {"rst", "buf2_vsync", "buf2_href", "buf2_pclk", "buf2_data", "led", "ov7670_xclk"}) {
      const auto net = std::find_if(l.nets.begin(), l.nets.end(), [&](const vv::Net& x) { return vv::ci_equal(x.name, n); });
      QVERIFY2(net != l.nets.end() && std::any_of(net->ends.begin(), net->ends.end(), [&](const vv::End& e) { return e.block >= 0 && l.blocks[e.block].kind == vv::BlockKind::Logic; }), n);
    }
    for (const auto& b : l.blocks)
      for (const auto& pin : b.pins) QVERIFY(!std::string(pin.name).starts_with("buf1_"));
  }
  void archWarningOnce() {
    const Fx f({{"a.vhd", "entity l is port (a : in bit); end; architecture r1 of l is begin end; architecture r2 of l is begin end;\n"
                          "entity m is port (a : in bit); end; architecture r1 of m is begin end; architecture r2 of m is begin end;\n"
                          "entity t is port (a : in bit); end; architecture r of t is begin\n"
                          "u1 : entity work.l port map (a);\nu2 : entity work.l port map (a);\nu3 : entity work.l(r1) port map (a);\nu4 : entity work.l port map (a);\n"
                          "u5 : entity work.l(zz) port map (a);\nu6 : entity work.l port map (a);\nv1 : entity work.m port map (a);\nend;"}});
    QCOMPARE(f.d.diags.size(), std::size_t(3));
    QVERIFY(f.d.diags[0].find("a.vhd:4: l: using the last") != std::string::npos);
    QVERIFY(f.d.diags[1].find("a.vhd:8: l: using the last") != std::string::npos);
    QVERIFY(f.d.diags[2].find("a.vhd:10: m: using the last") != std::string::npos);
  }
  void benchOnlyDesigns() {
    const Fx a({{"a.vhd", "entity sum is port (a : in bit); end; architecture r of sum is begin end;\n"
                          "entity tb1 is end; architecture s of tb1 is begin d : entity work.sum port map (a => open); end;\n"
                          "entity tb2 is end; architecture s of tb2 is begin d : entity work.sum port map (a => open); end;"}});
    QCOMPARE(a.name(a.d.top), std::string("sum"));
    QVERIFY(a.d.tied.empty());
    QCOMPARE(a.names(a.d.testbenches), std::string("tb1 tb2 "));
    const Fx b({{"a.vhd", "entity leaf is port (a : in bit); end; architecture r of leaf is begin end;\n"
                          "entity top is port (a : in bit); end; architecture r of top is begin u : entity work.leaf port map (a); end;\n"
                          "entity dut is port (a : in bit); end; architecture r of dut is begin u : entity work.leaf port map (a); end;\n"
                          "entity tb is end; architecture s of tb is begin d : entity work.dut port map (a => open); l : entity work.leaf port map (open); end;"}});
    QCOMPARE(b.names(b.d.proposed), std::string("top "));
    QCOMPARE(b.name(b.d.top), std::string("top"));
    const Fx c({{"a.vhd", "entity tb is end; architecture s of tb is begin end;"}});
    QVERIFY(c.d.proposed.empty());
    QCOMPARE(c.name(c.d.top), std::string("tb"));
  }

  void classifyActuals() {
    const std::vector<std::string_view> vis{"a", "Edge", "s"};
    std::string_view n;
    QVERIFY(vv::classify("OPEN", vis, n) == vv::AssocKind::Open);
    QVERIFY(vv::classify("A", vis, n) == vv::AssocKind::Resolved);
    QCOMPARE(s(n), std::string("A"));
    QVERIFY(vv::classify("edge(0)", vis, n) == vv::AssocKind::Partial);
    QCOMPARE(s(n), std::string("edge"));
    QVERIFY(vv::classify("s (3 downto 0)", vis, n) == vv::AssocKind::Partial);
    QVERIFY(vv::classify("unsigned(a)", vis, n) == vv::AssocKind::Expr);
    QVERIFY(vv::classify("'0'", vis, n) == vv::AssocKind::Expr);
    QVERIFY(vv::classify("a and s", vis, n) == vv::AssocKind::Expr);
    QVERIFY(vv::classify("s(0) + 1", vis, n) == vv::AssocKind::Expr);
    QVERIFY(vv::classify("s(0", vis, n) == vv::AssocKind::Expr);
    QVERIFY(vv::classify("s|t", vis, n) == vv::AssocKind::Expr);
    QVERIFY(vv::classify("Z9_x", {"z9_X"}, n) == vv::AssocKind::Resolved);
  }
  void notation() {
    QCOMPARE(vv::bracket("7 downto 0"), std::string("[7:0]"));
    QCOMPARE(vv::bracket("7 DOWNTO 0"), std::string("[7:0]"));
    QCOMPARE(vv::bracket("0 To 7"), std::string("[0:7]"));
    QCOMPARE(vv::bracket("W - 1 downto 0"), std::string("[W - 1:0]"));
    QCOMPARE(vv::bracket("  total\tdownto\n x_to "), std::string("[total:x_to]"));
    QCOMPARE(vv::bracket("f(a to b) downto 0"), std::string("[f(a to b):0]"));
    QCOMPARE(vv::bracket("a_b|c downto 0"), std::string("[a_b|c:0]"));
    QCOMPARE(vv::bracket("3"), std::string("[3]"));
    QCOMPARE(vv::bracket(""), std::string("[]"));
    QCOMPARE(vv::bracket("   "), std::string("[]"));
    QCOMPARE(vv::slice("data_i(3 DOWNTO 0)"), std::string("data_i[3:0]"));
    QCOMPARE(vv::slice("edge(0)"), std::string("edge[0]"));
    QCOMPARE(vv::slice("m ( i + 1 )"), std::string("m[i + 1]"));
  }
  void fixtureLevel() {
    const vv::Project p = vv::loadProject(VV_FIXTURE);
    const vv::Design d = vv::elaborate(p);
    const vv::Level l = vv::buildLevel(d, d.root(d.top));
    QVERIFY(l.diags.empty());
    QCOMPARE(l.ports.size(), std::size_t(20));
    QCOMPARE(l.blocks.size(), std::size_t(9 + 8));
    QCOMPARE(l.blocks[0].label, std::string("xclk_pll : clk_generator"));
    QVERIFY(l.blocks[0].kind == vv::BlockKind::BlackBox && !l.blocks[0].enterable());
    QCOMPARE(l.blocks[2].label, std::string("SSEG_CONTROLLER : sseg_controller"));
    QVERIFY(l.blocks[2].kind == vv::BlockKind::Inst && l.blocks[2].enterable());
    QCOMPARE(l.ports[8].width, std::string("[7:0]"));
    QVERIFY(l.ports[8].bus);
    std::size_t ends = 0;
    for (const auto& n : l.nets) ends += n.ends.size();
    QVERIFY(ends > 60);
    const auto net = [&](std::string_view name) {
      return std::find_if(l.nets.begin(), l.nets.end(), [&](const vv::Net& n) { return n.name == name; });
    };
    QVERIFY(net("edge") != l.nets.end());
    QCOMPARE(net("edge")->ends.size(), std::size_t(4));
    QVERIFY(net("clk") != l.nets.end());
    QCOMPARE(net("clk")->ends.back().block, -1);
  }
  void levelDetails() {
    const Fx f({{"a.vhd", "entity leaf is port (a : in bit; b : out bit_vector(3 downto 0); c : inout bit); end; architecture r of leaf is begin end;\n"
                          "entity top is port (x : in bit; y : out bit_vector(3 downto 0); z : inout bit; w : in bit_vector(0 to n)); end;\n"
                          "architecture r of top is signal t : bit; component cb port (q : out bit); end component; begin\n"
                          "u1 : entity work.leaf port map (x, y, z, t);\n"
                          "u2 : entity work.leaf port map (a => t, b(0) => y(0), nope => x, c => open);\n"
                          "u3 : cb port map (q => '1');\n"
                          "u4 : entity work.ghost port map (p(0) => x, p(1) => t, x);\n"
                          "g : for i in 0 to 1 generate h : if i = 0 generate v : cb port map (q => t); else generate end generate; end generate;\n"
                          "k : if t = '1' generate end generate; end;"}});
    const auto& d = f.d;
    const int top = d.find("top");
    const vv::Level l = vv::buildLevel(d, d.root(top));
    QCOMPARE(l.diags.size(), std::size_t(2));
    QVERIFY(l.diags[0].find("u1: association without port") != std::string::npos);
    QVERIFY(l.diags[1].find("u2: association without port nope") != std::string::npos);
    QCOMPARE(l.ports[3].width, std::string("[0:n]"));
    QVERIFY(l.ports[0].width.empty());
    QCOMPARE(l.blocks.size(), std::size_t(9));
    QCOMPARE(l.blocks[0].pins.size(), std::size_t(4));
    QCOMPARE(l.blocks[1].pins.size(), std::size_t(4));
    QCOMPARE(s(l.blocks[1].pins[3].name), std::string("nope"));
    QVERIFY(l.blocks[1].pins[3].dir == vv::Dir::Unknown);
    QCOMPARE(l.blocks[2].label, std::string("u3 : cb"));
    QCOMPARE(l.blocks[3].label, std::string("u4 : ghost"));
    QCOMPARE(l.blocks[3].pins.size(), std::size_t(2));
    QCOMPARE(l.blocks[4].label, std::string("g: for i in 0 to 1"));
    QVERIFY(l.blocks[4].kind == vv::BlockKind::Group);
    QCOMPARE(l.blocks[5].label, std::string("h: if i = 0"));
    QCOMPARE(l.blocks[5].parent, 4);
    QCOMPARE(l.blocks[6].parent, 5);
    QCOMPARE(l.blocks[7].label, std::string("h: else"));
    QCOMPARE(l.blocks[8].label, std::string("k: if t = '1'"));
    const auto& t = l.nets[3];
    QCOMPARE(s(t.name), std::string("t"));
    QCOMPARE(t.ends.size(), std::size_t(4));
    QVERIFY(l.nets[0].ends.back().block == -1);
    const vv::Level leaf = vv::buildLevel(d, {d.find("leaf"), -1, nullptr, nullptr, {}});
    QVERIFY(leaf.blocks.empty() && leaf.ports.size() == 3);
  }
  void tie() {
    const Fx f({{"a.vhd", "entity b is port (a : in bit); end; entity a is port (a : in bit); end; entity c is end;"}});
    QCOMPARE(f.d.top, -1);
    QCOMPARE(f.names(f.d.tied), std::string("a b "));
    QCOMPARE(f.names(f.d.proposed), std::string("a b "));
    QCOMPARE(f.names(f.d.testbenches), std::string("c "));
  }
  void fsmMark() {
    const Fx x({{"a.vhd", "entity det is port (clk, x : in bit; y : out bit); end;\n"
                          "architecture r of det is type st is (A, B); type op_t is (P, Q); signal cur, nxt : st; signal op : op_t; signal k : bit; begin\n"
                          "comb : process (cur, x) begin case cur is when A => if x = '1' then nxt <= B; end if; when B => nxt <= A; end case; end process;\n"
                          "seq : process (clk) begin if rising_edge(clk) then cur <= nxt; end if; end process;\n"
                          "other : process (clk) begin op <= P; k <= x; end process;\n"
                          "w : process begin cur <= A; wait; end process;\n"
                          "y <= k; end;"}});
    const vv::Level l = vv::buildLevel(x.d, x.d.root(x.d.find("det")));
    std::string marks;
    for (const auto& b : l.blocks) marks += b.name() + (b.fsm ? "+ " : "- ");
    QCOMPARE(marks, std::string("comb+ seq+ other- w+ <=- "));
  }
  void stateLevel() {
    vv::Fsm m{"s", "st", "B", {"A", "B", "C"}, {{"A", "B", "x = '1'"}, {"A", "A", ""}, {"others", "C", "others"}, {"B", "A", ""}}};
    vv::Level parent;
    parent.ent = 3;
    parent.arch = 4;
    const vv::Level l = vv::stateLevel(m, parent);
    QCOMPARE(l.ent, 3);
    QCOMPARE(l.arch, 4);
    QVERIFY(l.ports.empty());
    std::string got;
    for (const auto& b : l.blocks) {
      got += b.label + "|" + b.name() + (b.kind == vv::BlockKind::Logic ? "" : "!") + (b.enterable() ? "!" : "") + ":";
      for (const auto& p : b.pins) got += s(p.name) + (p.dir == vv::Dir::In ? "<" : ">") + ",";
      got += "\n";
    }
    QCOMPARE(got, std::string(" : B (initial)|B (initial):<,always>,\n : A|A:<,x = '1'>,always>,\n : C|C:<,\n : others|others:<,others>,\n"));
    std::string nets;
    for (const auto& n : l.nets) {
      nets += s(n.name) + ":";
      for (const auto& e : n.ends) nets += std::to_string(e.block) + std::to_string(e.pin) + ",";
      nets += " ";
    }
    QCOMPARE(nets, std::string("B:11,00, A:12,01,10, C:31,20, "));
    const vv::TextMetrics tm{[](std::string_view t) { return static_cast<int>(t.size()) * 7; }, 14};
    const vv::Geometry g = vv::layout(l, tm);
    const std::string all = chk::join(chk::overlaps(g)) + chk::join(chk::intoBoxes(g, l)) + chk::join(chk::collinear(g)) + chk::join(chk::junctions(g)) + chk::join(chk::pinsReached(g, l));
    QVERIFY2(all.empty(), all.c_str());
    m.init = {};
    QCOMPARE(vv::stateLevel(m, parent).blocks[0].label, std::string(" : A"));
  }
  void genericWidths() {
    const Fx x({{"a.vhd", "entity leaf is generic (N : natural := 4; M : natural := N*2; S : string := \"x\");\n"
                          "port (d : in bit_vector(N-1 downto 0); q : out bit_vector(M-1 downto 0); e : in bit_vector(K downto 0)); end;\n"
                          "architecture r of leaf is signal t : bit_vector(N downto 1); begin t <= d; q <= t & t; end;\n"
                          "entity top is end; architecture r of top is\n"
                          "component comp is generic (N : natural := 1); port (x : in bit_vector(N downto 0)); end component;\n"
                          "signal a : bit_vector(7 downto 0); begin\n"
                          "u : entity work.leaf generic map (N => 8) port map (d => a);\n"
                          "v : entity work.leaf generic map (2, 6) port map (d => a);\n"
                          "w : entity work.leaf generic map (N => K2) port map (d => a);\n"
                          "c : comp generic map (N => 3) port map (x => a);\n"
                          "k : comp port map (x => a); end;"}});
    const vv::Level l = vv::buildLevel(x.d, x.d.root(x.d.find("top")));
    std::string got;
    for (const auto& b : l.blocks) {
      got += b.name() + ":";
      for (const auto& p : b.pins) got += p.width + " ";
      got += "\n";
    }
    QCOMPARE(got, std::string("u:[7:0] [15:0] [K:0] \nv:[1:0] [5:0] [K:0] \nw:[N-1:0] [M-1:0] [K:0] \nc:[3:0] \nk:[1:0] \n"));
    const vv::Level in = vv::buildLevel(x.d, l.blocks[0].bind);
    QCOMPARE(in.ports[0].width + in.ports[1].width, std::string("[7:0][15:0]"));
    std::string sig;
    for (const auto& b : in.blocks)
      for (const auto& p : b.pins)
        if (p.name == "t") sig = p.width;
    QCOMPARE(sig, std::string("[8:1]"));
    const vv::Level root = vv::buildLevel(x.d, x.d.root(x.d.find("leaf")));
    QCOMPARE(root.ports[0].width + root.ports[1].width, std::string("[3:0][7:0]"));
  }
  void constants() {
    const Fx x({{"a.vhd", "package p is constant K : natural := 5; constant K2 : natural := K+1; constant BAD : natural := f(1); end;\n"
                          "package q is constant K : natural := 99; end;\n"
                          "entity leaf is generic (N : natural := K); port (d : in bit_vector(N-1 downto 0); e : in bit_vector(K2 downto 0)); end;\n"
                          "entity top is end; architecture r of top is\n"
                          "constant K : natural := 2; constant BAD2 : natural := BAD;\n"
                          "signal s, o : bit_vector(K downto 0); begin o <= s;\n"
                          "u : entity work.leaf port map (d => s);\n"
                          "v : entity work.leaf generic map (N => K) port map (d => s); end;"}});
    const vv::Level l = vv::buildLevel(x.d, x.d.root(x.d.find("top")));
    std::string got;
    for (const auto& b : l.blocks) {
      got += b.name() + ":";
      for (const auto& p : b.pins) got += p.width + " ";
      got += "\n";
    }
    QCOMPARE(got, std::string("u:[4:0] [6:0] \nv:[1:0] [6:0] \n<=:[2:0] \n"));
    const vv::Level root = vv::buildLevel(x.d, x.d.root(x.d.find("leaf")));
    QCOMPARE(root.ports[0].width + root.ports[1].width, std::string("[4:0][6:0]"));
  }
  void trace() {
    const Fx x({{"a.vhd", "entity leaf is port (x : in bit); end; architecture r of leaf is begin end;\n"
                          "entity mid is port (m : in bit); end; architecture r of mid is begin\n"
                          "l1 : entity work.leaf port map (x => m); l2 : entity work.leaf port map (x => m); end;\n"
                          "entity cyc is port (c : in bit); end; architecture r of cyc is begin z : entity work.cyc port map (c => c); end;\n"
                          "entity top is end; architecture r of top is signal s, t : bit; begin\n"
                          "u : entity work.mid port map (m => s); k : entity work.cyc port map (c => s); b : nobox port map (s); t <= '1'; end;"}});
    const auto run = [&](std::string_view net) {
      std::string got;
      for (const auto& h : vv::trace(x.d, x.d.root(x.d.find("top")), net, "top")) got += h.where + ":" + std::string(h.net) + "|";
      return got;
    };
    QCOMPARE(run("s"), std::string("top:s|top / u:m|top / u / l1:x|top / u / l2:x|top / k:c|"));
    QCOMPARE(run("t"), std::string("top:t|"));
    QCOMPARE(run("nope"), std::string("top:nope|"));
  }
  void fold() {
    const Fx x({{"a.vhd", "entity l is port (a : in bit; b : out bit; c : inout bit); end; architecture r of l is begin end;\n"
                          "entity bf is port (a : in bit; b : buffer bit); end; architecture r of bf is begin end;\n"
                          "entity t is port (p : in bit; q : out bit); end;\n"
                          "architecture r of t is signal s, w, m, n, z : bit; begin\n"
                          "g : for i in 0 to 1 generate\n"
                          "  u : entity work.l port map (a => p, b => s, c => m);\n"
                          "  x : entity work.l port map (a => p, b => open, c => open); x2 : entity work.l port map (a => w, b => open, c => open);\n"
                          "  h : if true generate v : entity work.l port map (a => s, b => w, c => open); f : entity work.bf port map (a => n, b => z); end generate;\n"
                          "end generate;\n"
                          "e : if false generate y : entity work.bf port map (a => z, b => n); end generate;\n"
                          "k : entity work.l port map (a => w, b => q, c => m);\n"
                          "end;"}});
    const vv::Level l = vv::buildLevel(x.d, x.d.root(x.d.find("t")));
    const auto at = [&](const vv::Level& v, const char* n) {
      const std::string key(n);
      const auto it = std::find_if(v.blocks.begin(), v.blocks.end(), [&](const vv::Block& b) { return b.label.rfind(key + " :", 0) == 0 || b.label.rfind(key + ":", 0) == 0; });
      [&] { QVERIFY2(it != v.blocks.end(), n); }();
      return static_cast<int>(it - v.blocks.begin());
    };
    const auto net = [&](const vv::Level& v, const char* n) -> const vv::Net& {
      return *std::find_if(v.nets.begin(), v.nets.end(), [&](const vv::Net& k) { return k.name == n; });
    };
    const auto pins = [](const vv::Block& b) {
      std::vector<std::string> v;
      for (const auto& p : b.pins) v.push_back(s(p.name) + "/" + std::to_string(static_cast<int>(p.dir)) + " ");
      std::sort(v.begin(), v.end());
      std::string r;
      for (const auto& k : v) r += k;
      return r;
    };
    std::vector<bool> open(l.blocks.size(), true);
    const vv::Level same = vv::fold(l, open);
    QVERIFY(std::none_of(same.blocks.begin(), same.blocks.end(), [](const vv::Block& b) { return b.hidden; }));
    QCOMPARE(same.nets.size(), l.nets.size());
    QCOMPARE(net(same, "w").ends.size(), net(l, "w").ends.size());
    std::fill(open.begin(), open.end(), false);
    const vv::Level f = vv::fold(l, open);
    QCOMPARE(f.blocks.size(), l.blocks.size());
    const int g = at(f, "g");
    const int e = at(f, "e");
    for (const char* n : {"u", "x", "x2", "h", "v", "f", "y"}) QVERIFY(f.blocks[at(f, n)].hidden);
    QVERIFY(!f.blocks[g].hidden && !f.blocks[at(f, "k")].hidden);
    QVERIFY(f.blocks[g].kind == vv::BlockKind::Inst && !f.blocks[g].enterable());
    QCOMPARE(f.blocks[g].label, std::string("g : for i in 0 to 1"));
    QCOMPARE(f.blocks[e].label, std::string("e : if false"));
    QCOMPARE(pins(f.blocks[g]), std::string("m/2 n/0 p/0 w/2 z/1 "));
    QCOMPARE(pins(f.blocks[e]), std::string("n/1 z/0 "));
    QVERIFY(net(f, "s").ends.empty());
    const vv::Net& w = net(f, "w");
    QCOMPARE(w.ends.size(), std::size_t(2));
    QVERIFY(std::any_of(w.ends.begin(), w.ends.end(), [&](const vv::End& k) { return k.block == g && f.blocks[g].pins[k.pin].name == "w"; }));
    QVERIFY(std::any_of(net(f, "p").ends.begin(), net(f, "p").ends.end(), [](const vv::End& k) { return k.block < 0; }));
    QCOMPARE(net(f, "n").ends.size(), std::size_t(2));
    for (const auto& k : f.nets)
      for (const auto& end : k.ends) QVERIFY(end.block < 0 || !f.blocks[end.block].hidden);
    open[g] = true;
    const vv::Level h = vv::fold(l, open);
    QVERIFY(!h.blocks[at(h, "u")].hidden && h.blocks[at(h, "v")].hidden);
    QCOMPARE(pins(h.blocks[at(h, "h")]), std::string("n/0 s/0 w/1 z/1 "));
    QVERIFY(h.blocks[g].kind == vv::BlockKind::Group);
    open[g] = false;
    open[at(l, "h")] = true;
    QVERIFY(vv::fold(l, open).blocks[at(l, "v")].hidden);
  }
  void empty() {
    const Fx f({{"n.txt", "x"}});
    QCOMPARE(f.d.top, -1);
    QVERIFY(f.d.tied.empty() && f.d.proposed.empty());
  }
};

QTEST_GUILESS_MAIN(TModel)
#include "t_model.moc"

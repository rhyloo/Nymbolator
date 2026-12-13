#include "parser.hpp"
#include "text.hpp"
#include <QtTest>
#include <string>

namespace {
struct Parsed {
  vv::Ast ast;
  std::vector<vv::Note> notes;
};
Parsed run(std::string_view src) {
  Parsed p;
  p.notes = vv::parse(src, 7, p.ast);
  return p;
}
std::string s(std::string_view v) { return std::string(v); }
}

class TParser : public QObject {
  Q_OBJECT
private slots:
  void entityPorts() {
    const auto p = run(R"(library ieee; use ieee.std_logic_1164.all;
ENTITY Top IS
  GENERIC (W : natural := 8; constant N, M : integer := 2 ** 3);
  PORT (
    clk, rst : IN std_logic;
    q : OUT std_logic_vector(7 DOWNTO 0) := (others => '0');
    sda : INOUT std_logic;
    b : buffer unsigned(0 to W - 1);
    l : linkage bit;
    signal d : std_logic_vector (0 downto 0);
    i : integer range 0 to 7;
    v : std_logic_vector;
    x : std_logic_vector(W downto 0);
    f : bit_vector(16#F# downto 0);
    t : t_arr(0 to 3)(7 downto 0);
    e : mytype(sel);
    y : std_logic_vector((W-1) downto 0);
    z : std_logic_vector(3 downto W)
  );
END ENTITY Top;)");
    QVERIFY(p.notes.empty());
    QCOMPARE(p.ast.entities.size(), std::size_t(1));
    const auto& e = p.ast.entities[0];
    QCOMPARE(s(e.name), std::string("Top"));
    QCOMPARE(e.file, 7U);
    QCOMPARE(e.off, 43U);
    QCOMPARE(e.generics.size(), std::size_t(3));
    QCOMPARE(s(e.generics[0].name), std::string("W"));
    QCOMPARE(s(e.generics[0].type), std::string("natural"));
    QCOMPARE(s(e.generics[0].def), std::string("8"));
    QCOMPARE(s(e.generics[2].name), std::string("M"));
    QCOMPARE(s(e.generics[2].def), std::string("2 ** 3"));
    QCOMPARE(e.ports.size(), std::size_t(15));
    QVERIFY(e.ports[13].bus && e.ports[13].width == 0);
    QVERIFY(e.ports[14].bus && e.ports[14].width == 0);
    const auto& clk = e.ports[0];
    QCOMPARE(s(e.ports[1].name), std::string("rst"));
    QVERIFY(clk.dir == vv::Dir::In && !clk.bus && clk.width == 0);
    const auto& q = e.ports[2];
    QVERIFY(q.dir == vv::Dir::Out && q.bus && q.width == 8);
    QCOMPARE(s(q.type), std::string("std_logic_vector(7 DOWNTO 0)"));
    QCOMPARE(s(q.range), std::string("7 DOWNTO 0"));
    QCOMPARE(s(q.def), std::string("(others => '0')"));
    QVERIFY(e.ports[3].dir == vv::Dir::Inout);
    QVERIFY(e.ports[4].dir == vv::Dir::Buffer && e.ports[4].bus && e.ports[4].width == 0);
    QCOMPARE(s(e.ports[4].range), std::string("0 to W - 1"));
    QVERIFY(e.ports[5].dir == vv::Dir::Unknown);
    QVERIFY(e.ports[6].bus && e.ports[6].width == 1);
    QVERIFY(!e.ports[7].bus);
    QVERIFY(!e.ports[8].bus);
    QVERIFY(e.ports[9].bus && e.ports[9].width == 0);
    QVERIFY(e.ports[10].bus && e.ports[10].width == 0);
    QVERIFY(e.ports[11].bus && e.ports[11].width == 4);
    QVERIFY(!e.ports[12].bus);
  }
  void entityForms() {
    const auto p = run("entity a is end; entity b is port (x : in bit); end b; entity c is generic (g : integer); begin end entity;"
                       "entity d is port (variable v : in bit; file f : text); end;");
    QVERIFY(p.notes.empty());
    QCOMPARE(p.ast.entities.size(), std::size_t(4));
    QVERIFY(p.ast.entities[0].ports.empty());
    QCOMPARE(p.ast.entities[1].ports.size(), std::size_t(1));
    QCOMPARE(p.ast.entities[2].generics.size(), std::size_t(1));
    QVERIFY(p.ast.entities[2].generics[0].def.empty());
    QCOMPARE(p.ast.entities[3].ports.size(), std::size_t(2));
  }
  void skippedUnits() {
    const auto p = run(R"(
package p is
  type r is record a : bit; end record;
  function f return bit;
end package p;
package body p is function f return bit is begin return '0'; end; end p;
package q is new work.g generic map (x => 1);
context c is library ieee; end context c;
context ieee.ieee_std_context;
configuration cfg of top is for rtl for u : comp use entity work.x(rtl); end for; end for; end cfg;
entity z is end;
package e is end;)");
    QVERIFY(p.notes.empty());
    QCOMPARE(p.ast.entities.size(), std::size_t(1));
    QCOMPARE(s(p.ast.entities[0].name), std::string("z"));
  }
  void constants() {
    const auto p = run(R"(
package p is
  constant A, B : integer := 3;
  constant C : integer;
end package p;
package body p is constant C : integer := A * 2; end p;
entity z is end;
architecture rtl of z is
  constant K : natural := C + 1;
  constant D : natural;
begin end;)");
    QVERIFY(p.notes.empty());
    std::string got;
    for (const auto& c : p.ast.consts) got += s(c.name) + "=" + s(c.def) + "|";
    QCOMPARE(QString::fromStdString(got), QStringLiteral("A=3|B=3|C=|C=A * 2|"));
    QCOMPARE(p.ast.archs[0].consts.size(), std::size_t(2));
    QCOMPARE(s(p.ast.archs[0].consts[0].def), std::string("C + 1"));
  }
  void errors() {
    const auto p = run("entity a port (x : in bit); end; entity b is end; entity c is port (x in bit); end;\n"
                       "entity d is port (x : in bit) end; entity e is end; $ entity");
    QCOMPARE(p.ast.entities.size(), std::size_t(2));
    QCOMPARE(s(p.ast.entities[0].name), std::string("b"));
    QCOMPARE(s(p.ast.entities[1].name), std::string("e"));
    QCOMPARE(p.notes.size(), std::size_t(5));
    QCOMPARE(p.notes[0].msg, std::string("carácter no válido"));
    QCOMPARE(p.notes[1].msg, std::string("se esperaba is"));
    QCOMPARE(p.notes[1].off, 9U);
    QCOMPARE(p.notes[2].msg, std::string("se esperaba :"));
    QCOMPARE(p.notes[3].msg, std::string("se esperaba ;"));
    QCOMPARE(p.notes[4].msg, std::string("se esperaba un identificador"));
  }

  void architecture() {
    const auto p = run(R"(
architecture RTL of top is
  signal b, A : std_logic := '0';
  constant K : integer := 3;
  type r is record x : bit; end record;
  function f(a : integer; b : integer) return integer is
    variable v : integer;
  begin
    if a > b then return a; end if;
    for i in 0 to 3 loop v := v + 1; end loop;
    case a is when others => null; end case;
    return b;
  end function;
  procedure p(x : in bit);
  impure function g return bit is
    function inner return bit is begin return '1'; end;
    type t is record a : bit; end record;
  begin return inner; end;
  function h is new work.gen generic map (n => 1);
  component clk_gen is
    port (clk_in1 : in std_logic; locked : out std_logic);
  end component;
  component nop end component;
  COMPONENT ram generic (D : integer := 4); PORT (a : in std_logic_vector(3 downto 0)); END COMPONENT ram;
  pure function k return bit is begin return '1'; end function k;
begin
  process (clk) begin if rising_edge(clk) then q <= d; end if; end process;
  u_ram : ram generic map (D => 8) port map (a => addr(3 downto 0), open);
  pll : clk_gen
    port map (
      -- Clock in ports
      clk_in1 => clk,
      locked => OPEN
    );
  i2c : ENTITY work.i2c_master(logic) GENERIC MAP (input_clk => 100_000_000, bus_clk => 400_000) PORT MAP (clk => clk, sda => sda);
  x : entity foo port map (a, b => f(c, d), e);
  y : component bar;
  z : bar;
  lbl : process begin wait; end process lbl;
  p2 : postponed process begin wait; end postponed process;
  postponed process begin wait; end process;
  q <= a when s = '1' else b;
  c1 : q2 <= a;
  assert x report "y";
  (a, b) <= x;
  c2 : (a, b) <= x;
end architecture RTL;
architecture a2 of top is begin w : x port map (); end;)");
    QVERIFY(p.notes.empty());
    QCOMPARE(p.ast.archs.size(), std::size_t(2));
    const auto& a = p.ast.archs[0];
    QCOMPARE(s(a.name), std::string("RTL"));
    QCOMPARE(s(a.entity), std::string("top"));
    QCOMPARE(a.file, 7U);
    QCOMPARE(a.sigs.size(), std::size_t(2));
    QCOMPARE(s(a.sigs[0].name), std::string("A"));
    QCOMPARE(s(a.sigs[1].name), std::string("b"));
    QCOMPARE(a.comps.size(), std::size_t(3));
    QCOMPARE(s(a.comps[0].name), std::string("clk_gen"));
    QCOMPARE(a.comps[0].ports.size(), std::size_t(2));
    QVERIFY(a.comps[0].ports[1].dir == vv::Dir::Out);
    QCOMPARE(a.comps[2].generics.size(), std::size_t(1));
    QVERIFY(a.comps[2].ports[0].bus && a.comps[2].ports[0].width == 4);
    QCOMPARE(a.body.size(), std::size_t(6));
    const auto& ram = a.body[0].inst;
    QVERIFY(a.body[0].gen == vv::GenKind::None);
    QCOMPARE(s(ram.label), std::string("u_ram"));
    QCOMPARE(s(ram.target), std::string("ram"));
    QVERIFY(ram.viaComponent);
    QCOMPARE(ram.generics.size(), std::size_t(1));
    QCOMPARE(s(ram.generics[0].formal), std::string("D"));
    QCOMPARE(s(ram.generics[0].actual), std::string("8"));
    QCOMPARE(ram.ports.size(), std::size_t(2));
    QCOMPARE(s(ram.ports[0].actual), std::string("addr(3 downto 0)"));
    QVERIFY(ram.ports[1].formal.empty());
    QCOMPARE(s(ram.ports[1].actual), std::string("open"));
    const auto& pll = a.body[1].inst;
    QCOMPARE(pll.ports.size(), std::size_t(2));
    QCOMPARE(s(pll.ports[0].formal), std::string("clk_in1"));
    QCOMPARE(s(pll.ports[1].actual), std::string("OPEN"));
    const auto& i2c = a.body[2].inst;
    QVERIFY(!i2c.viaComponent);
    QCOMPARE(s(i2c.lib), std::string("work"));
    QCOMPARE(s(i2c.target), std::string("i2c_master"));
    QCOMPARE(s(i2c.arch), std::string("logic"));
    QCOMPARE(s(i2c.generics[1].actual), std::string("400_000"));
    const auto& x = a.body[3].inst;
    QVERIFY(x.lib.empty() && x.arch.empty());
    QCOMPARE(s(x.target), std::string("foo"));
    QCOMPARE(x.ports.size(), std::size_t(3));
    QCOMPARE(s(x.ports[1].actual), std::string("f(c, d)"));
    QCOMPARE(s(a.body[4].inst.target), std::string("bar"));
    QVERIFY(a.body[4].inst.ports.empty());
    QCOMPARE(s(a.body[5].inst.target), std::string("bar"));
    QCOMPARE(a.body[5].inst.id, 5U);
    QCOMPARE(p.ast.instances, 7U);
    QVERIFY(p.ast.archs[1].body[0].inst.ports.empty());
  }
  void logicStatements() {
    const auto p = run(R"(
architecture r of e is
  signal a, b, q, s, cnt, x, i, y, z : bit;
begin
  process (clk, rst)
    variable v : integer;
  begin
    if rst = '1' then cnt <= (others => '0');
    elsif rising_edge(clk) then
      if a <= b then cnt <= cnt + 1; end if;
      x(i) <= a; v := 3; r.f <= b;
      case s is when '0' => q <= a; when others => null; end case;
      for k in 0 to 1 loop z <= b; end loop;
      lp : while a = '1' loop y <= a; end loop;
      wait until (a) <= b;
      if (a) <= b then null; end if;
    else q <= b;
    end if;
  end process;
  lbl : postponed process begin wait; end postponed process lbl;
  y <= a and b;
  c1 : z <= a when s = '1' else b;
  postponed q <= a;
  with s select q <= a when '0', b when others;
  w2 : with s select ? x(3 downto 0) <= a when '0', b when others;
  (a, b) <= z;
  g : for k in 0 to 1 generate y <= a; u : entity work.leaf port map (a); end generate;
end;)");
    QVERIFY(p.notes.empty());
    const auto& a = p.ast.archs[0];
    QCOMPARE(a.logic.size(), std::size_t(7));
    const auto& pr = a.logic[0];
    QVERIFY(pr.kind == vv::LogicKind::Process && pr.label.empty());
    std::string w;
    for (const auto n : pr.writes) w += s(n) + " ";
    QCOMPARE(w, std::string("cnt cnt x r q z y q "));
    std::string r;
    for (const auto n : pr.reads) r += s(n) + " ";
    QVERIFY(r.starts_with("clk rst begin if rst "));
    QVERIFY(r.find(" a b ") != std::string::npos && r.find(" i ") != std::string::npos && r.find(" v ") != std::string::npos);
    QVERIFY(r.find(" if ") != std::string::npos);
    QCOMPARE(s(a.logic[1].label), std::string("lbl"));
    QVERIFY(a.logic[1].writes.empty());
    const auto& y = a.logic[2];
    QVERIFY(y.kind == vv::LogicKind::Assign && y.label.empty());
    QCOMPARE(s(y.writes[0]), std::string("y"));
    QCOMPARE(y.reads.size(), std::size_t(3));
    QCOMPARE(s(a.logic[3].label), std::string("c1"));
    QCOMPARE(s(a.logic[3].writes[0]), std::string("z"));
    QCOMPARE(s(a.logic[4].writes[0]), std::string("q"));
    QCOMPARE(s(a.logic[5].writes[0]), std::string("q"));
    QCOMPARE(s(a.logic[5].reads[0]), std::string("s"));
    QCOMPARE(s(a.logic[6].label), std::string("w2"));
    QCOMPARE(s(a.logic[6].writes[0]), std::string("x"));
    QVERIFY(a.body.size() == 1 && a.body[0].logic.size() == 1 && a.body[0].body.size() == 1);
    QCOMPARE(s(a.body[0].logic[0].writes[0]), std::string("y"));
    QCOMPARE(p.ast.instances, 1U);
    QCOMPARE(run("architecture r of e is begin with s select (a, b) <= x when others; end;").ast.archs[0].logic[0].writes.size(), std::size_t(0));
    QCOMPARE(run("architecture r of e is begin with s; end;").ast.archs[0].logic.size(), std::size_t(1));
    QCOMPARE(run("architecture r of e is begin y.f <= a; end;").ast.archs[0].logic.size(), std::size_t(1));
    QCOMPARE(run("architecture r of e is begin y(1 <= a; end;").notes.size(), std::size_t(1));
    QVERIFY(run("architecture r of e is begin x.'1' <= a; end;").ast.archs[0].logic.empty());
    for (const char* cut : {"process (a", "process is", "with s", "y <= a"})
      QCOMPARE(run(std::string("architecture r of e is begin ") + cut).notes.size(), std::size_t(1));
    QCOMPARE(run("architecture r of e is begin l : assert a; end;").ast.archs[0].body.size(), std::size_t(0));
  }
  void archErrors() {
    const auto p = run("architecture a of e is begin u : entity work.x port map (a => b; end; entity ok is end;"
                       "architecture b of e is begin u : entity work.(r) port map (a); end;"
                       "architecture c of e is begin u : entity x(r port map (a); end;"
                       "architecture d of e is begin u : x generic (a); end;"
                       "architecture f of e is component c port (a : in bit); end; begin end;"
                       "architecture g of e is function f return bit is begin");
    QCOMPARE(run("architecture a of e is begin process begin").notes.size(), std::size_t(1));
    QCOMPARE(run("architecture a of e is signal").notes.size(), std::size_t(1));
    QCOMPARE(run("architecture a of e is function f return bit is").notes.size(), std::size_t(1));
    QCOMPARE(p.ast.entities.size(), std::size_t(1));
    QCOMPARE(p.ast.archs.size(), std::size_t(0));
    QCOMPARE(p.notes.size(), std::size_t(6));
  }

  void generates() {
    const auto p = run(R"(
architecture a of e is begin
  g1 : for i in 0 to N - 1 generate
    component lc port (a : in bit); end component;
    signal s : bit;
  begin
    u : entity work.cell port map (a => d(i));
    g2 : if W > 4 generate v : lc port map (a => s); end generate g2;
  end generate;
  g3 : if MODE = 1 generate
    x1 : c1;
  elsif MODE = 2 generate
    x2 : c2;
  else generate
    x3 : c3;
  end generate g3;
  b1 : block begin bb : block begin p : process begin wait; end process; end block; u9 : c9; end block b1;
  cg : case sel generate when a => n : for k in 0 to 1 generate end generate; when others => end generate cg;
  last : c4;
end;)");
    QCOMPARE(p.ast.archs.size(), std::size_t(1));
    QVERIFY(p.notes.empty());
    const auto& a = p.ast.archs[0];
    QCOMPARE(a.comps.size(), std::size_t(1));
    QCOMPARE(a.body.size(), std::size_t(8));
    const auto& g1 = a.body[0];
    QVERIFY(g1.gen == vv::GenKind::For);
    QCOMPARE(s(g1.inst.label), std::string("g1"));
    QCOMPARE(s(g1.header), std::string("i in 0 to N - 1"));
    QCOMPARE(g1.body.size(), std::size_t(2));
    QCOMPARE(s(g1.body[0].inst.target), std::string("cell"));
    QVERIFY(g1.body[1].gen == vv::GenKind::If);
    QCOMPARE(s(g1.body[1].header), std::string("W > 4"));
    QCOMPARE(s(g1.body[1].body[0].inst.target), std::string("lc"));
    QCOMPARE(s(a.body[1].header), std::string("MODE = 1"));
    QCOMPARE(s(a.body[2].header), std::string("MODE = 2"));
    QCOMPARE(s(a.body[2].inst.label), std::string("g3"));
    QCOMPARE(s(a.body[3].header), std::string("else"));
    QCOMPARE(s(a.body[3].body[0].inst.target), std::string("c3"));
    const auto& b1 = a.body[4];
    QVERIFY(b1.gen == vv::GenKind::Block);
    QCOMPARE(s(b1.inst.label), std::string("b1"));
    QVERIFY(b1.header.empty());
    QCOMPARE(b1.body.size(), std::size_t(2));
    QVERIFY(b1.body[0].gen == vv::GenKind::Block);
    QCOMPARE(b1.body[0].logic.size(), std::size_t(1));
    QCOMPARE(s(b1.body[1].inst.target), std::string("c9"));
    QVERIFY(a.body[5].gen == vv::GenKind::Case);
    QCOMPARE(s(a.body[5].inst.label), std::string("cg"));
    QCOMPARE(s(a.body[5].header), std::string("a"));
    QVERIFY(a.body[5].body[0].gen == vv::GenKind::For);
    QCOMPARE(s(a.body[6].header), std::string("others"));
    QVERIFY(a.body[6].body.empty());
    QCOMPARE(s(a.body[7].inst.label), std::string("last"));
  }
  void caseAndBlock() {
    const auto p = run(R"(
architecture r of e is
begin
  g : case N generate
    when 0 => y <= a;
    when 1 | 2 =>
      signal t : bit;
    begin
      u : entity work.leaf port map (t);
    end;
    when alt : others => v : entity work.leaf port map (a);
  end generate g;
  b2 : block (clk = '1') is
    signal q : bit;
  begin
    w : entity work.leaf port map (q);
  end block b2;
end;)");
    QVERIFY(p.notes.empty());
    const auto& a = p.ast.archs[0];
    QCOMPARE(a.body.size(), std::size_t(4));
    QCOMPARE(s(a.body[0].header), std::string("0"));
    QCOMPARE(a.body[0].logic.size(), std::size_t(1));
    QCOMPARE(s(a.body[1].header), std::string("1 | 2"));
    QCOMPARE(s(a.body[1].body[0].inst.label), std::string("u"));
    QCOMPARE(s(a.body[2].header), std::string("alt : others"));
    QCOMPARE(s(a.body[2].body[0].inst.label), std::string("v"));
    QVERIFY(a.body[3].gen == vv::GenKind::Block);
    QCOMPARE(s(a.body[3].body[0].inst.label), std::string("w"));
    QCOMPARE(a.sigs.size(), std::size_t(2));
  }
  void fixture() {
    QDirIterator it(QStringLiteral(VV_FIXTURE), {QStringLiteral("*.vhd")}, QDir::Files, QDirIterator::Subdirectories);
    int files = 0;
    std::size_t archs = 0;
    while (it.hasNext()) {
      QFile f(it.next());
      QVERIFY(f.open(QIODevice::ReadOnly));
      const QByteArray b = f.readAll();
      vv::Ast ast;
      const auto notes = vv::parse(std::string_view(b.constData(), static_cast<std::size_t>(b.size())), 0, ast);
      QVERIFY2(notes.empty(), qPrintable(f.fileName()));
      archs += ast.archs.size();
      ++files;
    }
    QCOMPARE(files, 23);
    QCOMPARE(archs, std::size_t(22));
  }
  void localsAndAliases() {
    const auto p = run(R"(
architecture r of e is
  signal r1 : std_logic_vector(7 downto 0) := (others => '0');
  signal b, a : bit := '0';
  signal n;
  alias ra is r1(7 downto 0);
  alias rb : bit is a;
  alias rc is;
  alias rd;
begin
  g : for i in 0 to 1 generate
    signal tmp : unsigned(3 downto 0);
    alias ta is tmp;
  begin
    y <= ra;
    rb <= ta;
    process (ta) begin rb <= ra; end process;
  end generate;
end;)");
    QVERIFY(p.notes.empty());
    const auto& a = p.ast.archs[0];
    QCOMPARE(a.sigs.size(), std::size_t(5));
    std::string names;
    for (const auto& x : a.sigs) names += s(x.name) + (x.bus ? "[" + s(x.range) + "]" + std::to_string(x.width) : "") + " ";
    QCOMPARE(names, std::string("a b n r1[7 downto 0]8 tmp[3 downto 0]4 "));
    QCOMPARE(a.aliases.size(), std::size_t(3));
    QCOMPARE(s(a.aliases[0].first) + s(a.aliases[0].second), std::string("rar1"));
    QCOMPARE(s(a.aliases[1].first) + s(a.aliases[1].second), std::string("rba"));
    QCOMPARE(s(a.aliases[2].first) + s(a.aliases[2].second), std::string("tatmp"));
    const auto& lg = a.body[0].logic;
    QCOMPARE(lg.size(), std::size_t(3));
    QCOMPARE(s(lg[0].writes[0]) + s(lg[0].reads[0]), std::string("yr1"));
    QCOMPARE(s(lg[1].writes[0]) + s(lg[1].reads[0]), std::string("atmp"));
    QCOMPARE(s(lg[2].writes[0]) + s(lg[2].reads[0]), std::string("atmp"));
    QVERIFY(std::find(lg[2].reads.begin(), lg[2].reads.end(), "r1") != lg[2].reads.end());
  }
  void enumsAndCases() {
    const auto p = run(R"(
architecture r of e is
  type st is (Idle, Run, Done);
  type bits is ('0', '1');
  type num is range 0 to 3;
  type bad is (A, 3);
  type;
  type x;
  signal s : st := Idle;
  alias q is s;
begin
  p : process (clk) begin
    case q is
      when Idle => s <= Run;
      when others => case x is when '1' => null; end case;
    end case;
  end process;
  y <= x;
end;)");
    const auto& a = p.ast.archs[0];
    QCOMPARE(a.enums.size(), std::size_t(1));
    QCOMPARE(s(a.enums[0].name), std::string("st"));
    QCOMPARE(a.enums[0].lits.size(), std::size_t(3));
    QCOMPARE(s(a.enums[0].lits[2]), std::string("Done"));
    QCOMPARE(a.sigs.size(), std::size_t(1));
    const auto& pr = a.logic[0];
    QCOMPARE(pr.cases.size(), std::size_t(2));
    QCOMPARE(s(pr.cases[0]) + s(pr.cases[1]), std::string("sx"));
    QVERIFY(pr.body.starts_with("case q is"));
    QVERIFY(pr.body.ends_with("end case;"));
    QVERIFY(a.logic[1].cases.empty() && a.logic[1].body.empty());
    run("architecture r of e is type t is (A");
    run("architecture r of e is type t is");
    run("architecture r of e is begin process begin case");
    run("architecture r of e is begin process begin case s");
  }
  void truncated() {
    QCOMPARE(run("entity").notes.size(), std::size_t(1));
    QCOMPARE(run("entity x is port (a : in").notes.size(), std::size_t(1));
    QCOMPARE(run("entity x is port (a : in bit))").notes.size(), std::size_t(1));
    QCOMPARE(run("package").notes.size(), std::size_t(1));
    QCOMPARE(run("entity x is port (a : in t(1 to").notes.size(), std::size_t(1));
    QCOMPARE(run("package p is").notes.size(), std::size_t(0));
    QCOMPARE(run("package p is end").notes.size(), std::size_t(0));
    QCOMPARE(run("architecture a of e is begin g : for i in 0 to 1").notes.size(), std::size_t(1));
    QCOMPARE(run("architecture a of e is begin g : if c generate u : x; else").notes.size(), std::size_t(1));
    QCOMPARE(run("architecture a of e is begin b : block begin").notes.size(), std::size_t(1));
    QCOMPARE(run("architecture a of e is begin b : block (c").notes.size(), std::size_t(1));
    QCOMPARE(run("architecture a of e is begin g : case x").notes.size(), std::size_t(1));
    QCOMPARE(run("architecture a of e is begin g : case x generate when 0").notes.size(), std::size_t(1));
    QCOMPARE(run("architecture a of e is alias x").notes.size(), std::size_t(1));
  }
};

QTEST_GUILESS_MAIN(TParser)
#include "t_parser.moc"

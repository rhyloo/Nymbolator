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
  void truncated() {
    QCOMPARE(run("entity").notes.size(), std::size_t(1));
    QCOMPARE(run("entity x is port (a : in").notes.size(), std::size_t(1));
    QCOMPARE(run("entity x is port (a : in bit))").notes.size(), std::size_t(1));
    QCOMPARE(run("package").notes.size(), std::size_t(1));
    QCOMPARE(run("entity x is port (a : in t(1 to").notes.size(), std::size_t(1));
    QCOMPARE(run("package p is").notes.size(), std::size_t(0));
    QCOMPARE(run("package p is end").notes.size(), std::size_t(0));
  }
};

QTEST_GUILESS_MAIN(TParser)
#include "t_parser.moc"

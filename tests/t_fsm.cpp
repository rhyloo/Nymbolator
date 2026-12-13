#include "fsm.hpp"
#include <QtTest>
#include <string>

namespace {
std::string s(std::string_view v) { return std::string(v); }
std::string dump(const vv::Fsm& m) {
  std::string r = s(m.sig) + ":" + s(m.type) + " init=" + s(m.init) + " [";
  for (const auto x : m.states) r += s(x) + " ";
  r += "]\n";
  for (const auto& t : m.trans) r += s(t.from) + "->" + s(t.to) + (t.cond.empty() ? "" : " si " + t.cond) + "\n";
  return r;
}
vv::Arch arch(std::string_view src, vv::Ast& ast) {
  vv::parse(src, 0, ast);
  return ast.archs.at(0);
}
}

class TFsm : public QObject {
  Q_OBJECT
private slots:
  void twoProcesses() {
    vv::Ast ast;
    const vv::Arch a = arch(R"(architecture r of det is
  type estado is (A, B, C);
  type op_t is (Add, Sub);
  signal actual : estado := A;
  signal proximo : estado;
  signal op : op_t;
begin
  comb : process (x, actual) begin
    case actual is
      when a =>
        y <= '0';
        if x = '1' then
          proximo <= b;
        else
          proximo <= A;
        end if;
      when B | C =>
        if x = '1' and
           z = '0' then proximo <= C;
        elsif x = '0' then
          case z is
            when '1' => proximo <= A;
            when others => op <= Add;
          end case;
        end if;
      when others => proximo <= A;
    end case;
  end process;
  seq : process (clk, rst) begin
    if rst = '1' then
      actual <= B;
    elsif rising_edge(clk) then
      actual <= proximo;
    end if;
  end process;
end;)",
                            ast);
    QCOMPARE(vv::stateTypes(a, {}), std::vector<std::string_view>{"estado"});
    const auto ms = vv::machines(a, {});
    QCOMPARE(ms.size(), std::size_t(1));
    QCOMPARE(dump(ms[0]), std::string("actual:estado init=B [A B C ]\n"
                                      "A->B si x = '1'\n"
                                      "A->A si otro caso\n"
                                      "B->C si x = '1' and z = '0'\n"
                                      "C->C si x = '1' and z = '0'\n"
                                      "B->A si x = '0' · z = '1'\n"
                                      "C->A si x = '0' · z = '1'\n"
                                      "others->A\n"));
  }
  void oneProcess() {
    vv::Ast ast;
    const vv::Arch a = arch(R"(architecture r of m is
  type st is (Idle, Run, Done);
  signal s : st := Run;
begin
  g : if true generate
    p : process (clk) begin
      if rising_edge(clk) then
        case s is
          when Idle => if go = '1' then s <= Run; end if;
          when Run => q <= '1' when go = '1' else '0'; s <= Done;
          when Done => s <= Idle; n <= s;
        end case;
      end if;
    end process;
  end generate;
end;)",
                            ast);
    const auto ms = vv::machines(a, {});
    QCOMPARE(ms.size(), std::size_t(1));
    QCOMPARE(dump(ms[0]), std::string("s:st init=Run [Idle Run Done ]\nIdle->Run si go = '1'\nRun->Done\nDone->Idle\n"));
  }
  void noMachines() {
    vv::Ast ast;
    const vv::Arch a = arch(R"(architecture r of m is
  type st is (Idle, Run);
  signal s : st;
  signal k : bit := '0';
begin
  p : process (s) begin case k is when '0' => null; end case; end process;
  y <= s;
end;)",
                            ast);
    QVERIFY(vv::stateTypes(a, {}).empty());
    QVERIFY(vv::machines(a, {}).empty());
  }
  void entityType() {
    vv::Ast ast;
    vv::parse(R"(entity d is port (x : in bit);
  attribute keep : string;
  type st is (A, B);
end;
entity p is begin end;
architecture r of d is signal s : st; begin
  process (x) begin case s is when A => s <= B; when B => s <= A; end case; end process;
end;)",
              0, ast);
    QCOMPARE(ast.entities.size(), std::size_t(2));
    QCOMPARE(ast.entities[0].enums.size(), std::size_t(1));
    QVERIFY(ast.entities[1].enums.empty());
    QCOMPARE(vv::stateTypes(ast.archs[0], ast.entities[0]), std::vector<std::string_view>{"st"});
    const auto ms = vv::machines(ast.archs[0], ast.entities[0]);
    QCOMPARE(ms.size(), std::size_t(1));
    QCOMPARE(dump(ms[0]), std::string("s:st init= [A B ]\nA->B\nB->A\n"));
    QVERIFY(vv::machines(ast.archs[0], {}).empty());
  }
  void ragged() {
    vv::Arch a;
    a.enums = {{"st", {"A", "B"}}};
    vv::Port p;
    p.name = "s";
    p.type = "st";
    p.def = "x + 1";
    a.sigs = {p};
    vv::Logic l;
    l.cases = {"s", "nope"};
    for (const char* body : {"if then n <= A; end if;", "elsif x then", "when A =>", "case s is when A => if x\tor\r\ny then s <= B; elsif then s <= A; end if;", "case s is when A",
                             "case s is when", "if x", "case", "s <=", "end", "case s is when A => end if; end if; s <= B;"}) {
      l.body = body;
      a.logic.push_back(l);
    }
    QCOMPARE(dump(vv::machines(a, {}).at(0)), std::string("s:st init= [A B ]\nA->B si x or y\nA->A\nA->B\n"));
    l.body = "end if; end case; else s <= B; s <= A;";
    a.logic.push_back(l);
    QCOMPARE(vv::machines(a, {}).at(0).init, std::string_view("B"));
  }
};

QTEST_GUILESS_MAIN(TFsm)
#include "t_fsm.moc"

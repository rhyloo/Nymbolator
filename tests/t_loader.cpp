#include "loader.hpp"
#include <QtTest>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
void put(const fs::path& p, const char* text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << text;
}
std::string s(std::string_view v) { return std::string(v); }
}

class TLoader : public QObject {
  Q_OBJECT
private slots:
  void folder() {
    QTemporaryDir tmp;
    const fs::path r = tmp.path().toStdString();
    put(r / "z.vhd", "entity z is end;");
    put(r / "sub/A.VHDL", "entity a is end;\narchitecture x of a is begin\n$\nend;");
    put(r / ".git/g.vhd", "entity g is end;");
    put(r / "p.runs/r.vhd", "entity r is end;");
    put(r / "p.cache/c.vhd", "entity c is end;");
    put(r / "p.sim/s.vhd", "entity s is end;");
    put(r / ".Xil/x.vhd", "entity x is end;");
    put(r / "work/w.vhd", "entity w is end;");
    put(r / "ip/clk/clk.xci", "<spirit:instanceName>clk</spirit:instanceName>");
    put(r / "ip/bad.xci", "<x/>");
    put(r / "notes.txt", "entity n is end;");
    put(r / "real/l.vhd", "entity l is end;");
    fs::create_directory_symlink(r / "real", r / "link");
    put(r / "secret.vhd", "entity s2 is end;");
    fs::permissions(r / "secret.vhd", fs::perms::none);
    const vv::Project p = vv::loadProject(r);
    QCOMPARE(p.files.size(), std::size_t(5));
    QCOMPARE(p.files[0].path, std::string("ip/bad.xci"));
    QCOMPARE(p.files[1].path, std::string("ip/clk/clk.xci"));
    QCOMPARE(p.files[2].path, std::string("real/l.vhd"));
    QCOMPARE(p.files[3].path, std::string("sub/A.VHDL"));
    QCOMPARE(p.files[4].path, std::string("z.vhd"));
    QCOMPARE(p.ast.entities.size(), std::size_t(3));
    QCOMPARE(p.ast.entities[1].file, 3U);
    QCOMPARE(p.ips.size(), std::size_t(1));
    QCOMPARE(s(p.ips[0].name), std::string("clk"));
    QCOMPARE(p.ips[0].file, 1U);
    QCOMPARE(p.diags.size(), std::size_t(3));
    QCOMPARE(p.diags[0], std::string("secret.vhd: no es un fichero VHDL legible"));
    QCOMPARE(p.diags[1], std::string("ip/bad.xci:1: IP sin instanceName"));
    QCOMPARE(p.diags[2], std::string("sub/A.VHDL:3: carácter no válido"));
    QCOMPARE(p.where(4, 0), std::string("z.vhd:1"));
    fs::permissions(r / "secret.vhd", fs::perms::owner_all);
  }
  void identicalCopies() {
    QTemporaryDir tmp;
    const fs::path r = tmp.path().toStdString();
    const char* sum = "entity sum is port (a : in bit); end;";
    put(r / "AVivado/s.srcs/sources_1/new/Sum.vhd", sum);
    put(r / "Sum.vhd", sum);
    put(r / "a/x.vhd", "entity x is end;");
    put(r / "b/x.vhd", "entity x is end;");
    put(r / "e1.vhd", "");
    put(r / "e2.vhd", "");
    put(r / "d1.vhd", "entity d is end;");
    put(r / "d2.vhd", "entity d is end; ");
    put(r / "ip/c.xci", "<spirit:instanceName>c</spirit:instanceName>");
    put(r / "old/ip/c.xci", "<spirit:instanceName>c</spirit:instanceName>");
    const vv::Project p = vv::loadProject(r);
    std::vector<std::string> paths;
    for (const auto& f : p.files) paths.push_back(f.path);
    QCOMPARE(paths, (std::vector<std::string>{"Sum.vhd", "a/x.vhd", "d1.vhd", "d2.vhd", "e1.vhd", "ip/c.xci"}));
    QVERIFY(p.diags.empty());
    QCOMPARE(p.ast.entities.size(), std::size_t(4));
    QCOMPARE(p.ips.size(), std::size_t(1));
    QCOMPARE(p.ips[0].file, 5U);
  }
  void singleFileAndEmpty() {
    QTemporaryDir tmp;
    const fs::path r = tmp.path().toStdString();
    put(r / "one.vhd", "entity one is end;");
    put(r / "t.txt", "x");
    auto p = vv::loadProject(r / "one.vhd");
    QCOMPARE(p.files.size(), std::size_t(1));
    QCOMPARE(p.files[0].path, std::string("one.vhd"));
    QVERIFY(p.diags.empty());
    p = vv::loadProject(r / "t.txt");
    QCOMPARE(p.diags.size(), std::size_t(2));
    QCOMPARE(p.diags[1], std::string("no hay ficheros VHDL"));
    p = vv::loadProject(r / "nope");
    QCOMPARE(p.diags.size(), std::size_t(2));
    fs::create_directory(r / "empty");
    p = vv::loadProject(r / "empty");
    QCOMPARE(p.diags, std::vector<std::string>{"no hay ficheros VHDL"});
  }
  void equivalences() {
    QTemporaryDir tmp;
    const fs::path r = tmp.path().toStdString();
    put(r / ".h.vhd", "entity h is end;");
    put(r / ".vhd", "entity dot is end;");
    put(r / "B.vhd", "entity b is end;");
    put(r / "a.vhd", "entity a is end;");
    put(r / "z.vhd", "entity z is end;");
    put(r / "\xc3\xb1.vhd", "entity n is end;");
    put(r / "data/t.txt", "entity lf is end;");
    fs::create_symlink(r / "data/t.txt", r / "lf.vhd");
    put(r / "locked/q.vhd", "entity q is end;");
    fs::permissions(r / "locked", fs::perms::none);
    const vv::Project p = vv::loadProject(r);
    fs::permissions(r / "locked", fs::perms::owner_all);
    std::vector<std::string> paths;
    for (const auto& f : p.files) paths.push_back(f.path);
    QCOMPARE(paths, (std::vector<std::string>{".h.vhd", "B.vhd", "a.vhd", "lf.vhd", "z.vhd", "\xc3\xb1.vhd"}));
    QVERIFY(p.diags.empty());
    QCOMPARE(p.files[3].text, std::string("entity lf is end;"));
  }
  void fixture() {
    const vv::Project p = vv::loadProject(VV_FIXTURE);
    QVERIFY(p.diags.empty());
    QCOMPARE(p.files.size(), std::size_t(29));
    QCOMPARE(p.ips.size(), std::size_t(6));
  }
};

QTEST_GUILESS_MAIN(TLoader)
#include "t_loader.moc"

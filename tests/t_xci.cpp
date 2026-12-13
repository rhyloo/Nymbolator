#include "xci.hpp"
#include <QtTest>
#include <string>

namespace {
std::string s(std::string_view v) { return std::string(v); }
}

class TXci : public QObject {
  Q_OBJECT
private slots:
  void fixture() {
    QFile f(QStringLiteral(VV_FIXTURE "/ip/frame_buffer/blk_mem_gen_1.xci"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray b = f.readAll();
    std::vector<vv::Ip> ips;
    const auto notes = vv::scanXci(std::string_view(b.constData(), static_cast<std::size_t>(b.size())), 3, ips);
    QVERIFY(notes.empty());
    QCOMPARE(ips.size(), std::size_t(1));
    const auto& ip = ips[0];
    QCOMPARE(s(ip.name), std::string("blk_mem_gen_1"));
    QCOMPARE(s(ip.vendor) + ":" + s(ip.library) + ":" + s(ip.ipName) + ":" + s(ip.version), std::string("xilinx.com:ip:blk_mem_gen:8.4"));
    QCOMPARE(ip.file, 3U);
    QCOMPARE(ip.params.size(), std::size_t(12));
    QCOMPARE(s(ip.params[0].first), std::string("Enable_B"));
  }
  void minimal() {
    std::vector<vv::Ip> ips;
    const std::string_view x = R"(<a><spirit:instanceName>clk</spirit:instanceName>
<spirit:configurableElementValue spirit:referenceId="PARAM_VALUE.A">1</spirit:configurableElementValue>
<spirit:configurableElementValue spirit:referenceId="PARAM_VALUE.B"/>
<spirit:configurableElementValue spirit:referenceId="MODELPARAM_VALUE.A">2</spirit:configurableElementValue>
<spirit:configurableElementValue spirit:referenceId="PARAM_VALUE.C">3</spirit:configurableElementValue>
<spirit:configurableElementValue>4</spirit:configurableElementValue>
<xilinx:configElementInfo xilinx:referenceId="PARAM_VALUE.A" xilinx:valueSource="user"/>
<xilinx:configElementInfo xilinx:referenceId="PARAM_VALUE.B" xilinx:valueSource="user"/>
<xilinx:configElementInfo xilinx:referenceId="MODELPARAM_VALUE.A" xilinx:valueSource="user"/>
<xilinx:configElementInfo xilinx:referenceId="PARAM_VALUE.C" xilinx:valueSource="default"/>
<xilinx:configElementInfo xilinx:referenceId="PARAM_VALUE.D"/>)";
    QVERIFY(vv::scanXci(x, 0, ips).empty());
    QCOMPARE(ips.size(), std::size_t(1));
    QVERIFY(ips[0].vendor.empty());
    QCOMPARE(ips[0].params.size(), std::size_t(2));
    QCOMPARE(s(ips[0].params[0].first), std::string("A"));
    QCOMPARE(s(ips[0].params[0].second), std::string("1"));
    QCOMPARE(s(ips[0].params[1].first), std::string("B"));
    QVERIFY(ips[0].params[1].second.empty());
  }
  void broken() {
    std::vector<vv::Ip> ips;
    auto n = vv::scanXci("<x/>", 0, ips);
    QCOMPARE(n.size(), std::size_t(1));
    QCOMPARE(n[0].msg, std::string("IP without instanceName"));
    n = vv::scanXci("<spirit:instanceName>a</spirit:instanceName><spirit:componentRef spirit:vendor=\"v", 0, ips);
    QCOMPARE(n.size(), std::size_t(1));
    QCOMPARE(n[0].msg, std::string("truncated XML"));
    QCOMPARE(ips.size(), std::size_t(1));
    n = vv::scanXci("<spirit:instanceName>a", 0, ips);
    QVERIFY(n.empty());
    QCOMPARE(s(ips[1].name), std::string("a"));
  }
};

QTEST_GUILESS_MAIN(TXci)
#include "t_xci.moc"

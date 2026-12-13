#pragma once
#include "layout.hpp"
#include <QTransform>
#include <QWidget>
#include <utility>

class DiagramView : public QWidget {
  Q_OBJECT
public:
  explicit DiagramView(QWidget* parent = nullptr);
  void setContent(const vv::Level* level, vv::Geometry geo, const QString& title);
  void fit();
  void select(int block);
  void selectNet(int net);
  void centerOn(const vv::Rect& r);
  [[nodiscard]] bool exportTo(const QString& file) const;
  [[nodiscard]] int selected() const { return selected_; }
  [[nodiscard]] int selectedNet() const { return net_; }
  [[nodiscard]] int blockAt(QPoint p) const;
  [[nodiscard]] int netAt(QPoint p) const;
  [[nodiscard]] int segAt(QPoint p) const;
  [[nodiscard]] QString netName(int net) const;
  [[nodiscard]] const QTransform& view() const { return view_; }
  [[nodiscard]] const vv::Geometry& geometry() const { return geo_; }
  [[nodiscard]] vv::TextMetrics textMetric() const;

Q_SIGNALS:
  void blockSelected(int block);
  void blockEntered(int block);
  void netSelected(int net);

protected:
  void paintEvent(QPaintEvent* e) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;
  void wheelEvent(QWheelEvent* e) override;
  void keyPressEvent(QKeyEvent* e) override;
  bool focusNextPrevChild(bool next) override;
  void mouseDoubleClickEvent(QMouseEvent* e) override;

private:
  void render(QPainter& p, const QTransform& t, const QRect& area) const;
  [[nodiscard]] std::pair<int, int> pinAt(QPoint p) const;
  void drawSeg(QPainter& p, const vv::Seg& s, bool hi) const;
  void drawBlock(QPainter& p, int b) const;
  void drawBox(QPainter& p, const vv::Block& k, const QRect& r, bool sel) const;
  void drawPort(QPainter& p, std::size_t i) const;
  void drawLabel(QPainter& p, const vv::Label& l) const;

  const vv::Level* level_ = nullptr;
  vv::Geometry geo_;
  QString title_;
  QTransform view_;
  int selected_ = -1;
  int net_ = -1;
  bool dragging_ = false;
  bool moved_ = false;
  QPoint last_;
};

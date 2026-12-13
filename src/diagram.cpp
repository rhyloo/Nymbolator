#include "diagram.hpp"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <QWheelEvent>

namespace {

constexpr int marker = 5;
constexpr int textGap = 4;
constexpr double minZoom = 0.1;
constexpr double maxZoom = 8.0;
constexpr int fitMargin = 10;
constexpr double zoomStep = 1.15;
constexpr double wheelUnit = 120.0;
constexpr int busWidth = 2;
constexpr int selWidth = 3;
constexpr QSize minSize(200, 150);
const QColor ink(0x20, 0x20, 0x20);
const QColor accent(0x1f, 0x6f, 0xd0);
const QColor warn(0xc0, 0x40, 0x20);
const QColor blackBox(0xd8, 0xd8, 0xd8);
const QColor group(0x80, 0x80, 0x80);

QString qs(std::string_view s) { return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size())); }
QRect qr(const vv::Rect& r) { return {r.x, r.y, r.w, r.h}; }
QPoint qp(vv::Pt p) { return {p.x, p.y}; }

}

DiagramView::DiagramView(QWidget* parent) : QWidget(parent) {
  setFocusPolicy(Qt::StrongFocus);
  setMinimumSize(minSize);
}

std::function<int(std::string_view)> DiagramView::textMetric() const {
  return [fm = fontMetrics()](std::string_view s) { return fm.horizontalAdvance(qs(s)); };
}

void DiagramView::setContent(const vv::Level* level, vv::Geometry geo, const QString& title) {
  level_ = level;
  geo_ = std::move(geo);
  title_ = title;
  selected_ = -1;
  fit();
}

void DiagramView::fit() {
  const QRect f = qr(geo_.frame).adjusted(-fitMargin, -fitMargin, fitMargin, fitMargin);
  const double s = std::clamp(std::min(width() / static_cast<double>(f.width()), height() / static_cast<double>(f.height())), minZoom, maxZoom);
  view_ = QTransform::fromTranslate(-f.center().x(), -f.center().y()) * QTransform::fromScale(s, s) * QTransform::fromTranslate(QRectF(rect()).center().x(), QRectF(rect()).center().y());
  update();
}

void DiagramView::select(int block) {
  selected_ = block;
  update();
  Q_EMIT blockSelected(block);
}

int DiagramView::blockAt(QPoint p) const {
  const QPoint s = view_.inverted().map(p);
  for (int b = static_cast<int>(geo_.boxes.size()) - 1; b >= 0; --b)
    if (geo_.boxes[b].contains({s.x(), s.y()})) return b;
  return -1;
}

void DiagramView::mousePressEvent(QMouseEvent* e) {
  if (e->button() == Qt::BackButton || e->button() == Qt::ForwardButton) {
    e->ignore();
    return;
  }
  dragging_ = e->button() == Qt::LeftButton && blockAt(e->position().toPoint()) < 0;
  moved_ = false;
  last_ = e->position().toPoint();
}

void DiagramView::mouseMoveEvent(QMouseEvent* e) {
  if (!dragging_) return;
  const QPoint d = e->position().toPoint() - last_;
  last_ = e->position().toPoint();
  moved_ = true;
  view_ *= QTransform::fromTranslate(d.x(), d.y());
  update();
}

void DiagramView::mouseReleaseEvent(QMouseEvent* e) {
  dragging_ = false;
  if (e->button() == Qt::LeftButton && !moved_) select(blockAt(e->position().toPoint()));
}

void DiagramView::keyPressEvent(QKeyEvent* e) {
  if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && selected_ >= 0) {
    Q_EMIT blockEntered(selected_);
    return;
  }
  QWidget::keyPressEvent(e);
}

bool DiagramView::focusNextPrevChild(bool next) {
  const int n = static_cast<int>(geo_.boxes.size());
  if (n == 0) return QWidget::focusNextPrevChild(next);
  select(selected_ < 0 ? (next ? 0 : n - 1) : (selected_ + (next ? 1 : n - 1)) % n);
  return true;
}

void DiagramView::wheelEvent(QWheelEvent* e) {
  const double cur = view_.m11();
  const double next = std::clamp(cur * std::pow(zoomStep, e->angleDelta().y() / wheelUnit), minZoom, maxZoom);
  const QPointF p = e->position();
  view_ *= QTransform::fromTranslate(-p.x(), -p.y()) * QTransform::fromScale(next / cur, next / cur) * QTransform::fromTranslate(p.x(), p.y());
  update();
}

void DiagramView::mouseDoubleClickEvent(QMouseEvent* e) {
  const int b = blockAt(e->position().toPoint());
  if (b >= 0) Q_EMIT blockEntered(b);
}

void DiagramView::drawPin(QPainter& p, vv::Pt at, vv::Side side, const vv::Pin& pin, bool frame) const {
  const int in = side == vv::Side::Left ? 1 : -1;
  const int dir = frame ? -in : in;
  const QPoint c = qp(at);
  QPolygon shape;
  if (pin.dir == vv::Dir::In) {
    shape << c + QPoint(0, -marker) << c + QPoint(dir * marker, 0) << c + QPoint(0, marker);
  } else if (pin.dir == vv::Dir::Out || pin.dir == vv::Dir::Buffer) {
    shape << c + QPoint(dir * marker, -marker) << c << c + QPoint(dir * marker, marker);
  } else if (pin.dir == vv::Dir::Inout) {
    shape << c + QPoint(0, -marker) << c + QPoint(marker, 0) << c + QPoint(0, marker) << c + QPoint(-marker, 0);
  }
  p.setPen(QPen(ink, 1));
  p.setBrush(ink);
  if (shape.isEmpty()) {
    p.setBrush(Qt::white);
    p.drawEllipse(c, marker - 1, marker - 1);
  } else {
    p.drawPolygon(shape);
  }
  const QString name = qs(pin.name) + (pin.width.empty() ? QString() : QLatin1Char(' ') + QString::fromStdString(pin.width));
  const int w = fontMetrics().horizontalAdvance(name);
  const int dy = fontMetrics().ascent() / 2 - 1;
  if (side == vv::Side::Bottom) {
    p.drawText(c + QPoint(-w / 2, -marker - textGap), name);
  } else {
    const int inside = frame ? in : -in;
    p.drawText(c + QPoint(inside > 0 ? marker + textGap : -marker - textGap - w, dy), name);
  }
}

void DiagramView::drawBlock(QPainter& p, int b) const {
  const vv::Block& k = level_->blocks[b];
  const QRect r = qr(geo_.boxes[b]);
  QPen pen(ink, b == selected_ ? selWidth : 1);
  pen.setColor(b == selected_ ? accent : ink);
  if (k.kind == vv::BlockKind::Group) {
    pen.setStyle(Qt::DashLine);
    if (b != selected_) pen.setColor(group);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, marker, marker);
  } else {
    if (k.kind == vv::BlockKind::BlackBox) pen.setStyle(Qt::DashLine);
    p.setPen(pen);
    p.setBrush(Qt::white);
    p.drawRect(r);
    if (k.kind == vv::BlockKind::BlackBox) p.fillRect(r.adjusted(1, 1, 0, 0), QBrush(blackBox, Qt::BDiagPattern));
  }
  p.setPen(ink);
  p.drawText(r.adjusted(vv::geo::pad, 0, -vv::geo::pad, 0), Qt::AlignTop | Qt::AlignLeft, QString::fromStdString(k.label));
  if (k.bind.ip) p.drawText(r.adjusted(0, 0, -vv::geo::pad, 0), Qt::AlignTop | Qt::AlignRight, QStringLiteral("IP"));
  for (std::size_t i = 0; i < k.pins.size(); ++i) drawPin(p, geo_.pins[b][i], geo_.pinSides[b][i], k.pins[i], false);
}

void DiagramView::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.fillRect(rect(), Qt::white);
  if (!level_) return;
  p.setTransform(view_);
  p.setPen(QPen(ink, busWidth));
  p.setBrush(Qt::NoBrush);
  p.drawRect(qr(geo_.frame));
  p.drawText(qr(geo_.frame).adjusted(vv::geo::pad, textGap, 0, 0), Qt::AlignTop | Qt::AlignLeft, title_);
  for (std::size_t i = 0; i < level_->ports.size(); ++i) drawPin(p, geo_.ports[i], geo_.portSides[i], level_->ports[i], true);
  for (std::size_t b = 0; b < level_->blocks.size(); ++b)
    if (level_->blocks[b].kind == vv::BlockKind::Group) drawBlock(p, static_cast<int>(b));
  for (const auto& w : geo_.wires) {
    QPen pen(w.marked ? warn : ink, w.bus ? busWidth : 1);
    if (w.marked) pen.setStyle(Qt::DashLine);
    p.setPen(pen);
    QPolygon line;
    for (const auto& pt : w.pts) line << qp(pt);
    p.drawPolyline(line);
    const QPoint a = line.front();
    const QPoint z = line.back();
    if (w.bus) p.drawLine(a + QPoint(textGap + marker, marker), a + QPoint(textGap + 2 * marker, -marker));
    if (w.marked && w.pts.size() == 2) {
      p.drawLine(z + QPoint(-marker, -marker), z + QPoint(marker, marker));
      p.drawLine(z + QPoint(-marker, marker), z + QPoint(marker, -marker));
    }
    const QString text = QString::fromStdString(w.label);
    const int tw = fontMetrics().horizontalAdvance(text);
    const bool left = w.pts.size() == 2 ? z.x() < a.x() : true;
    const QPoint anchor = w.pts.size() == 2 ? z : line[1];
    p.drawText(anchor + QPoint(left ? -tw - textGap : textGap, -textGap), text);
  }
  for (std::size_t b = 0; b < level_->blocks.size(); ++b)
    if (level_->blocks[b].kind != vv::BlockKind::Group) drawBlock(p, static_cast<int>(b));
}

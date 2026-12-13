#include "diagram.hpp"
#include "palette.hpp"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPdfWriter>
#include <QToolTip>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace {

constexpr int marker = vv::geo::marker;
constexpr double minZoom = 0.1;
constexpr double maxZoom = 8.0;
constexpr int fitMargin = 24;
constexpr double zoomStep = 1.15;
constexpr double wheelUnit = 120.0;
constexpr double bitWidth = 1.5;
constexpr double busWidth = 3.0;
constexpr int frameWidth = 2;
constexpr int selWidth = 2;
constexpr int tickAt = 10;
constexpr int dot = 3;
constexpr int arrow = 16;
constexpr int arrowBody = 10;
constexpr int arrowHalf = 5;
constexpr double maxText = 3.0;
constexpr double minText = 7.0;
constexpr double half = 2.0;
constexpr double hiWidth = 3.0;
constexpr double pinHit = 6.0;
constexpr double segHit = 4.0;
constexpr QSize minSize(200, 150);
constexpr int imageScale = 2;
constexpr int pdfDpi = 72;

QColor col(std::uint32_t rgb) { return QColor::fromRgb(static_cast<QRgb>(rgb)); }
QString qs(std::string_view s) { return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size())); }
QRect qr(const vv::Rect& r) { return {r.x, r.y, r.w, r.h}; }
QPoint qp(vv::Pt p) { return {p.x, p.y}; }
int sign(int v) { return (v > 0) - (v < 0); }

}

DiagramView::DiagramView(QWidget* parent) : QWidget(parent) {
  setFocusPolicy(Qt::StrongFocus);
  setMouseTracking(true);
  setMinimumSize(minSize);
}

vv::TextMetrics DiagramView::textMetric() const {
  return {[fm = fontMetrics()](std::string_view s) { return fm.horizontalAdvance(qs(s)); }, fontMetrics().height()};
}

void DiagramView::setContent(const vv::Level* level, vv::Geometry geo, const QString& title) {
  level_ = level;
  geo_ = std::move(geo);
  title_ = title;
  selected_ = -1;
  net_ = -1;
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
  net_ = -1;
  update();
  Q_EMIT blockSelected(block);
}

void DiagramView::centerOn(const vv::Rect& r) {
  const QPointF c = view_.map(QRectF(qr(r)).center());
  const QPointF d = QRectF(rect()).center() - c;
  view_ *= QTransform::fromTranslate(d.x(), d.y());
  update();
}

void DiagramView::selectNet(int net) {
  net_ = net;
  selected_ = -1;
  update();
  Q_EMIT netSelected(net);
}

std::pair<int, int> DiagramView::pinAt(QPoint p) const {
  const QPointF s = view_.inverted().map(QPointF(p));
  const double r = pinHit / view_.m11();
  for (std::size_t n = 0; n < level_->nets.size(); ++n) {
    for (const auto& e : level_->nets[n].ends) {
      const vv::Pt at = e.block < 0 ? geo_.ports[e.pin] : geo_.pins[e.block][e.pin];
      if (std::hypot(s.x() - at.x, s.y() - at.y) <= r) return {static_cast<int>(n), e.block};
    }
  }
  return {-1, -1};
}

int DiagramView::netAt(QPoint p) const {
  const int n = pinAt(p).first;
  if (n >= 0) return n;
  const QPointF s = view_.inverted().map(QPointF(p));
  for (const auto& l : geo_.labels)
    if (l.net >= 0 && l.r.contains({static_cast<int>(s.x()), static_cast<int>(s.y())})) return l.net;
  return segAt(p);
}

int DiagramView::segAt(QPoint p) const {
  const QPointF s = view_.inverted().map(QPointF(p));
  const double r = segHit / view_.m11();
  int best = -1;
  double bd = r;
  for (const auto& g : geo_.segs) {
    const double x = std::clamp(s.x(), static_cast<double>(std::min(g.a.x, g.b.x)), static_cast<double>(std::max(g.a.x, g.b.x)));
    const double y = std::clamp(s.y(), static_cast<double>(std::min(g.a.y, g.b.y)), static_cast<double>(std::max(g.a.y, g.b.y)));
    const double d = std::hypot(s.x() - x, s.y() - y);
    if (d <= r && (best < 0 || d < bd)) {
      best = g.net;
      bd = d;
    }
  }
  return best;
}

QString DiagramView::netName(int net) const {
  const vv::Net& n = level_->nets[net];
  return qs(n.name.empty() ? n.ends.front().text : n.name);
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
  if (!dragging_) {
    const int n = segAt(e->position().toPoint());
    if (n >= 0) {
      QToolTip::showText(e->globalPosition().toPoint(), netName(n), this);
    } else {
      QToolTip::hideText();
    }
    return;
  }
  const QPoint d = e->position().toPoint() - last_;
  last_ = e->position().toPoint();
  moved_ = true;
  view_ *= QTransform::fromTranslate(d.x(), d.y());
  update();
}

void DiagramView::mouseReleaseEvent(QMouseEvent* e) {
  dragging_ = false;
  if (e->button() != Qt::LeftButton || moved_) return;
  const int n = level_ ? netAt(e->position().toPoint()) : -1;
  if (n >= 0) {
    selectNet(n);
    return;
  }
  select(blockAt(e->position().toPoint()));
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
  const int step = next ? 1 : n - 1;
  int b = selected_ < 0 ? (next ? 0 : n - 1) : (selected_ + step) % n;
  while (geo_.boxes[b].w == 0) b = (b + step) % n;
  select(b);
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
  const auto [net, owner] = level_ ? pinAt(e->position().toPoint()) : std::pair{-1, -1};
  if (owner >= 0) selectNet(net);
  const int b = owner >= 0 ? owner : blockAt(e->position().toPoint());
  if (b >= 0) Q_EMIT blockEntered(b);
}

void DiagramView::drawSeg(QPainter& p, const vv::Seg& s, bool hi) const {
  QPen pen(col(hi ? vv::pal::current().hi : s.marked ? vv::pal::current().warn : s.bus ? vv::pal::current().bus : vv::pal::current().bit), s.bus ? busWidth : hi ? hiWidth : bitWidth);
  if (s.marked) pen.setStyle(Qt::DashLine);
  p.setPen(pen);
  p.drawLine(qp(s.a), qp(s.b));
  const QPoint d(sign(s.b.x - s.a.x), sign(s.b.y - s.a.y));
  if (s.tick) {
    const QPoint c = qp(s.a) + d * tickAt;
    const QPoint n(d.y() - d.x(), d.x() + d.y());
    p.drawLine(c - n * marker / 2, c + n * marker / 2);
  }
  if (s.cross) {
    pen.setStyle(Qt::SolidLine);
    p.setPen(pen);
    const QPoint c = qp(s.b);
    p.drawLine(c + QPoint(-marker, -marker), c + QPoint(marker, marker));
    p.drawLine(c + QPoint(-marker, marker), c + QPoint(marker, -marker));
  }
}

void DiagramView::drawBlock(QPainter& p, int b) const {
  const vv::Block& k = level_->blocks[b];
  const QRect r = qr(geo_.boxes[b]);
  const bool sel = b == selected_;
  if (k.kind == vv::BlockKind::Group) {
    QPen pen(col(sel ? vv::pal::current().hi : vv::pal::current().groupBorder), sel ? selWidth : 1, Qt::DashLine);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, marker, marker);
    return;
  }
  if (k.kind == vv::BlockKind::Logic) {
    p.setPen(QPen(col(sel ? vv::pal::current().hi : vv::pal::current().blockBorder), sel ? selWidth : 1));
    p.setBrush(col(vv::pal::current().blockHead));
    p.drawRoundedRect(r, marker, marker);
  } else {
    drawBox(p, k, r, sel);
  }
  p.setBrush(col(vv::pal::current().blockBorder));
  p.setPen(Qt::NoPen);
  for (std::size_t i = 0; i < k.pins.size(); ++i) {
    const QPoint c = qp(geo_.pins[b][i]);
    const int in = geo_.pinSides[b][i] == vv::Side::Left ? 1 : -1;
    const vv::Dir d = k.pins[i].dir;
    const int tip = d == vv::Dir::In || d == vv::Dir::Unknown ? in : -in;
    p.drawPolygon(QPolygon({c + QPoint(0, -marker / 2 - 1), c + QPoint(tip * marker, 0), c + QPoint(0, marker / 2 + 1)}));
  }
}

void DiagramView::drawBox(QPainter& p, const vv::Block& k, const QRect& r, bool sel) const {
  const bool box = k.kind == vv::BlockKind::BlackBox;
  const QRect head(r.x(), r.y(), r.width(), fontMetrics().height() + 2 * vv::geo::gap);
  p.setPen(Qt::NoPen);
  p.fillRect(r, col(box ? vv::pal::current().ipFill : vv::pal::current().blockFill));
  p.fillRect(head, col(box ? vv::pal::current().ipHead : vv::pal::current().blockHead));
  p.setPen(QPen(col(sel ? vv::pal::current().hi : box ? vv::pal::current().ipBorder : vv::pal::current().blockBorder), sel ? selWidth : 1));
  p.setBrush(Qt::NoBrush);
  p.drawRect(r);
}

void DiagramView::drawPort(QPainter& p, std::size_t i) const {
  const QPoint c = qp(geo_.ports[i]);
  QPolygon shape;
  if (geo_.portSides[i] == vv::Side::Left) {
    shape << c + QPoint(-arrow, -arrowHalf) << c + QPoint(-arrow + arrowBody, -arrowHalf) << c << c + QPoint(-arrow + arrowBody, arrowHalf)
          << c + QPoint(-arrow, arrowHalf);
  } else if (geo_.portSides[i] == vv::Side::Right) {
    shape << c + QPoint(0, -arrowHalf) << c + QPoint(arrowBody, -arrowHalf) << c + QPoint(arrow, 0) << c + QPoint(arrowBody, arrowHalf) << c + QPoint(0, arrowHalf);
  } else {
    shape << c << c + QPoint(arrowHalf, arrowHalf) << c + QPoint(arrowHalf, arrow - arrowHalf) << c + QPoint(0, arrow) << c + QPoint(-arrowHalf, arrow - arrowHalf)
          << c + QPoint(-arrowHalf, arrowHalf);
  }
  p.setPen(Qt::NoPen);
  p.setBrush(col(vv::pal::current().frame));
  p.drawPolygon(shape);
}

void DiagramView::drawLabel(QPainter& p, const vv::Label& l) const {
  std::uint32_t c = vv::pal::current().pinText;
  if (l.kind == vv::LabelKind::Instance || l.kind == vv::LabelKind::Entity) c = vv::pal::current().blockText;
  if (l.kind == vv::LabelKind::Ip) c = vv::pal::current().ipText;
  if (l.kind == vv::LabelKind::Port) c = vv::pal::current().frame;
  if (l.kind == vv::LabelKind::Group) c = vv::pal::current().groupText;
  const vv::AssocKind k = l.kind == vv::LabelKind::Stub ? level_->nets[l.net].ends[0].kind : vv::AssocKind::Resolved;
  if (k == vv::AssocKind::Open || k == vv::AssocKind::Expr) c = vv::pal::current().warn;
  if (l.net >= 0 && l.net == net_) c = vv::pal::current().hiText;
  p.setPen(col(c));
  p.drawText(QPointF(0, fontMetrics().ascent() - l.r.h / half), QString::fromStdString(l.text));
}

void DiagramView::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.fillRect(rect(), col(vv::pal::current().canvas));
  if (level_) render(p, view_, view_.inverted().mapRect(rect()));
}

bool DiagramView::exportTo(const QString& file) const {
  if (!level_) return false;
  const QRect area = qr(geo_.frame).adjusted(-fitMargin, -fitMargin, fitMargin, fitMargin);
  const QTransform origin = QTransform::fromTranslate(-area.x(), -area.y());
  QFont f = font();
  f.setPixelSize(QFontInfo(font()).pixelSize());
  if (file.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
    QPdfWriter pdf(file);
    pdf.setResolution(pdfDpi);
    pdf.setPageSize(QPageSize(QSizeF(area.size()), QPageSize::Point));
    pdf.setPageMargins(QMarginsF());
    QPainter p;
    if (!p.begin(&pdf)) return false;
    p.setFont(f);
    p.fillRect(QRect(QPoint(), area.size()), col(vv::pal::current().canvas));
    render(p, origin, area);
    return true;
  }
  QImage img(area.size() * imageScale, QImage::Format_RGB32);
  img.fill(col(vv::pal::current().canvas));
  QPainter p(&img);
  p.setFont(f);
  render(p, origin * QTransform::fromScale(imageScale, imageScale), area);
  p.end();
  return img.save(file, "PNG");
}

void DiagramView::render(QPainter& p, const QTransform& t, const QRect& area) const {
  p.setRenderHint(QPainter::Antialiasing);
  p.setTransform(t);
  const QRect f = qr(geo_.frame);
  p.setPen(QPen(col(vv::pal::current().frame), frameWidth));
  p.setBrush(Qt::NoBrush);
  p.drawRect(f);
  p.drawText(QRect(f.x() + vv::geo::pad, f.y(), f.width(), geo_.title), Qt::AlignLeft | Qt::AlignVCenter, title_);
  for (std::size_t i = 0; i < geo_.ports.size(); ++i) drawPort(p, i);
  const QRect vis = area.adjusted(-arrow, -arrow, arrow, arrow);
  const auto shown = [&](int b) { return vis.intersects(qr(geo_.boxes[b])); };
  for (std::size_t b = 0; b < level_->blocks.size(); ++b)
    if (level_->blocks[b].kind == vv::BlockKind::Group && shown(static_cast<int>(b))) drawBlock(p, static_cast<int>(b));
  for (const auto& s : geo_.segs)
    if (vis.intersects(QRect(qp(s.a), qp(s.b)).normalized().adjusted(-1, -1, 1, 1))) drawSeg(p, s, false);
  for (const auto& s : geo_.segs)
    if (s.net == net_) drawSeg(p, s, true);
  p.setPen(Qt::NoPen);
  for (const auto& j : geo_.junctions) {
    const bool bus = std::any_of(geo_.segs.begin(), geo_.segs.end(), [&](const vv::Seg& s) { return s.net == j.net && s.bus; });
    p.setBrush(col(j.net == net_ ? vv::pal::current().hi : bus ? vv::pal::current().bus : vv::pal::current().bit));
    p.drawEllipse(qp(j.at), dot, dot);
  }
  for (std::size_t b = 0; b < level_->blocks.size(); ++b)
    if (level_->blocks[b].kind != vv::BlockKind::Group && shown(static_cast<int>(b))) drawBlock(p, static_cast<int>(b));
  if (t.m11() * fontMetrics().height() < minText) {
    p.setTransform(QTransform());
    for (std::size_t b = 0; b < level_->blocks.size(); ++b) {
      const vv::Block& k = level_->blocks[b];
      const QString name = qs(k.name());
      if (k.kind == vv::BlockKind::Group || name == QStringLiteral("<=") || !shown(static_cast<int>(b))) continue;
      QRect r = p.fontMetrics().boundingRect(name).adjusted(-vv::geo::gap, 0, vv::geo::gap, 0);
      r.moveCenter(t.mapRect(qr(geo_.boxes[b])).center());
      p.fillRect(r, col(vv::pal::current().blockHead));
      p.setPen(col(static_cast<int>(b) == selected_ ? vv::pal::current().hi : vv::pal::current().blockText));
      p.drawText(r, Qt::AlignCenter, name);
    }
    return;
  }
  const double k = std::min(1.0, maxText / t.m11());
  for (const auto& l : geo_.labels) {
    if (!vis.intersects(qr(l.r))) continue;
    p.setTransform(QTransform(k, 0, 0, k, l.r.x, l.r.y + l.r.h / half) * t);
    drawLabel(p, l);
  }
}

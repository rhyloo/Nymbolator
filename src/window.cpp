#include "window.hpp"
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMimeData>
#include <QStatusBar>
#include <QShortcut>
#include <QToolBar>
#include <QVBoxLayout>

namespace {
QString qs(std::string_view s) { return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size())); }
}

MainWindow::MainWindow() : view_(new DiagramView), warnings_(new QLabel(this)), crumbs_(new QLabel) {
  setWindowTitle(QStringLiteral("vhdlview"));
  setAcceptDrops(true);
  auto* central = new QWidget(this);
  auto* lay = new QVBoxLayout(central);
  lay->setContentsMargins(0, 0, 0, 0);
  lay->addWidget(crumbs_);
  lay->addWidget(view_, 1);
  setCentralWidget(central);
  crumbs_->setTextFormat(Qt::RichText);
  crumbs_->setContentsMargins(vv::geo::pad, vv::geo::pad / 2, vv::geo::pad, vv::geo::pad / 2);
  connect(crumbs_, &QLabel::linkActivated, this, [this](const QString& i) {
    Path p = history_[at_];
    p.resize(i.toULongLong() + 1);
    navigate(std::move(p));
  });
  connect(view_, &DiagramView::blockEntered, this, &MainWindow::enter);
  connect(new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Left), this), &QShortcut::activated, this, &MainWindow::back);
  connect(new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Right), this), &QShortcut::activated, this, &MainWindow::forward);
  connect(new QShortcut(QKeySequence(Qt::Key_Backspace), this), &QShortcut::activated, this, &MainWindow::up);
  statusBar()->addPermanentWidget(warnings_);
  warnings_->hide();
  QToolBar* tb = addToolBar(QStringLiteral("principal"));
  tb->setObjectName(QStringLiteral("principal"));
  QAction* folder = tb->addAction(QStringLiteral("Abrir carpeta…"), this, [this] { openDialog(true); });
  folder->setObjectName(QStringLiteral("openFolder"));
  folder->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
  QAction* file = tb->addAction(QStringLiteral("Abrir fichero…"), this, [this] { openDialog(false); });
  file->setObjectName(QStringLiteral("openFile"));
  file->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
  QAction* fit = tb->addAction(QStringLiteral("Ajustar"), view_, &DiagramView::fit);
  fit->setObjectName(QStringLiteral("fit"));
  fit->setShortcut(QKeySequence(QStringLiteral("Ctrl+0")));
}

void MainWindow::openDialog(bool folder) {
  auto* d = new QFileDialog(this, folder ? QStringLiteral("Abrir carpeta") : QStringLiteral("Abrir fichero"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setFileMode(folder ? QFileDialog::Directory : QFileDialog::ExistingFile);
  if (!folder) d->setNameFilter(QStringLiteral("VHDL (*.vhd *.vhdl)"));
  connect(d, &QFileDialog::fileSelected, this, &MainWindow::load);
  d->open();
}

bool MainWindow::acceptable(const QMimeData* m) {
  const auto urls = m->urls();
  if (urls.size() != 1 || !urls[0].isLocalFile()) return false;
  const QFileInfo fi(urls[0].toLocalFile());
  const QString ext = fi.suffix().toLower();
  return fi.isDir() || ext == QStringLiteral("vhd") || ext == QStringLiteral("vhdl");
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
  if (acceptable(e->mimeData())) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e) {
  if (!acceptable(e->mimeData())) return;
  e->acceptProposedAction();
  load(e->mimeData()->urls()[0].toLocalFile());
}

void MainWindow::load(const QString& path) {
  view_->setContent(nullptr, {}, {});
  history_.clear();
  at_ = 0;
  crumbs_->clear();
  level_ = {};
  design_ = {};
  project_ = std::make_unique<vv::Project>(vv::loadProject(path.toStdString()));
  design_ = vv::elaborate(*project_);
  base_ = project_->diags;
  base_.insert(base_.end(), design_.diags.begin(), design_.diags.end());
  diags_ = base_;
  showDiags();
  if (design_.top >= 0) {
    setTop(design_.top);
    return;
  }
  if (design_.tied.empty()) return;
  QStringList names;
  for (const int e : design_.tied) names << qs(project_->ast.entities[e].name);
  auto* d = new QInputDialog(this);
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle(QStringLiteral("Elegir top"));
  d->setLabelText(QStringLiteral("Varias entidades empatan como top:"));
  d->setComboBoxItems(names);
  connect(d, &QInputDialog::textValueSelected, this, [this](const QString& n) { setTop(design_.find(n.toStdString())); });
  d->open();
}

void MainWindow::setTop(int ent) {
  history_ = {{{design_.root(ent), qs(project_->ast.entities[ent].name)}}};
  at_ = 0;
  showLevel();
}

void MainWindow::navigate(Path p) {
  history_.resize(at_ + 1);
  history_.push_back(std::move(p));
  at_ = history_.size() - 1;
  showLevel();
}

void MainWindow::showLevel() {
  const Path& p = history_[at_];
  level_ = vv::buildLevel(design_, p.back().bind);
  const vv::Entity& e = project_->ast.entities[level_.ent];
  view_->setContent(&level_, vv::layout(level_, view_->textMetric()), qs(e.name));
  crumbs_->setText(crumbs());
  diags_ = base_;
  diags_.insert(diags_.end(), level_.diags.begin(), level_.diags.end());
  showDiags();
}

QString MainWindow::crumbs() const {
  QStringList parts;
  const Path& p = history_[at_];
  for (std::size_t i = 0; i < p.size(); ++i)
    parts << (i + 1 < p.size() ? QStringLiteral("<a href=\"%1\">%2</a>").arg(i).arg(p[i].name.toHtmlEscaped()) : p[i].name.toHtmlEscaped());
  return parts.join(QStringLiteral(" / "));
}

void MainWindow::enter(int block) {
  const vv::Block& b = level_.blocks[block];
  if (!b.enterable()) return;
  Path p = history_[at_];
  p.push_back({b.bind, qs(b.inst->label)});
  navigate(std::move(p));
}

void MainWindow::back() {
  if (at_ == 0) return;
  --at_;
  showLevel();
}

void MainWindow::forward() {
  if (at_ + 1 >= history_.size()) return;
  ++at_;
  showLevel();
}

void MainWindow::up() {
  if (history_.empty() || history_[at_].size() < 2) return;
  Path p = history_[at_];
  p.pop_back();
  navigate(std::move(p));
}

void MainWindow::mousePressEvent(QMouseEvent* e) {
  if (e->button() == Qt::BackButton) back();
  if (e->button() == Qt::ForwardButton) forward();
}

void MainWindow::showDiags() {
  warnings_->setVisible(!diags_.empty());
  if (diags_.empty()) {
    statusBar()->clearMessage();
    return;
  }
  QString all;
  for (const auto& d : diags_) all += qs(d) + QLatin1Char('\n');
  warnings_->setText(QStringLiteral("%1 avisos").arg(diags_.size()));
  warnings_->setToolTip(all.trimmed());
  statusBar()->showMessage(qs(diags_.front()) + (diags_.size() > 1 ? QStringLiteral(" (+%1 más)").arg(diags_.size() - 1) : QString()));
}

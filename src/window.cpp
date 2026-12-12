#include "window.hpp"
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMimeData>
#include <QStatusBar>
#include <QToolBar>

namespace {
QString qs(std::string_view s) { return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size())); }
}

MainWindow::MainWindow() : view_(new DiagramView(this)), warnings_(new QLabel(this)) {
  setWindowTitle(QStringLiteral("vhdlview"));
  setAcceptDrops(true);
  setCentralWidget(view_);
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
  level_ = vv::buildLevel(design_, design_.root(ent));
  view_->setContent(&level_, vv::layout(level_, view_->textMetric()), qs(project_->ast.entities[ent].name));
  diags_ = base_;
  diags_.insert(diags_.end(), level_.diags.begin(), level_.diags.end());
  showDiags();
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

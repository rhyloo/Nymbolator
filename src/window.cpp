#include "window.hpp"
#include "fsm.hpp"
#include "lexer.hpp"
#include "palette.hpp"
#include "text.hpp"
#include <algorithm>
#include <array>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QStatusBar>
#include <QSyntaxHighlighter>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
QString qs(std::string_view s) { return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size())); }

QString confDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/nymbolator"); }

QString confPath() { return confDir() + QStringLiteral("/nymbolator.conf"); }

std::vector<vv::pal::Theme> allThemes() {
  auto v = vv::pal::builtins();
  const auto own = vv::pal::load((confDir() + QStringLiteral("/themes")).toStdString());
  v.insert(v.end(), own.begin(), own.end());
  return v;
}
constexpr int findWidth = 220;
constexpr int reloadDelay = 300;
constexpr std::size_t maxHops = 32;
constexpr std::size_t foldAbove = 20;

constexpr std::string_view reserved = " abs access after alias all and architecture array assert assume assume_guarantee attribute begin block body buffer bus case component configuration constant context cover default disconnect downto else elsif end entity exit fairness file for force function generate generic group guarded if impure in inertial inout is label library linkage literal loop map mod nand new next nor not null of on open or others out package parameter port postponed procedure process property protected pure range record register reject release rem report restrict restrict_guarantee return rol ror select sequence severity shared signal sla sll sra srl strong subtype then to transport type unaffected units until use variable vmode vprop vunit wait when while with xnor xor ";

class Syntax : public QSyntaxHighlighter {
public:
  using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
  void highlightBlock(const QString& text) override {
    const QByteArray line = text.toLatin1();
    const vv::pal::Theme& t = vv::pal::current();
    const auto paint = [&](qsizetype from, qsizetype n, std::uint32_t rgb) { setFormat(static_cast<int>(from), static_cast<int>(n), QColor::fromRgb(static_cast<QRgb>(rgb))); };
    std::vector<vv::LexError> errs;
    auto toks = vv::lex({line.constData(), static_cast<std::size_t>(line.size())}, errs);
    toks.pop_back();
    std::size_t after = 0;
    for (const vv::Token& k : toks) {
      std::string w(1, ' ');
      for (const char ch : k.text) w += vv::lower(ch);
      const bool word = k.kind == vv::Tok::Id && reserved.find(w + ' ') != std::string_view::npos;
      if (word || (k.kind != vv::Tok::Id && k.kind != vv::Tok::Delim)) paint(k.off, static_cast<qsizetype>(k.text.size()), word ? t.keyword : t.literal);
      after = k.off + k.text.size();
    }
    const qsizetype c = line.indexOf("--", static_cast<qsizetype>(after));
    if (c >= 0) paint(c, line.size() - c, t.comment);
  }
};
}

MainWindow::MainWindow()
    : view_(new DiagramView), warnings_(new QLabel(this)), crumbs_(new QLabel), details_(new QLabel), tops_(new QComboBox), tree_(new QTreeWidget), find_(new QLineEdit), theme_(new QComboBox), themes_(allThemes()), watch_(new QFileSystemWatcher(this)), code_(new QPlainTextEdit), codeLater_(new QTimer(this)), syntax_(new Syntax(code_->document())) {
  QApplication::setStyle(QStringLiteral("Fusion"));
  setWindowTitle(QStringLiteral("Nymbolator"));
  QTimer::singleShot(0, this, [this] {
    QFont bold = font();
    bold.setBold(true);
    QFontMetrics(bold).horizontalAdvance(windowTitle());
    code_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  });
  codeLater_->setSingleShot(true);
  connect(codeLater_, &QTimer::timeout, this, &MainWindow::applyCode);
  setAcceptDrops(true);
  auto* left = new QWidget;
  auto* lay = new QVBoxLayout(left);
  lay->setContentsMargins(0, 0, 0, 0);
  lay->addWidget(crumbs_);
  lay->addWidget(view_, 1);
  auto* scroll = new QScrollArea;
  scroll->setWidget(details_);
  scroll->setWidgetResizable(true);
  details_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
  details_->setTextFormat(Qt::RichText);
  details_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  details_->setContentsMargins(vv::geo::pad, vv::geo::pad, vv::geo::pad, vv::geo::pad);
  tree_->setHeaderHidden(true);
  code_->setObjectName(QStringLiteral("code"));
  code_->setReadOnly(true);
  code_->setLineWrapMode(QPlainTextEdit::NoWrap);
  const auto dock = [this](const QString& title, QWidget* w, Qt::DockWidgetArea area) {
    auto* d = new QDockWidget(title, this);
    d->setObjectName(title);
    d->setWidget(w);
    addDockWidget(area, d);
  };
  dock(QStringLiteral("Hierarchy"), tree_, Qt::LeftDockWidgetArea);
  dock(QStringLiteral("Details"), scroll, Qt::RightDockWidgetArea);
  dock(QStringLiteral("Code"), code_, Qt::RightDockWidgetArea);
  connect(tree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* i) { goTo(i->data(0, Qt::UserRole).toList(), false); });
  connect(tree_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* i) { goTo(i->data(0, Qt::UserRole).toList(), true); });
  setCentralWidget(left);
  connect(view_, &DiagramView::blockSelected, this, &MainWindow::showDetails);
  connect(view_, &DiagramView::netSelected, this, &MainWindow::showNet);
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
  connect(new QShortcut(QKeySequence::Refresh, this), &QShortcut::activated, this, &MainWindow::reload);
  auto* later = new QTimer(this);
  later->setSingleShot(true);
  later->setInterval(reloadDelay);
  connect(later, &QTimer::timeout, this, &MainWindow::reload);
  connect(watch_, &QFileSystemWatcher::fileChanged, later, qOverload<>(&QTimer::start));
  connect(watch_, &QFileSystemWatcher::directoryChanged, later, qOverload<>(&QTimer::start));
  statusBar()->addPermanentWidget(warnings_);
  warnings_->hide();
  QToolBar* tb = addToolBar(QStringLiteral("main"));
  tb->setObjectName(QStringLiteral("main"));
  struct Act {
    const char* text;
    const char* name;
    const char* key;
  };
  const auto act = [tb](const Act& d) {
    QAction* a = tb->addAction(QString::fromUtf8(d.text));
    a->setObjectName(QString::fromLatin1(d.name));
    a->setShortcut(QKeySequence(QString::fromLatin1(d.key)));
    return a;
  };
  connect(act({.text = "Open folder…", .name = "openFolder", .key = "Ctrl+Shift+O"}), &QAction::triggered, this, [this] { openDialog(true); });
  connect(act({.text = "Open file…", .name = "openFile", .key = "Ctrl+O"}), &QAction::triggered, this, [this] { openDialog(false); });
  connect(act({.text = "Fit", .name = "fit", .key = "Ctrl+0"}), &QAction::triggered, view_, &DiagramView::fit);
  export_ = act({.text = "Export…", .name = "export", .key = "Ctrl+E"});
  connect(export_, &QAction::triggered, this, [this] {
    auto* d = new QFileDialog(this, QStringLiteral("Export"));
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setAcceptMode(QFileDialog::AcceptSave);
    d->setNameFilters({QStringLiteral("PNG (*.png)"), QStringLiteral("PDF (*.pdf)")});
    d->setDefaultSuffix(QStringLiteral("png"));
    connect(d, &QFileDialog::fileSelected, this, [this](const QString& f) {
      statusBar()->showMessage((view_->exportTo(f) ? QStringLiteral("exported to %1") : QStringLiteral("could not export %1")).arg(f));
    });
    d->open();
  });
  export_->setEnabled(false);
  wires_ = act({.text = "Global wires", .name = "wires", .key = "Ctrl+G"});
  wires_->setCheckable(true);
  connect(wires_, &QAction::toggled, this, [this] {
    if (!history_.empty()) draw();
  });
  tb->addSeparator();
  tb->addWidget(new QLabel(QStringLiteral("Theme: ")));
  tb->addWidget(theme_);
  theme_->setObjectName(QStringLiteral("theme"));
  for (const auto& t : themes_) theme_->addItem(QString::fromStdString(t.name));
  const int saved = theme_->findText(QSettings(confPath(), QSettings::IniFormat).value(QStringLiteral("theme")).toString());
  theme_->setCurrentIndex(std::max(saved, 0));
  applyTheme(theme_->currentIndex());
  connect(theme_, &QComboBox::activated, this, [this](int i) {
    applyTheme(i);
    QSettings(confPath(), QSettings::IniFormat).setValue(QStringLiteral("theme"), theme_->itemText(i));
  });
  tb->addSeparator();
  tb->addWidget(new QLabel(QStringLiteral("Top: ")));
  tb->addWidget(tops_);
  tops_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
  tops_->setObjectName(QStringLiteral("tops"));
  connect(tops_, &QComboBox::activated, this, [this](int i) { setTop(tops_->itemData(i).toInt()); });
  tb->addSeparator();
  tb->addWidget(find_);
  find_->setObjectName(QStringLiteral("find"));
  find_->setMaximumWidth(findWidth);
  find_->setPlaceholderText(QStringLiteral("Find (Ctrl+F)"));
  connect(find_, &QLineEdit::returnPressed, this, &MainWindow::findNext);
  connect(find_, &QLineEdit::textEdited, this, [this] {
    hit_ = -1;
    allAt_ = -1;
  });
  for (const int key : {Qt::Key_Return, Qt::Key_Enter})
    connect(new QShortcut(QKeySequence(Qt::SHIFT | key), find_, nullptr, nullptr, Qt::WidgetShortcut), &QShortcut::activated, this, &MainWindow::findAll);
  connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, this, [this] {
    find_->setFocus();
    find_->selectAll();
  });
  restoreState(QSettings(confPath(), QSettings::IniFormat).value(QStringLiteral("window")).toByteArray());
}

void MainWindow::closeEvent(QCloseEvent* e) {
  QSettings(confPath(), QSettings::IniFormat).setValue(QStringLiteral("window"), saveState());
  QMainWindow::closeEvent(e);
}

namespace {

std::vector<int> matches(const vv::Level& l, const QString& t) {
  const int nb = static_cast<int>(l.blocks.size());
  std::vector<int> hits;
  for (int i = 0; i < nb; ++i)
    if (qs(l.blocks[i].name()).contains(t, Qt::CaseInsensitive)) hits.push_back(i);
  for (std::size_t i = 0; i < l.nets.size(); ++i)
    if (!l.nets[i].name.empty() && qs(l.nets[i].name).contains(t, Qt::CaseInsensitive)) hits.push_back(nb + static_cast<int>(i));
  return hits;
}

}

void MainWindow::findNext() {
  const QString t = find_->text();
  if (t.isEmpty()) return;
  const std::vector<int> hits = matches(level_, t);
  if (hits.empty()) {
    statusBar()->showMessage(QStringLiteral("no matches"));
    return;
  }
  hit_ = (hit_ + 1) % static_cast<int>(hits.size());
  focusHit(hits[hit_]);
  statusBar()->showMessage(QStringLiteral("match %1 of %2").arg(hit_ + 1).arg(hits.size()));
}

void MainWindow::findAll() {
  const QString t = find_->text();
  if (t.isEmpty() || history_.empty()) return;
  if (allAt_ < 0) {
    all_.clear();
    std::vector<int> stack{history_[0][0].bind.arch};
    collect(history_[0][0].bind, {}, stack, t);
  }
  if (all_.empty()) {
    statusBar()->showMessage(QStringLiteral("no matches"));
    return;
  }
  allAt_ = (allAt_ + 1) % static_cast<int>(all_.size());
  goTo(all_[allAt_].path, true);
  focusHit(all_[allAt_].at);
  QStringList names;
  for (const Step& s : history_[at_]) names << s.name;
  statusBar()->showMessage(QStringLiteral("match %1 of %2 in the whole design: %3").arg(allAt_ + 1).arg(all_.size()).arg(names.join(QStringLiteral(" / "))));
}

void MainWindow::collect(const vv::Bind& bind, const QVariantList& path, std::vector<int>& stack, const QString& t) {
  const vv::Level l = vv::buildLevel(design_, bind);
  for (const int h : matches(l, t)) all_.push_back({path, h});
  for (std::size_t b = 0; b < l.blocks.size(); ++b) {
    const vv::Block& k = l.blocks[b];
    if (!k.enterable() || std::find(stack.begin(), stack.end(), k.bind.arch) != stack.end()) continue;
    stack.push_back(k.bind.arch);
    QVariantList p = path;
    p << static_cast<int>(b);
    collect(k.bind, p, stack, t);
    stack.pop_back();
  }
}

void MainWindow::focusHit(int h) {
  const int nb = static_cast<int>(level_.blocks.size());
  const vv::Geometry& g = view_->geometry();
  if (h < nb) {
    reveal(h);
    view_->select(h);
    view_->centerOn(g.boxes[h]);
  } else {
    const int n = h - nb;
    view_->selectNet(n);
    QRect r;
    for (const vv::Seg& s : g.segs)
      if (s.net == n) r |= QRect(QPoint(s.a.x, s.a.y), QPoint(s.b.x, s.b.y)).normalized();
    view_->centerOn({r.x(), r.y(), r.width(), r.height()});
  }
}

void MainWindow::openDialog(bool folder) {
  auto* d = new QFileDialog(this, folder ? QStringLiteral("Open folder") : QStringLiteral("Open file"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setFileMode(folder ? QFileDialog::Directory : QFileDialog::ExistingFile);
  if (!folder) d->setNameFilter(QStringLiteral("VHDL (*.vhd *.vhdl)"));
  connect(d, &QFileDialog::fileSelected, this, [this](const QString& f) { load(f); });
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

void MainWindow::load(const QString& path, const QStringList& keep) {
  allAt_ = -1;
  path_ = path;
  view_->setContent(nullptr, {}, {});
  export_->setEnabled(false);
  tree_->clear();
  code_->clear();
  codeFile_ = -1;
  codeLater_->stop();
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
  const QStringList old = watch_->files() + watch_->directories();
  if (!old.isEmpty()) watch_->removePaths(old);
  const QFileInfo root(path);
  const QDir base = root.isDir() ? QDir(path) : root.dir();
  QStringList paths = root.isDir() ? QStringList{path} : QStringList{};
  for (const vv::SourceFile& f : project_->files) paths << base.filePath(qs(f.path));
  watch_->addPaths(paths);
  Q_EMIT loaded();
  tops_->clear();
  for (const int e : design_.proposed) tops_->addItem(qs(project_->ast.entities[e].name), e);
  if (!design_.proposed.empty() && !design_.testbenches.empty()) tops_->insertSeparator(tops_->count());
  for (const int e : design_.testbenches) tops_->addItem(qs(project_->ast.entities[e].name), e);
  tops_->setCurrentIndex(-1);
  const int kept = keep.isEmpty() ? -1 : design_.find(keep.front().toStdString());
  if (kept >= 0 && design_.defaultArch(kept) >= 0) {
    setTop(kept);
    for (qsizetype i = 1; i < keep.size(); ++i) {
      const auto it = std::find_if(level_.blocks.begin(), level_.blocks.end(), [&](const vv::Block& b) { return b.enterable() && qs(b.inst->label) == keep[i]; });
      if (it == level_.blocks.end()) break;
      enter(static_cast<int>(it - level_.blocks.begin()));
    }
    return;
  }
  if (design_.top >= 0) {
    setTop(design_.top);
    return;
  }
  if (design_.tied.empty()) return;
  QStringList names;
  for (const int e : design_.tied) names << qs(project_->ast.entities[e].name);
  auto* d = new QInputDialog(this);
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle(QStringLiteral("Choose top"));
  d->setLabelText(QStringLiteral("Several entities tie as top:"));
  d->setComboBoxItems(names);
  connect(d, &QInputDialog::textValueSelected, this, [this](const QString& n) { setTop(design_.find(n.toStdString())); });
  d->open();
}

void MainWindow::setTop(int ent) {
  allAt_ = -1;
  history_ = {{{design_.root(ent), qs(project_->ast.entities[ent].name)}}};
  at_ = 0;
  tops_->setCurrentIndex(tops_->findData(ent));
  buildTree();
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
  if (p.back().fsm >= 0) {
    const vv::Bind& bd = p.back().bind;
    machine_ = vv::machines(project_->ast.archs[bd.arch], project_->ast.entities[bd.ent])[p.back().fsm];
    vv::Level parent;
    parent.ent = bd.ent;
    parent.arch = bd.arch;
    level_ = vv::stateLevel(machine_, parent);
  } else {
    level_ = vv::buildLevel(design_, p.back().bind);
  }
  const vv::Entity& e = project_->ast.entities[level_.ent];
  open_.assign(level_.blocks.size(), level_.blocks.size() <= foldAbove);
  draw();
  crumbs_->setText(crumbs());
  export_->setEnabled(true);
  if (level_.arch >= 0) {
    const vv::Arch& arch = project_->ast.archs[level_.arch];
    showCode({arch.file, arch.off}, false);
  } else {
    showCode({e.file, e.off}, false);
  }
  details_->clear();
  hit_ = -1;
  QVariantList idx;
  for (std::size_t i = 1; i < p.size(); ++i) idx << p[i].block;
  for (QTreeWidgetItemIterator it(tree_); *it; ++it)
    if ((*it)->data(0, Qt::UserRole).toList() == idx) tree_->setCurrentItem(*it);
  diags_ = base_;
  diags_.insert(diags_.end(), level_.diags.begin(), level_.diags.end());
  showDiags();
}

void MainWindow::applyTheme(int i) {
  const vv::pal::Theme& t = themes_[i];
  vv::pal::use(t);
  const auto c = [](std::uint32_t rgb) { return QColor::fromRgb(static_cast<QRgb>(rgb)); };
  QPalette p;
  p.setColor(QPalette::Window, c(t.canvas));
  p.setColor(QPalette::Base, c(t.blockFill));
  for (const auto r : {QPalette::AlternateBase, QPalette::Button, QPalette::ToolTipBase}) p.setColor(r, c(t.blockHead));
  for (const auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) p.setColor(r, c(t.blockText));
  p.setColor(QPalette::PlaceholderText, c(t.pinText));
  p.setColor(QPalette::Highlight, c(t.bus));
  p.setColor(QPalette::Link, c(t.bus));
  p.setColor(QPalette::HighlightedText, c(t.blockFill));
  QApplication::setPalette(p);
  syntax_->rehighlight();
  view_->update();
}

void MainWindow::draw() {
  shown_ = vv::fold(level_, open_);
  view_->setContent(&shown_, vv::layout(shown_, view_->textMetric(), wires_->isChecked()), qs(project_->ast.entities[level_.ent].name));
}

void MainWindow::reveal(int block) {
  bool closed = false;
  for (int p = level_.blocks[block].parent; p >= 0; p = level_.blocks[p].parent) {
    if (open_[p]) continue;
    open_[p] = true;
    closed = true;
  }
  if (closed) draw();
}

QString MainWindow::crumbs() const {
  QStringList parts;
  const Path& p = history_[at_];
  for (std::size_t i = 0; i < p.size(); ++i)
    parts << (i + 1 < p.size() ? QStringLiteral("<a href=\"%1\">%2</a>").arg(i).arg(p[i].name.toHtmlEscaped()) : p[i].name.toHtmlEscaped());
  return parts.join(QStringLiteral(" / "));
}

namespace {

QString row(const QStringList& cells) {
  QString r = QStringLiteral("<tr>");
  for (const auto& c : cells) r += QStringLiteral("<td>") + c + QStringLiteral("</td>");
  return r + QStringLiteral("</tr>");
}

QString table(QStringList head, const QString& rows) {
  for (auto& h : head) h = QStringLiteral("<b>") + h + QStringLiteral("</b>");
  return QStringLiteral("<table cellspacing=\"0\" cellpadding=\"2\">") + row(head) + rows + QStringLiteral("</table>");
}

QString portRow(const vv::Port& p) {
  static constexpr std::array<const char*, 5> dirs{"in", "out", "inout", "buffer", "linkage"};
  return row({QString::fromLatin1(dirs.at(static_cast<std::size_t>(p.dir))), qs(p.name).toHtmlEscaped(), qs(p.type).toHtmlEscaped(), p.width > 0 ? QString::number(p.width) : QString()});
}

QString genericValue(const vv::Instance& i, const vv::Port& g, std::size_t k) {
  for (std::size_t a = 0; a < i.generics.size(); ++a) {
    const auto& as = i.generics[a];
    if (as.formal.empty() ? a == k : vv::ci_equal(as.formal, g.name)) return qs(as.actual);
  }
  return qs(g.def);
}

}

namespace {

bool touches(const vv::Arch& arch, const vv::Fsm& m, const vv::Logic& l) {
  const auto mine = [&](std::string_view n) {
    return std::any_of(arch.sigs.begin(), arch.sigs.end(), [&](const vv::Port& p) { return vv::ci_equal(p.name, n) && vv::ci_equal(p.type, m.type); });
  };
  return std::any_of(l.reads.begin(), l.reads.end(), mine) || std::any_of(l.writes.begin(), l.writes.end(), mine);
}

QString transRow(const vv::Trans& tr) { return row({qs(tr.from).toHtmlEscaped(), qs(tr.to).toHtmlEscaped(), QString::fromStdString(tr.cond).toHtmlEscaped()}); }

QString transTable(const QString& rows) {
  return rows.isEmpty() ? QStringLiteral("<br>none") : table({QStringLiteral("From"), QStringLiteral("To"), QStringLiteral("Condition")}, rows);
}

QString machinesText(const vv::Arch& arch, const vv::Entity& ent, const vv::Logic& l) {
  QString t;
  for (const auto& m : vv::machines(arch, ent)) {
    if (!touches(arch, m, l)) continue;
    QStringList states;
    for (const auto s : m.states) states << qs(s) + (s == m.init ? QStringLiteral(" (initial)") : QString());
    QString rows;
    for (const auto& tr : m.trans) rows += transRow(tr);
    t += QStringLiteral("<br><br><b>State machine</b><br>%1 : %2<br>States: %3").arg(qs(m.sig), qs(m.type), states.join(QStringLiteral(", "))) + transTable(rows);
  }
  return t;
}

}

void MainWindow::showDetails(int block) {
  if (block < 0) {
    details_->clear();
    return;
  }
  const vv::Block& b = level_.blocks[block];
  const auto& ast = project_->ast;
  const std::uint32_t file = ast.archs[level_.arch].file;
  if (history_[at_].back().fsm >= 0) {
    const std::string x = b.name().substr(0, b.name().find(' '));
    QString out;
    QString in;
    for (const auto& tr : machine_.trans) {
      if (vv::ci_equal(tr.from, x)) out += transRow(tr);
      if (vv::ci_equal(tr.to, x)) in += transRow(tr);
    }
    details_->setText(QStringLiteral("<b>State %1</b><br><br><b>Outgoing</b>%2<br><b>Incoming</b>%3").arg(QString::fromStdString(x).toHtmlEscaped(), transTable(out), transTable(in)));
    return;
  }
  showCode({file, b.logic ? b.logic->off : b.inst->off}, true);
  if (b.logic) {
    const vv::Arch& arch = ast.archs[level_.arch];
    const auto& ports = ast.entities[level_.ent].ports;
    const auto list = [&](const std::vector<std::string_view>& v) {
      QStringList r;
      for (const auto n : v) {
        const bool sig = std::any_of(arch.sigs.begin(), arch.sigs.end(), [&](const vv::Port& p) { return vv::ci_equal(p.name, n); });
        if (sig || std::any_of(ports.begin(), ports.end(), [&](const vv::Port& p) { return vv::ci_equal(p.name, n); })) r << qs(n);
      }
      r.removeDuplicates();
      return r.join(QStringLiteral(", ")).toHtmlEscaped();
    };
    const vv::Logic& l = *b.logic;
    details_->setText(QStringLiteral("<b>%1</b> %2<br>Source: %3<br><br><b>Reads</b><br>%4<br><br><b>Writes</b><br>%5")
                          .arg(l.kind == vv::LogicKind::Process ? QStringLiteral("process") : QStringLiteral("&lt;="), qs(l.label).toHtmlEscaped(),
                               qs(project_->where(file, l.off)), list(l.reads), list(l.writes)));
    if (b.fsm) details_->setText(details_->text() + machinesText(arch, ast.entities[level_.ent], l));
    return;
  }
  QString t = QStringLiteral("<b>%1</b><br>Instance: %2<br>").arg(QString::fromStdString(b.label).toHtmlEscaped(), qs(project_->where(file, b.inst->off)));
  const std::vector<vv::Port>* ports = nullptr;
  if (b.bind.ent >= 0) {
    const vv::Entity& e = ast.entities[b.bind.ent];
    t += QStringLiteral("Entity: %1<br>").arg(qs(project_->where(e.file, e.off)));
    QString rows;
    for (std::size_t k = 0; k < e.generics.size(); ++k) rows += row({qs(e.generics[k].name), genericValue(*b.inst, e.generics[k], k).toHtmlEscaped()});
    if (!rows.isEmpty()) t += QStringLiteral("<br><b>Generics</b>") + table({QStringLiteral("Name"), QStringLiteral("Value")}, rows);
    ports = &e.ports;
  } else if (b.bind.comp) {
    t += QStringLiteral("Component: %1<br>").arg(qs(project_->where(file, b.bind.comp->off)));
    ports = &b.bind.comp->ports;
  }
  if (b.bind.ip) {
    const vv::Ip& ip = *b.bind.ip;
    t += QStringLiteral("<br><b>IP</b> %1:%2:%3:%4").arg(qs(ip.vendor), qs(ip.library), qs(ip.ipName), qs(ip.version));
    QString rows;
    for (const auto& [k, v] : ip.params) rows += row({qs(k), qs(v).toHtmlEscaped()});
    t += table({QStringLiteral("Parameter"), QStringLiteral("Value")}, rows);
  }
  QString rows;
  if (ports) {
    for (const auto& p : *ports) rows += portRow(p);
  } else {
    for (const auto& p : b.pins) rows += row({QString(), qs(p.name).toHtmlEscaped(), QString(), QString()});
  }
  if (b.kind != vv::BlockKind::Group) t += QStringLiteral("<br><b>Ports</b>") + table({QStringLiteral("Direction"), QStringLiteral("Name"), QStringLiteral("Type"), QStringLiteral("Width")}, rows);
  details_->setText(t);
}

void MainWindow::showNet(int net) {
  QStringList part(3);
  for (const auto& e : level_.nets[net].ends) {
    const bool port = e.block < 0;
    const vv::Pin& p = port ? level_.ports[e.pin] : level_.blocks[e.block].pins[e.pin];
    const QString owner = port ? QStringLiteral("(port)") : QString::fromStdString(level_.blocks[e.block].name());
    qsizetype k = 2;
    if (p.dir == vv::Dir::In) k = port ? 0 : 1;
    if (p.dir == vv::Dir::Out || p.dir == vv::Dir::Buffer) k = port ? 1 : 0;
    part[k] += row({owner.toHtmlEscaped(), qs(p.name).toHtmlEscaped()});
  }
  const bool other = !part[2].isEmpty();
  const QStringList head{QStringLiteral("Block"), QStringLiteral("Pin")};
  for (qsizetype k = 0; k < 3; ++k) part[k] = part[k].isEmpty() ? QStringLiteral("<br>none") : table(head, part[k]);
  QString t = QStringLiteral("<b>Net %1</b><br><br><b>Writers</b>%2<br><b>Readers</b>%3").arg(view_->netName(net).toHtmlEscaped(), part[0], part[1]);
  if (other) t += QStringLiteral("<br><b>Inout or no direction</b>") + part[2];
  const Path& path = history_[at_];
  if (path.back().fsm < 0) {
    std::size_t k = path.size() - 1;
    std::string_view name = level_.nets[net].name;
    const auto port = [&](const vv::Port& p) { return vv::ci_equal(p.name, name); };
    while (k > 0) {
      const auto& ports = project_->ast.entities[path[k].bind.ent].ports;
      if (std::none_of(ports.begin(), ports.end(), port)) break;
      const vv::Level up = vv::buildLevel(design_, path[k - 1].bind);
      const auto& pins = up.blocks[path[k].block].pins;
      const auto it = std::find_if(up.nets.begin(), up.nets.end(), [&](const vv::Net& n) {
        return std::any_of(n.ends.begin(), n.ends.end(), [&](const vv::End& e) { return e.block == path[k].block && e.kind != vv::AssocKind::Open && vv::ci_equal(pins[e.pin].name, name); });
      });
      if (it == up.nets.end()) break;
      name = it->name;
      --k;
    }
    QStringList where;
    for (std::size_t i = 0; i <= k; ++i) where << path[i].name;
    const auto hops = vv::trace(design_, path[k].bind, name, where.join(QStringLiteral(" / ")).toStdString());
    QString rows;
    for (std::size_t i = 0; i < std::min(hops.size(), maxHops); ++i) rows += row({QString::fromStdString(hops[i].where).toHtmlEscaped(), qs(hops[i].net).toHtmlEscaped()});
    if (hops.size() > 1) t += QStringLiteral("<br><b>Path</b>") + table({QStringLiteral("Level"), QStringLiteral("Net")}, rows);
    if (hops.size() > maxHops) t += QStringLiteral("… and %1 more").arg(hops.size() - maxHops);
  }
  details_->setText(t);
}

QString MainWindow::details() const { return details_->text(); }

void MainWindow::enter(int block) {
  const vv::Block& b = level_.blocks[block];
  if (b.kind == vv::BlockKind::Group) {
    open_[block] = !open_[block];
    draw();
    view_->select(block);
    return;
  }
  if (b.fsm) {
    const auto& ast = project_->ast;
    const vv::Arch& arch = ast.archs[level_.arch];
    const auto ms = vv::machines(arch, ast.entities[level_.ent]);
    int k = 0;
    while (!touches(arch, ms[k], *b.logic)) ++k;
    Path p = history_[at_];
    p.push_back({p.back().bind, QString::fromStdString(b.name()) + QStringLiteral(" (FSM)"), block, k});
    navigate(std::move(p));
    return;
  }
  if (!b.enterable()) return;
  std::string_view port;
  if (view_->selectedNet() >= 0)
    for (const vv::End& e : level_.nets[view_->selectedNet()].ends)
      if (e.block == block && port.empty()) port = b.pins[e.pin].name;
  Path p = history_[at_];
  p.push_back({b.bind, qs(b.inst->label), block});
  navigate(std::move(p));
  if (port.empty()) return;
  for (std::size_t n = 0; n < level_.nets.size(); ++n)
    if (vv::ci_equal(level_.nets[n].name, port)) view_->selectNet(static_cast<int>(n));
}

void MainWindow::buildTree() {
  tree_->clear();
  auto* root = new QTreeWidgetItem(tree_, {history_[0][0].name});
  root->setData(0, Qt::UserRole, QVariantList());
  std::vector<int> stack{history_[0][0].bind.arch};
  addLevel(root, history_[0][0].bind, {}, stack);
  root->setExpanded(true);
}

void MainWindow::addLevel(QTreeWidgetItem* item, const vv::Bind& bind, const QVariantList& path, std::vector<int>& stack) {
  const vv::Level l = vv::buildLevel(design_, bind);
  std::vector<QTreeWidgetItem*> items(l.blocks.size());
  for (std::size_t b = 0; b < l.blocks.size(); ++b) {
    const vv::Block& k = l.blocks[b];
    if (k.kind == vv::BlockKind::Logic) continue;
    auto* child = new QTreeWidgetItem(k.parent < 0 ? item : items[k.parent], {QString::fromStdString(k.label)});
    items[b] = child;
    QVariantList p = path;
    p << static_cast<int>(b);
    child->setData(0, Qt::UserRole, p);
    if (!k.enterable() || std::find(stack.begin(), stack.end(), k.bind.arch) != stack.end()) continue;
    stack.push_back(k.bind.arch);
    addLevel(child, k.bind, p, stack);
    stack.pop_back();
  }
}

void MainWindow::goTo(const QVariantList& path, bool enterLast) {
  Path p{history_[at_].front()};
  const auto n = static_cast<qsizetype>(path.size()) - static_cast<qsizetype>(!enterLast);
  for (qsizetype i = 0; i < n; ++i) {
    const vv::Level l = vv::buildLevel(design_, p.back().bind);
    const vv::Block& b = l.blocks[path[i].toInt()];
    if (!b.enterable()) break;
    p.push_back({b.bind, qs(b.inst->label), path[i].toInt()});
  }
  const auto entered = static_cast<qsizetype>(p.size()) - 1;
  navigate(std::move(p));
  if (entered == path.size()) return;
  reveal(path.back().toInt());
  view_->select(path.back().toInt());
}

void MainWindow::start(const QStringList& args) {
  if (args.size() > 1) load(args[1]);
}

void MainWindow::showCode(Where at, bool mark) {
  codeAt_ = at;
  codeMark_ = mark;
  codeLater_->start();
}

void MainWindow::applyCode() {
  const vv::SourceFile& f = project_->files[codeAt_.file];
  if (codeFile_ != codeAt_.file) {
    code_->setPlainText(qs(f.text));
    codeFile_ = codeAt_.file;
  }
  QTextCursor c(code_->document()->findBlockByNumber(static_cast<int>(f.lines.line(codeAt_.off)) - 1));
  code_->setTextCursor(c);
  code_->centerCursor();
  QList<QTextEdit::ExtraSelection> sel;
  if (codeMark_) {
    QTextEdit::ExtraSelection x;
    x.cursor = c;
    x.format.setBackground(QColor::fromRgb(static_cast<QRgb>(vv::pal::current().blockHead)));
    x.format.setProperty(QTextFormat::FullWidthSelection, true);
    sel << x;
  }
  code_->setExtraSelections(sel);
}

void MainWindow::reload() {
  if (path_.isEmpty()) return;
  QStringList keep;
  if (!history_.empty())
    for (const Step& st : history_[at_]) keep << st.name;
  load(path_, keep);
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
  const int sel = view_->selectedNet();
  const std::string_view name = sel >= 0 ? level_.nets[sel].name : std::string_view();
  const bool port = std::any_of(level_.ports.begin(), level_.ports.end(), [&](const vv::Pin& x) { return !name.empty() && vv::ci_equal(x.name, name); });
  Path p = history_[at_];
  const int from = p.back().block;
  p.pop_back();
  navigate(std::move(p));
  if (!port) return;
  const auto& pins = level_.blocks[from].pins;
  for (std::size_t n = 0; n < level_.nets.size(); ++n)
    for (const vv::End& e : level_.nets[n].ends)
      if (e.block == from && vv::ci_equal(pins[e.pin].name, name)) view_->selectNet(static_cast<int>(n));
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
  warnings_->setText(QStringLiteral("warnings: %1").arg(diags_.size()));
  warnings_->setToolTip(all.trimmed());
  statusBar()->showMessage(qs(diags_.front()) + (diags_.size() > 1 ? QStringLiteral(" (+%1 more)").arg(diags_.size() - 1) : QString()));
}

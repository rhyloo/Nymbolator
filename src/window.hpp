#pragma once
#include "diagram.hpp"
#include "model.hpp"
#include "palette.hpp"
#include <QMainWindow>
#include <QVariant>
#include <memory>

class QAction;
class QComboBox;
class QFileSystemWatcher;
class QLabel;
class QLineEdit;
class QMimeData;
class QPlainTextEdit;
class QSyntaxHighlighter;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  MainWindow();
  void load(const QString& path, const QStringList& keep = {});
  void reload();
  void start(const QStringList& args);
  void setTop(int ent);
  [[nodiscard]] const vv::Design& design() const { return design_; }
  [[nodiscard]] const vv::Level& level() const { return level_; }
  [[nodiscard]] DiagramView* view() const { return view_; }
  [[nodiscard]] static bool acceptable(const QMimeData* m);
  void enter(int block);
  void back();
  void forward();
  void up();
  [[nodiscard]] QString crumbs() const;
  [[nodiscard]] QString details() const;
  [[nodiscard]] QTreeWidget* tree() const { return tree_; }

Q_SIGNALS:
  void loaded();

protected:
  void mousePressEvent(QMouseEvent* e) override;
  void dragEnterEvent(QDragEnterEvent* e) override;
  void dropEvent(QDropEvent* e) override;
  void closeEvent(QCloseEvent* e) override;

private:
  struct Step {
    vv::Bind bind;
    QString name;
    int block = -1;
    int fsm = -1;
  };
  using Path = std::vector<Step>;
  void navigate(Path p);
  void showLevel();
  void draw();
  void applyTheme(int i);
  void showDetails(int block);
  void showNet(int net);
  void openDialog(bool folder);
  void showDiags();
  void buildTree();
  void addLevel(QTreeWidgetItem* item, const vv::Bind& bind, const QVariantList& path, std::vector<int>& stack);
  void goTo(const QVariantList& path, bool enterLast);
  void findNext();
  void findAll();
  void focusHit(int h);
  struct Hit {
    QVariantList path;
    int at = 0;
  };
  void collect(const vv::Bind& bind, const QVariantList& path, std::vector<int>& stack, const QString& t);
  struct Where {
    std::uint32_t file, off;
  };
  void showCode(Where at, bool mark);
  void applyCode();
  void reveal(int block);

  QString path_;
  std::unique_ptr<vv::Project> project_;
  vv::Design design_;
  vv::Fsm machine_;
  vv::Level level_;
  vv::Level shown_;
  std::vector<bool> open_;
  std::vector<std::string> base_, diags_;
  std::vector<Path> history_;
  std::size_t at_ = 0;
  DiagramView* view_;
  QLabel* warnings_;
  QLabel* crumbs_;
  QLabel* details_;
  QComboBox* tops_;
  QTreeWidget* tree_;
  QLineEdit* find_;
  QAction* export_ = nullptr;
  QAction* wires_ = nullptr;
  QComboBox* theme_;
  std::vector<vv::pal::Theme> themes_;
  QFileSystemWatcher* watch_;
  QPlainTextEdit* code_;
  qint64 codeFile_ = -1;
  Where codeAt_{0, 0};
  bool codeMark_ = false;
  QTimer* codeLater_;
  QSyntaxHighlighter* syntax_;
  int hit_ = -1;
  std::vector<Hit> all_;
  int allAt_ = -1;
};

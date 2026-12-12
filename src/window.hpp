#pragma once
#include "diagram.hpp"
#include "model.hpp"
#include <QMainWindow>
#include <memory>

class QLabel;
class QMimeData;

class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  MainWindow();
  void load(const QString& path);
  void setTop(int ent);
  [[nodiscard]] const vv::Design& design() const { return design_; }
  [[nodiscard]] const vv::Level& level() const { return level_; }
  [[nodiscard]] DiagramView* view() const { return view_; }
  [[nodiscard]] static bool acceptable(const QMimeData* m);

protected:
  void dragEnterEvent(QDragEnterEvent* e) override;
  void dropEvent(QDropEvent* e) override;

private:
  void openDialog(bool folder);
  void showDiags();

  std::unique_ptr<vv::Project> project_;
  vv::Design design_;
  vv::Level level_;
  std::vector<std::string> base_, diags_;
  DiagramView* view_;
  QLabel* warnings_;
};

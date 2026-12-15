#pragma once
#include "layout.hpp"
#include "svg_art.hpp"
#include <QDialog>
#include <QWidget>
#include <functional>

class QComboBox;
class QSpinBox;
class QLineEdit;
class QPushButton;
class QLabel;
struct obs_source;

namespace jkps {
struct LayoutDraft {
  std::vector<Binding> bindings;
  std::vector<Slot> slots;
  std::vector<std::optional<uint32_t>> colors;
  std::vector<SvgSpec> artwork;
  int columns=4,pad_index=0,pad_threshold=65;
  std::string pad_path;
  bool physical_keys=false;
  uint32_t accent=0xffc98b8b;
  bool automatic=false;
  bool finger_assignments=false,finger_only=false;
  std::vector<int> fingers;
  bool operator==(const LayoutDraft&)const=default;
};
class LayoutCanvas : public QWidget {
  LayoutDraft& draft;
  int selected=-1;
  bool dragging=false;
  QPointF grab;
  std::optional<Slot> ghost;
  double cell()const;
  QPointF origin()const;
  QRectF key_rect(Slot slot)const;
public:
  explicit LayoutCanvas(LayoutDraft& d,QWidget* parent=nullptr);
  std::function<void(int)> selection_changed;
  std::function<void()> layout_changed;
  std::function<void(bool)> drop_finished;
  void select(int index);
protected:
  void paintEvent(QPaintEvent*)override;
  void mousePressEvent(QMouseEvent*)override;
  void mouseMoveEvent(QMouseEvent*)override;
  void mouseReleaseEvent(QMouseEvent*)override;
  void keyPressEvent(QKeyEvent*)override;
};
class LayoutEditor : public QDialog {
  LayoutDraft draft;
  LayoutCanvas* canvas;
  QComboBox* selector;
  QComboBox* finger=nullptr;
  QSpinBox* span;
  QLineEdit* label;
  QPushButton* color;
  QPushButton* artwork;
  QPushButton* rebind;
  QPushButton* add;
  QPushButton* remove;
  QPushButton* undo_button;
  QPushButton* redo_button;
  QPushButton* mirror_horizontal;
  QPushButton* mirror_vertical;
  QPushButton* inherit;
  QComboBox* device;
  QSpinBox* threshold;
  struct HistoryEntry{LayoutDraft draft;int selected;};
  std::vector<HistoryEntry> history;
  size_t cursor=0;
  bool label_edit=false;
  void record(bool merge_label=false);
  void restore(size_t index);
  QLabel* status;
  int selected=0;
  void refresh();
  void choose(int);
  void capture(bool adding);
  void rebuild_selector();
public:
  explicit LayoutEditor(LayoutDraft d,QWidget* parent=nullptr);
  const LayoutDraft& result()const{return draft;}
};
bool edit_source_layout(obs_source* source);
}

#pragma once

#include <QWidget>

// Where something dragged over an editor group lands: the group itself, or a new
// group split off one of its sides.
enum class DropZone { Center, Left, Right, Top, Bottom };

// The zone under pos in a widget of the given size: the outer quarter on each side splits,
// the middle opens in the group (like VS Code).
DropZone dropZoneAt(const QSize &size, const QPoint &pos);

// Highlight laid over an editor group while files or a tab are dragged onto it, like VS
// Code's drop target. Split zones fill the half of the group the new group would take.
class DropOverlay : public QWidget
{
public:
	explicit DropOverlay(QWidget *parent);

	void showOver(QWidget *group, DropZone zone, const QString &text, const QString &icon);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	QString m_text;
	QString m_icon;
	QRect m_area; // highlighted part, in overlay coordinates
};

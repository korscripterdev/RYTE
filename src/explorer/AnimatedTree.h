#pragma once

#include <QHash>
#include <QPersistentModelIndex>
#include <QTreeView>

class QVariantAnimation;

// Tree view whose expand arrows are drawn as a chevron that rotates from ">"
// to "v" when a folder opens and back when it closes.
class AnimatedTree : public QTreeView
{
	Q_OBJECT

public:
	explicit AnimatedTree(QWidget *parent = nullptr);

	// Typing jumps to a matching name; Korean initial consonants work too (ㅅㅈ → 설정.json).
	void keyboardSearch(const QString &search) override;

protected:
	void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override;

private:
	void animate(const QModelIndex &index, qreal to);

	QHash<QPersistentModelIndex, qreal> m_angles;
	QHash<QPersistentModelIndex, QVariantAnimation *> m_animations;
	QString m_typed;
	qint64 m_typedAt = 0;
};

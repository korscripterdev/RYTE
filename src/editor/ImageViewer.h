#pragma once

#include "editor/EditorTab.h"

#include <QPixmap>

class ImageViewer : public EditorTab
{
	Q_OBJECT

public:
	explicit ImageViewer(const QString &filePath, QWidget *parent = nullptr);

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("image"); }
	void reload() override;

protected:
	void paintEvent(QPaintEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;

private:
	QString m_path;
	QPixmap m_image;
	qreal m_zoom = 0; // 0 = fit
};

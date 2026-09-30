#pragma once

#include <QPixmap>
#include <QWidget>

// Paints the window background color and the theme's background image.
class Backdrop : public QWidget
{
	Q_OBJECT

public:
	explicit Backdrop(QWidget *parent = nullptr);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	void reload();

	QString m_imagePath;
	QPixmap m_image;
};

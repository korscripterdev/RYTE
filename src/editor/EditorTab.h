#pragma once

#include <QWidget>

// Base for everything that can live in an editor tab (code, fonts, images, theme studio...).
class EditorTab : public QWidget
{
	Q_OBJECT

public:
	using QWidget::QWidget;

	virtual QString filePath() const { return {}; }
	virtual QString title() const = 0;
	virtual QString iconName() const { return QStringLiteral("file"); }
	virtual bool isModified() const { return false; }
	virtual bool save() { return true; }
	virtual bool saveAs(const QString &path) { Q_UNUSED(path); return false; }
	virtual void reload() { }

signals:
	void modificationChanged(bool modified);
	void titleChanged();
};

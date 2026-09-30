#pragma once

#include "editor/EditorTab.h"

class SettingsPage : public EditorTab
{
	Q_OBJECT

public:
	explicit SettingsPage(QWidget *parent = nullptr);
	QString title() const override { return tr("Settings"); }
	QString iconName() const override { return QStringLiteral("settings"); }

signals:
	void settingsChanged();
	void restartRequested();
};

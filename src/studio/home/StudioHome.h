#pragma once

#include "editor/EditorTab.h"

// The start tab of Designer Studio: what it can make or open today.
class StudioHome : public EditorTab
{
	Q_OBJECT

public:
	explicit StudioHome(QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return QStringLiteral("palette"); }

signals:
	void runCommand(const QString &commandId);
};

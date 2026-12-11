#pragma once

#include "editor/EditorTab.h"

// The start tab of Dev Studio or Designer Studio: what that Studio can make or open today.
class StudioHome : public EditorTab
{
	Q_OBJECT

public:
	enum Kind { Dev, Designer };
	explicit StudioHome(Kind kind, QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return m_kind == Dev ? QStringLiteral("layout") : QStringLiteral("palette"); }
	Kind kind() const { return m_kind; }

signals:
	void runCommand(const QString &commandId);

private:
	Kind m_kind;
};

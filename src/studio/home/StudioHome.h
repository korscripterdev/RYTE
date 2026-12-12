#pragma once

#include "editor/EditorTab.h"

// The start tab of Dev Studio or Designer Studio: what that Studio can make or open today.
class StudioHome : public EditorTab
{
	Q_OBJECT

public:
	enum Kind { Dev, Designer, Hack };
	explicit StudioHome(Kind kind, QWidget *parent = nullptr);
	QString title() const override;
	QString iconName() const override { return m_kind == Dev ? QStringLiteral("layout") : m_kind == Hack ? QStringLiteral("cpu") : QStringLiteral("palette"); }
	Kind kind() const { return m_kind; }

signals:
	void runCommand(const QString &commandId);
	void openFileRequested(const QString &path);

private:
	void buildDevHub();
	void buildHackHub();
	Kind m_kind;
};

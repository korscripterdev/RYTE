#pragma once

// Inside an archive (ZIP, 7z, RAR, TAR, ISO…): the files as a tree, extract all or some, open one.
#include "editor/EditorTab.h"

#include "core/Archives.h"

class QLabel;
class QTreeWidget;

class ArchiveViewer : public EditorTab
{
	Q_OBJECT
public:
	explicit ArchiveViewer(const QString &path, QWidget *parent = nullptr);

	static bool handles(const QString &path) { return Archives::isArchive(path); }
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("package"); }
	void reload() override;

	// Extracts with a password prompt when one is needed; true when done. Shared with the explorer.
	static bool extractWithPrompt(QWidget *parent, const QString &archive, const QString &folder, const QStringList &only, QString *error);
	// Asks for name, format and an optional password, then creates the archive next to the inputs.
	static void compressDialog(QWidget *parent, const QStringList &inputs);

signals:
	void openFileRequested(const QString &path);

private:
	void extractAll();
	void extractSelected();
	void openEntry();
	QStringList selectedEntries() const;

	QString m_path;
	QString m_password; // remembered while the tab is open, never saved
	QLabel *m_summary = nullptr;
	QTreeWidget *m_tree = nullptr;
};

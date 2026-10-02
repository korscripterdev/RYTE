#pragma once

#include "lsp/LspClient.h"

#include <QColor>
#include <QHash>
#include <QObject>
#include <QTimer>

class QAbstractItemView;
class QPainter;

// What VS Code calls file decorations: the color of a file name and the small
// badge after it ("2, M") in the explorer, open editors and editor tabs.
// Problems (errors red, warnings yellow) win over git colors; folders roll up
// what is inside them.
class FileDecorations : public QObject
{
	Q_OBJECT

public:
	struct Decoration {
		int errors = 0;
		int warnings = 0;
		QChar git;      // M, A, D, U (untracked), R, C, ! (conflict), or null
		QColor color;   // invalid: leave the default color
		QString badge;  // e.g. "2, M"; "●" for folders
		QString tooltip;
		bool isEmpty() const { return !color.isValid() && badge.isEmpty(); }
	};

	static FileDecorations &instance();

	void setDiagnostics(const QString &path, const QList<LspDiagnostic> &diagnostics);
	Decoration forPath(const QString &path, bool isDir) const;

	// Draws the badge right-aligned inside rect; returns the width it used (0 for none).
	static int paintBadge(QPainter *painter, const QRect &rect, const Decoration &decoration, const QFont &font);
	static int badgeWidth(const Decoration &decoration, const QFont &font);

signals:
	void changed();

private:
	FileDecorations();
	static QString key(const QString &path);
	void rebuildFolders();

	struct Counts {
		int errors = 0;
		int warnings = 0;
	};
	QHash<QString, Counts> m_files;
	QHash<QString, Counts> m_folders;
	QTimer m_rebuild;
};

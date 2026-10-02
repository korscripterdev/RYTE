#include "ui/FileDecorations.h"

#include "core/Settings.h"
#include "git/GitService.h"
#include "core/Diagnostics.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileInfo>
#include <QPainter>

FileDecorations &FileDecorations::instance()
{
	static FileDecorations decorations;
	return decorations;
}

FileDecorations::FileDecorations()
{
	m_rebuild.setSingleShot(true);
	m_rebuild.setInterval(80);
	connect(&m_rebuild, &QTimer::timeout, this, [this] {
		rebuildFolders();
		emit changed();
	});
	connect(&GitService::instance(), &GitService::statusChanged, this, &FileDecorations::changed);
	connect(&Diagnostics::instance(), &Diagnostics::changed, this, &FileDecorations::setDiagnostics);
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("explorer.decorations.")) || key.startsWith(QLatin1String("problems.decorations."))
			|| key.startsWith(QLatin1String("workbench.editor.decorations."))) {
			emit changed();
		}
	});
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &FileDecorations::changed);
}

QString FileDecorations::key(const QString &path)
{
	const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
#ifdef Q_OS_WIN
	return clean.toLower();
#else
	return clean;
#endif
}

void FileDecorations::setDiagnostics(const QString &path, const QList<LspDiagnostic> &diagnostics)
{
	Counts counts;
	for (const LspDiagnostic &d : diagnostics) {
		counts.errors += d.severity == 1;
		counts.warnings += d.severity == 2;
	}
	const QString k = key(path);
	if (counts.errors == 0 && counts.warnings == 0) {
		if (m_files.remove(k) == 0) {
			return;
		}
	} else {
		const Counts old = m_files.value(k);
		if (m_files.contains(k) && old.errors == counts.errors && old.warnings == counts.warnings) {
			return;
		}
		m_files.insert(k, counts);
	}
	m_rebuild.start();
}

void FileDecorations::rebuildFolders()
{
	m_folders.clear();
	for (auto it = m_files.constBegin(); it != m_files.constEnd(); ++it) {
		QString parent = QFileInfo(it.key()).path();
		QString previous;
		while (!parent.isEmpty() && parent != previous) {
			Counts &c = m_folders[parent];
			c.errors += it->errors;
			c.warnings += it->warnings;
			previous = parent;
			parent = QFileInfo(parent).path();
		}
	}
}

FileDecorations::Decoration FileDecorations::forPath(const QString &path, bool isDir) const
{
	Decoration d;
	if (path.isEmpty()) {
		return d;
	}
	const Theme &t = RYTE_THEME.theme();
	const QString k = key(path);
	QStringList tips;

	// Git status, including files inside an untracked folder.
	QChar status = GitService::instance().statusFor(path);
	if (status.isNull() && GitService::instance().isRepository()) {
		QString parent = QFileInfo(k).path();
		QString previous;
		for (int depth = 0; depth < 32 && !parent.isEmpty() && parent != previous; ++depth) {
			const QChar up = GitService::instance().statusFor(parent);
			if (up == QLatin1Char('?')) {
				status = up;
				break;
			}
			if (!up.isNull()) {
				break;
			}
			previous = parent;
			parent = QFileInfo(parent).path();
		}
	}
	QColor gitColor;
	switch (status.unicode()) {
	case 'M':
	case 'T':
		d.git = QLatin1Char('M');
		gitColor = t.color("gitModified");
		tips << tr("Modified");
		break;
	case 'A':
		d.git = QLatin1Char('A');
		gitColor = t.color("gitAdded");
		tips << tr("Index Added");
		break;
	case 'D':
		d.git = QLatin1Char('D');
		gitColor = t.color("gitDeleted");
		tips << tr("Deleted");
		break;
	case 'R':
		d.git = QLatin1Char('R');
		gitColor = t.color("gitAdded");
		tips << tr("Renamed");
		break;
	case 'C':
		d.git = QLatin1Char('C');
		gitColor = t.color("gitAdded");
		tips << tr("Copied");
		break;
	case '?':
		d.git = QLatin1Char('U');
		gitColor = t.color("gitUntracked");
		tips << tr("Untracked");
		break;
	case 'U':
		d.git = QLatin1Char('!');
		gitColor = t.color("error");
		tips << tr("Conflict");
		break;
	case '*':
		gitColor = t.color("gitModified");
		tips << tr("Contains changes");
		break;
	default:
		break;
	}
	if (!Settings::boolValue("explorer.decorations.colors")) {
		gitColor = QColor();
	}

	// Problems.
	if (Settings::boolValue("problems.decorations.enabled")) {
		const Counts c = isDir ? m_folders.value(k) : m_files.value(k);
		d.errors = c.errors;
		d.warnings = c.warnings;
	}
	if (d.errors > 0 || d.warnings > 0) {
		d.color = t.color(d.errors > 0 ? "error" : "warning");
		if (isDir) {
			tips.prepend(tr("Contains problems"));
		} else if (d.errors > 0 && d.warnings > 0) {
			tips.prepend(tr("%1 errors, %2 warnings").arg(d.errors).arg(d.warnings));
		} else if (d.errors > 0) {
			tips.prepend(tr("%n error(s)", nullptr, d.errors));
		} else {
			tips.prepend(tr("%n warning(s)", nullptr, d.warnings));
		}
	} else {
		d.color = gitColor;
	}

	// Badge: "3, M" for files, a dot for folders.
	if (isDir) {
		if (d.errors > 0 || d.warnings > 0 || status == QLatin1Char('*') || status == QLatin1Char('?')) {
			d.badge = QStringLiteral("●");
		}
	} else {
		QStringList parts;
		const int problems = d.errors > 0 ? d.errors : d.warnings;
		if (problems > 0) {
			parts << (problems > 9 ? QStringLiteral("9+") : QString::number(problems));
		}
		if (!d.git.isNull()) {
			parts << QString(d.git);
		}
		d.badge = parts.join(QStringLiteral(", "));
	}
	if (!d.color.isValid() && d.badge == QStringLiteral("●")) {
		d.color = gitColor;
	}
	d.tooltip = tips.join(QStringLiteral(" • "));
	return d;
}

int FileDecorations::badgeWidth(const Decoration &decoration, const QFont &font)
{
	if (decoration.badge.isEmpty()) {
		return 0;
	}
	return QFontMetrics(font).horizontalAdvance(decoration.badge) + 10;
}

int FileDecorations::paintBadge(QPainter *painter, const QRect &rect, const Decoration &decoration, const QFont &font)
{
	const int width = badgeWidth(decoration, font);
	if (width == 0) {
		return 0;
	}
	const Theme &t = RYTE_THEME.theme();
	painter->save();
	painter->setFont(font);
	const QRect area(rect.right() - width + 1, rect.top(), width - 4, rect.height());
	if (decoration.badge == QStringLiteral("●")) {
		const QColor dot = decoration.color.isValid() ? decoration.color : t.color("gitModified");
		painter->setRenderHint(QPainter::Antialiasing);
		painter->setPen(Qt::NoPen);
		QColor c = dot;
		c.setAlphaF(0.85);
		painter->setBrush(c);
		painter->drawEllipse(QPointF(area.right() - 4, area.center().y() + 0.5), 2.8, 2.8);
	} else {
		// Problem count in the problem color, git letter in the git color.
		const QFontMetrics fm(font);
		const QStringList parts = decoration.badge.split(QStringLiteral(", "));
		int x = area.right() - fm.horizontalAdvance(decoration.badge);
		for (int i = 0; i < parts.size(); ++i) {
			const QString &part = parts.at(i);
			const bool isCount = part.at(0).isDigit();
			QColor color = isCount ? t.color(decoration.errors > 0 ? "error" : "warning") : decoration.color;
			if (!isCount) {
				switch (decoration.git.unicode()) {
				case 'M': color = t.color("gitModified"); break;
				case 'A': case 'R': case 'C': color = t.color("gitAdded"); break;
				case 'D': color = t.color("gitDeleted"); break;
				case 'U': color = t.color("gitUntracked"); break;
				case '!': color = t.color("error"); break;
				default: break;
				}
			}
			painter->setPen(color.isValid() ? color : t.color("textMuted"));
			painter->drawText(QRect(x, area.top(), area.right() - x + 1, area.height()), Qt::AlignVCenter | Qt::AlignLeft, part);
			x += fm.horizontalAdvance(part);
			if (i + 1 < parts.size()) {
				painter->setPen(t.color("textMuted"));
				painter->drawText(QRect(x, area.top(), area.right() - x + 1, area.height()), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral(", "));
				x += fm.horizontalAdvance(QStringLiteral(", "));
			}
		}
	}
	painter->restore();
	return width;
}

#include "ui/ProblemsPanel.h"

#include "core/ProblemExplain.h"

#include "project/AssetCheck.h"

#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QMenu>
#include <QTimer>
#include <QToolButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QFileInfo>

ProblemsPanel::ProblemsPanel(QWidget *parent)
	: QTreeWidget(parent)
{
	setHeaderHidden(true);
	setIndentation(14);
	setUniformRowHeights(true);
	connect(this, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		const QString path = item->data(0, Qt::UserRole).toString();
		if (!path.isEmpty()) {
			emit openLocation(path, item->data(0, Qt::UserRole + 1).toInt(), item->data(0, Qt::UserRole + 2).toInt());
		}
	});
	connect(this, &QTreeWidget::itemClicked, this, &QTreeWidget::itemActivated);
	setContextMenuPolicy(Qt::CustomContextMenu);
	connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QTreeWidgetItem *item = itemAt(pos);
		QMenu menu(this);
		if (item && !item->data(0, Qt::UserRole + 3).toString().isEmpty()) {
			const QString message = item->data(0, Qt::UserRole + 3).toString();
			menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Message"), this, [message] { QApplication::clipboard()->setText(message); });
			menu.addAction(RYTE_THEME.icon(QStringLiteral("search")), tr("Search the Web for This Error"), this, [this, message] { emit searchRequested(message); });
			menu.addSeparator();
		}
		if (topLevelItemCount() > 0) {
			menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy All Problems"), this, [this] { QApplication::clipboard()->setText(allProblemsText()); });
		}
		if (!menu.isEmpty()) {
			menu.exec(viewport()->mapToGlobal(pos));
		}
	});
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &ProblemsPanel::rebuild);
}

void ProblemsPanel::setDiagnostics(const QString &path, const QList<LspDiagnostic> &diagnostics)
{
	if (diagnostics.isEmpty()) {
		m_diagnostics.remove(path);
	} else {
		m_diagnostics.insert(path, diagnostics);
	}
	// Many files can report at once (a folder scan); draw the tree once they are all in.
	if (!m_rebuildQueued) {
		m_rebuildQueued = true;
		QTimer::singleShot(0, this, [this] {
			m_rebuildQueued = false;
			rebuild();
		});
	}
}

int ProblemsPanel::errorCount() const
{
	int n = 0;
	for (const auto &list : m_diagnostics) {
		for (const LspDiagnostic &d : list) {
			n += d.severity == 1;
		}
	}
	return n;
}

int ProblemsPanel::warningCount() const
{
	int n = 0;
	for (const auto &list : m_diagnostics) {
		for (const LspDiagnostic &d : list) {
			n += d.severity == 2;
		}
	}
	return n;
}

void ProblemsPanel::setFilter(const QString &text, bool errorsOnly)
{
	m_filter = text.trimmed();
	m_errorsOnly = errorsOnly;
	rebuild();
}

bool ProblemsPanel::isShown(const QString &path, const LspDiagnostic &d) const
{
	if (m_errorsOnly && d.severity != 1) {
		return false;
	}
	return m_filter.isEmpty() || d.message.contains(m_filter, Qt::CaseInsensitive) || d.source.contains(m_filter, Qt::CaseInsensitive)
		|| QFileInfo(path).fileName().contains(m_filter, Qt::CaseInsensitive);
}

QString ProblemsPanel::allProblemsText() const
{
	QStringList lines;
	for (auto it = m_diagnostics.constBegin(); it != m_diagnostics.constEnd(); ++it) {
		const QString shownPath = m_root.isEmpty() ? it.key() : QDir(m_root).relativeFilePath(it.key());
		for (const LspDiagnostic &d : it.value()) {
			if (!isShown(it.key(), d)) {
				continue;
			}
			const char *severity = d.severity == 1 ? "error" : d.severity == 2 ? "warning" : "info";
			lines << QStringLiteral("%1:%2:%3: %4: %5%6").arg(shownPath).arg(d.line + 1).arg(d.character + 1).arg(QLatin1String(severity),
				d.message.section(QLatin1Char('\n'), 0, 0), d.source.isEmpty() ? QString() : QStringLiteral(" [%1]").arg(d.source));
		}
	}
	return lines.join(QLatin1Char('\n'));
}

void ProblemsPanel::rebuild()
{
	clear();
	const Theme &t = RYTE_THEME.theme();
	for (auto it = m_diagnostics.constBegin(); it != m_diagnostics.constEnd(); ++it) {
		bool any = false;
		for (const LspDiagnostic &d : it.value()) {
			any = any || isShown(it.key(), d);
		}
		if (!any) {
			continue;
		}
		auto *file = new QTreeWidgetItem(this);
		const QString shown = m_root.isEmpty() ? it.key() : QDir(m_root).relativeFilePath(it.key());
		file->setText(0, QStringLiteral("%1   %2").arg(QFileInfo(it.key()).fileName(), shown));
		file->setIcon(0, RYTE_THEME.icon(QStringLiteral("file-code")));
		file->setExpanded(true);
		bool asset = false;
		for (const LspDiagnostic &d : it.value()) {
			asset = asset || d.source == AssetCheck::kSource;
		}
		if (asset) {
			// One click from the warning to a smaller file.
			auto *row = new QWidget(this);
			auto *h = new QHBoxLayout(row);
			h->setContentsMargins(0, 0, 4, 0);
			auto *label = new QLabel(file->text(0), row);
			auto *compress = new QToolButton(row);
			compress->setText(tr("Compress"));
			compress->setToolTip(tr("Shrink this file now; the original is kept as a backup"));
			const QString path = it.key();
			connect(compress, &QToolButton::clicked, this, [this, path] { emit compressRequested(path); });
			h->addWidget(label, 1);
			h->addWidget(compress);
			file->setText(0, QString());
			setItemWidget(file, 0, row);
		}
		for (const LspDiagnostic &d : it.value()) {
			if (!isShown(it.key(), d)) {
				continue;
			}
			auto *item = new QTreeWidgetItem(file);
			const char *icon = d.severity == 1 ? "error" : d.severity == 2 ? "warning" : "info";
			const char *color = d.severity == 1 ? "error" : d.severity == 2 ? "warning" : "info";
			item->setIcon(0, RYTE_THEME.icon(QString::fromLatin1(icon), t.color(QString::fromLatin1(color))));
			item->setText(0, QStringLiteral("%1  [%2:%3]%4").arg(d.message.section(QLatin1Char('\n'), 0, 0)).arg(d.line + 1).arg(d.character + 1)
				.arg(d.source.isEmpty() ? QString() : QStringLiteral("  ") + d.source));
			item->setToolTip(0, d.message);
			item->setData(0, Qt::UserRole, it.key());
			item->setData(0, Qt::UserRole + 1, d.line);
			item->setData(0, Qt::UserRole + 2, d.character);
			item->setData(0, Qt::UserRole + 3, d.message);
			// Package, place and fix from build / run output, one row each under the problem.
			for (const QString &detail : ProblemExplain::detailLines(d.message)) {
				auto *child = new QTreeWidgetItem(item);
				child->setText(0, detail);
				child->setToolTip(0, detail);
				child->setForeground(0, t.color(QStringLiteral("textMuted")));
				for (int role = Qt::UserRole; role <= Qt::UserRole + 3; ++role) {
					child->setData(0, role, item->data(0, role));
				}
			}
		}
	}
	expandAll();
	emit countsChanged(errorCount(), warningCount());
}

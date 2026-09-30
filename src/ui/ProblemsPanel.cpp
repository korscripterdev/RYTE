#include "ui/ProblemsPanel.h"

#include "theme/ThemeManager.h"

#include <QDir>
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
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &ProblemsPanel::rebuild);
}

void ProblemsPanel::setDiagnostics(const QString &path, const QList<LspDiagnostic> &diagnostics)
{
	if (diagnostics.isEmpty()) {
		m_diagnostics.remove(path);
	} else {
		m_diagnostics.insert(path, diagnostics);
	}
	rebuild();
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

void ProblemsPanel::rebuild()
{
	clear();
	const Theme &t = RYTE_THEME.theme();
	for (auto it = m_diagnostics.constBegin(); it != m_diagnostics.constEnd(); ++it) {
		auto *file = new QTreeWidgetItem(this);
		const QString shown = m_root.isEmpty() ? it.key() : QDir(m_root).relativeFilePath(it.key());
		file->setText(0, QStringLiteral("%1   %2").arg(QFileInfo(it.key()).fileName(), shown));
		file->setIcon(0, RYTE_THEME.icon(QStringLiteral("file-code")));
		file->setExpanded(true);
		for (const LspDiagnostic &d : it.value()) {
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
		}
	}
	expandAll();
	emit countsChanged(errorCount(), warningCount());
}

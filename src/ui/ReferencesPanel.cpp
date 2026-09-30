#include "ui/ReferencesPanel.h"

#include "theme/ThemeManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>

ReferencesPanel::ReferencesPanel(QWidget *parent)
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
}

void ReferencesPanel::showReferences(const QString &symbol, const QList<LspLocation> &locations)
{
	clear();
	const Theme &t = RYTE_THEME.theme();
	QMap<QString, QList<LspLocation>> byFile;
	for (const LspLocation &l : locations) {
		byFile[l.path] << l;
	}
	auto *header = new QTreeWidgetItem(this);
	header->setText(0, tr("%n reference(s) to “%1”", nullptr, int(locations.size())).arg(symbol));
	header->setForeground(0, t.color("textMuted"));
	header->setFlags(Qt::ItemIsEnabled);
	for (auto it = byFile.constBegin(); it != byFile.constEnd(); ++it) {
		QStringList lines;
		QFile f(it.key());
		if (f.open(QIODevice::ReadOnly)) {
			lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
		}
		auto *file = new QTreeWidgetItem(this);
		const QString rel = m_root.isEmpty() ? it.key() : QDir(m_root).relativeFilePath(it.key());
		file->setText(0, QStringLiteral("%1   %2  (%3)").arg(QFileInfo(it.key()).fileName(), rel).arg(it.value().size()));
		file->setIcon(0, RYTE_THEME.icon(QStringLiteral("file-code")));
		for (const LspLocation &l : it.value()) {
			auto *item = new QTreeWidgetItem(file);
			const QString preview = lines.value(l.line).trimmed().left(200);
			item->setText(0, QStringLiteral("%1:%2   %3").arg(l.line + 1).arg(l.character + 1).arg(preview));
			item->setToolTip(0, preview);
			item->setData(0, Qt::UserRole, l.path);
			item->setData(0, Qt::UserRole + 1, l.line);
			item->setData(0, Qt::UserRole + 2, l.character);
		}
	}
	expandAll();
}

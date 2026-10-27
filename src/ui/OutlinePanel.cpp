#include "ui/OutlinePanel.h"
#include "ui/ImeText.h"

#include "core/Settings.h"
#include "editor/CodeEditor.h"
#include "editor/CodeEditorTab.h"
#include "theme/ThemeManager.h"

#include <QLabel>

#include <algorithm>
#include <QLineEdit>
#include <QTreeWidget>
#include <QVBoxLayout>

OutlinePanel::OutlinePanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 8, 10, 8);
	layout->setSpacing(6);
	auto *title = new QLabel(tr("OUTLINE"), this);
	title->setObjectName(QStringLiteral("PanelTitle"));
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter symbols"));
	m_filter->setClearButtonEnabled(true);
	m_empty = new QLabel(tr("No symbols in the active editor."), this);
	m_empty->setObjectName(QStringLiteral("Muted"));
	m_empty->setWordWrap(true);
	m_tree = new QTreeWidget(this);
	m_tree->setHeaderHidden(true);
	m_tree->setIndentation(14);
	m_tree->setIconSize(QSize(14, 14));
	layout->addWidget(title);
	layout->addWidget(m_filter);
	layout->addWidget(m_empty);
	layout->addWidget(m_tree, 1);

	connect(m_filter, &QLineEdit::textChanged, this, &OutlinePanel::rebuild);
	connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
		if (m_source) {
			m_source->editor()->goToLine(item->data(0, Qt::UserRole).toInt(), item->data(0, Qt::UserRole + 1).toInt());
		}
	});
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &OutlinePanel::rebuild);
	rebuild();
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key.startsWith(QLatin1String("outline."))) {
			rebuild();
		}
	});
}

QString OutlinePanel::kindIcon(int kind)
{
	switch (kind) {
	case 5: case 23: return QStringLiteral("project");    // class, struct
	case 2: case 3: case 4: return QStringLiteral("folder"); // module, namespace, package
	case 6: case 9: case 12: return QStringLiteral("play"); // method, constructor, function
	case 10: case 11: return QStringLiteral("files");     // enum, interface
	case 15: return QStringLiteral("font");               // string / heading
	default: return QStringLiteral("minus");
	}
}

QString OutlinePanel::kindName(int kind)
{
	switch (kind) {
	case 5: case 23: return tr("Classes");
	case 2: case 3: case 4: return tr("Modules");
	case 6: case 9: return tr("Methods");
	case 12: return tr("Functions");
	case 7: case 8: return tr("Properties");
	case 10: case 22: return tr("Enums");
	case 11: return tr("Interfaces");
	case 13: case 14: return tr("Variables");
	case 15: return tr("Headings");
	default: return tr("Other");
	}
}

void OutlinePanel::setSource(CodeEditorTab *tab)
{
	if (m_source == tab) {
		return;
	}
	disconnect(m_symbolsConnection);
	disconnect(m_cursorConnection);
	m_source = tab;
	if (tab) {
		m_symbolsConnection = connect(tab, &CodeEditorTab::symbolsChanged, this, &OutlinePanel::rebuild);
		m_cursorConnection = connect(tab->editor(), &QPlainTextEdit::cursorPositionChanged, this, &OutlinePanel::syncSelection);
	}
	rebuild();
}

void OutlinePanel::addSymbols(QTreeWidgetItem *parent, const QList<LspSymbol> &symbols, const QString &filter)
{
	const Theme &t = RYTE_THEME.theme();
	QList<LspSymbol> ordered = symbols;
	const QString order = Settings::stringValue("outline.sortOrder");
	if (order == QLatin1String("name")) {
		std::stable_sort(ordered.begin(), ordered.end(), [](const LspSymbol &a, const LspSymbol &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
	} else if (order == QLatin1String("kind")) {
		std::stable_sort(ordered.begin(), ordered.end(), [](const LspSymbol &a, const LspSymbol &b) { return a.kind < b.kind; });
	}
	const bool details = Settings::boolValue("outline.showDetails");
	for (const LspSymbol &s : ordered) {
		const bool matches = filter.isEmpty() || s.name.contains(filter, Qt::CaseInsensitive);
		auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
		item->setText(0, !details || s.detail.isEmpty() || s.detail.size() > 40 ? s.name : s.name + QStringLiteral("  ") + s.detail);
		item->setIcon(0, RYTE_THEME.icon(kindIcon(s.kind), s.kind == 5 || s.kind == 23 ? t.color("syntaxType") : t.color("syntaxFunction")));
		item->setData(0, Qt::UserRole, s.line);
		item->setData(0, Qt::UserRole + 1, s.character);
		item->setData(0, Qt::UserRole + 2, s.endLine);
		addSymbols(item, s.children, matches ? QString() : filter);
		if (!matches && item->childCount() == 0) {
			delete item;
		}
	}
}

void OutlinePanel::rebuild()
{
	m_tree->clear();
	if (m_source) {
		addSymbols(nullptr, m_source->symbols(), ImeText::liveText(m_filter).trimmed());
	}
	m_tree->expandAll();
	m_empty->setVisible(m_tree->topLevelItemCount() == 0);
	syncSelection();
}

void OutlinePanel::syncSelection()
{
	if (!m_source || !Settings::boolValue("outline.followCursor")) {
		return;
	}
	const int line = m_source->editor()->textCursor().blockNumber();
	QTreeWidgetItem *best = nullptr;
	for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
		const int start = (*it)->data(0, Qt::UserRole).toInt();
		const int end = qMax(start, (*it)->data(0, Qt::UserRole + 2).toInt());
		if (line >= start && line <= end) {
			best = *it; // deeper items come later in iteration order
		}
	}
	if (best) {
		m_tree->setCurrentItem(best);
		m_tree->scrollToItem(best);
	}
}

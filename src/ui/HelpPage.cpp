#include "ui/HelpPage.h"
#include <algorithm>
#include "ui/CommandPalette.h"
#include <QListWidget>

#include "core/I18n.h"
#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/ReadableBrowser.h"

#include <QAction>
#include <QDesktopServices>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QScrollBar>
#include <QSplitter>
#include <QAbstractTextDocumentLayout>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString escapeMd(QString text)
{
	text.replace(QLatin1Char('|'), QStringLiteral("\\|"));
	text.replace(QLatin1Char('\n'), QLatin1Char(' '));
	return text;
}

QString defaultText(const Settings::Definition &def)
{
	const QVariant v = def.defaultValue;
	if (def.type == QLatin1String("bool")) {
		return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
	}
	if (def.type == QLatin1String("list")) {
		return v.toStringList().join(QStringLiteral(", "));
	}
	if (def.type == QLatin1String("enum")) {
		for (const Settings::Option &o : def.options) {
			if (o.value == v.toString()) {
				return Settings::displayOption(o);
			}
		}
	}
	return v.toString();
}

// Underline every link. The default style sheet only applies to HTML, not to setMarkdown(),
// and monochrome themes would otherwise draw links in the text colour, so nobody could
// tell that "Open Folder…" in the guide runs the command.
void underlineLinks(QTextDocument *document)
{
	QTextCursor c(document);
	c.beginEditBlock();
	for (QTextBlock b = document->begin(); b.isValid(); b = b.next()) {
		for (auto it = b.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (frag.isValid() && frag.charFormat().isAnchor()) {
				QTextCharFormat link;
				link.setFontUnderline(true);
				c.setPosition(frag.position());
				c.setPosition(frag.position() + frag.length(), QTextCursor::KeepAnchor);
				c.mergeCharFormat(link);
			}
		}
	}
	c.endEditBlock();
}

} // namespace

HelpPage::HelpPage(const QList<QAction *> &commands, QWidget *parent)
	: EditorTab(parent)
	, m_commandActions(commands)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *split = new QSplitter(Qt::Horizontal, this);
	split->setChildrenCollapsible(false);

	auto *side = new QWidget(split);
	auto *sideLayout = new QVBoxLayout(side);
	sideLayout->setContentsMargins(14, 14, 6, 14);
	sideLayout->setSpacing(8);
	m_search = new QLineEdit(side);
	m_search->setPlaceholderText(tr("Search help (Enter: next, Shift+Enter: previous)"));
	m_search->setClearButtonEnabled(true);
	m_search->installEventFilter(this);
	m_toc = new QTreeWidget(side);
	m_toc->setHeaderHidden(true);
	m_toc->setFrameShape(QFrame::NoFrame);
	m_toc->setIndentation(14);
	// Commands matching the search, to run right from here.
	m_commandResults = new QListWidget(side);
	m_commandResults->setFrameShape(QFrame::NoFrame);
	m_commandResults->setToolTip(tr("Click to run the command"));
	m_commandResults->setMaximumHeight(160);
	m_commandResults->hide();
	sideLayout->addWidget(m_search);
	sideLayout->addWidget(m_commandResults);
	sideLayout->addWidget(m_toc, 1);
	connect(m_commandResults, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
		const int index = item->data(Qt::UserRole).toInt();
		if (index >= 0 && index < m_commandActions.size() && m_commandActions.at(index)) {
			m_commandActions.at(index)->trigger();
		}
	});

	m_view = new ReadableBrowser(split);
	m_view->setOpenLinks(false);
	split->addWidget(side);
	split->addWidget(m_view);
	split->setStretchFactor(1, 1);
	split->setSizes({ 280, 900 });
	layout->addWidget(split);

	applyStyle();
	m_view->document()->setMarkdown(guideMarkdown() + QStringLiteral("\n\n") + shortcutsMarkdown(commands) + QStringLiteral("\n\n") + settingsMarkdown());
	m_view->applyReadableFormat();
	ReadableBrowser::styleMarkdown(m_view->document(), RYTE_THEME.theme().color("surfaceAlt"), RYTE_THEME.theme().color("border"),
		RYTE_THEME.theme().color("textMuted"));
	underlineLinks(m_view->document());
	buildToc();
	m_view->moveCursor(QTextCursor::Start);
	// The table of contents follows the reading position.
	connect(m_view->verticalScrollBar(), &QScrollBar::valueChanged, this, &HelpPage::syncTocToScroll);

	connect(m_toc, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
		QTextCursor c(m_view->document());
		c.setPosition(item->data(0, Qt::UserRole).toInt());
		m_view->setTextCursor(c);
		// Put the heading at the top of the view.
		const QRect r = m_view->cursorRect(c);
		m_scrollingFromToc = true;
		m_view->verticalScrollBar()->setValue(m_view->verticalScrollBar()->value() + r.top() - 8);
		m_scrollingFromToc = false;
	});
	connect(m_view, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
		if (url.scheme() == QLatin1String("ryte-command")) {
			const QString id = url.path(QUrl::FullyDecoded);
			for (QAction *action : m_commandActions) {
				if (action && action->isEnabled() && action->property("commandId").toString() == id) {
					action->trigger();
					return;
				}
			}
			return;
		}
		if (url.scheme().startsWith(QLatin1String("http"))) {
			QDesktopServices::openUrl(url);
		}
	});
	connect(m_search, &QLineEdit::returnPressed, this, [this] { find(false); });
	connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
		updateCommandResults(text);
		// Filter the table of contents while typing.
		const QString q = text.trimmed();
		for (int i = 0; i < m_toc->topLevelItemCount(); ++i) {
			QTreeWidgetItem *top = m_toc->topLevelItem(i);
			bool anyChild = false;
			for (int j = 0; j < top->childCount(); ++j) {
				const bool match = q.isEmpty() || top->child(j)->text(0).contains(q, Qt::CaseInsensitive);
				top->child(j)->setHidden(!match);
				anyChild |= match;
			}
			top->setHidden(!(q.isEmpty() || anyChild || top->text(0).contains(q, Qt::CaseInsensitive)));
		}
	});
	connect(&RYTE_THEME, &ThemeManager::themeChanged, this, &HelpPage::applyStyle);
}

void HelpPage::applyStyle()
{
	const Theme &t = RYTE_THEME.theme();
	m_view->setStyleSheet(QStringLiteral("QTextBrowser { background: transparent; }"));
	m_view->document()->setDefaultStyleSheet(QStringLiteral(
		"body { color: %1; } a { color: %2; } h1, h2, h3 { color: %1; } "
		"code { color: %3; background: %4; } pre { background: %4; padding: 10px; } "
		"th { background: %4; text-align: left; padding: 4px 8px; } td { padding: 3px 8px; } blockquote { color: %5; }")
			.arg(t.color("text").name(), t.color("accent").name(), t.color("syntaxString").name(), t.color("surfaceAlt").name(),
				t.color("textMuted").name()));
	// Larger text with a little extra letter spacing reads much better for long help pages.
	QFont f = font();
	f.setPixelSize(qMax(15, t.uiFontSize + 5));
	f.setLetterSpacing(QFont::AbsoluteSpacing, 0.4);
	f.setWordSpacing(1.5);
	m_view->document()->setDefaultFont(f);
}

QString HelpPage::guideMarkdown() const
{
	// A short first-steps chapter comes first, for languages that have one. There is no
	// English fallback: someone reading another language keeps the guide as it was.
	QString beginnerGuide;
	for (const QString &lang : { I18n::effectiveLanguage(), I18n::effectiveLanguage().section(QLatin1Char('_'), 0, 0) }) {
		QFile f(QStringLiteral(":/help/beginner_%1.md").arg(lang));
		if (f.open(QIODevice::ReadOnly)) {
			beginnerGuide = QString::fromUtf8(f.readAll()) + QStringLiteral("\n\n");
			break;
		}
	}
	// The tools overview shares the existing searchable guide and table of contents.
	QString toolsGuide;
	const QString toolsLanguage = I18n::effectiveLanguage().startsWith(QLatin1String("ko")) ? QStringLiteral("ko") : QStringLiteral("en");
	QFile toolsFile(QStringLiteral(":/help/tools_%1.md").arg(toolsLanguage));
	if (toolsFile.open(QIODevice::ReadOnly)) {
		toolsGuide = QString::fromUtf8(toolsFile.readAll()) + QStringLiteral("\n\n");
	}
	// The guide is data: one Markdown file per language, English as fallback.
	for (const QString &lang : { I18n::effectiveLanguage(), I18n::effectiveLanguage().section(QLatin1Char('_'), 0, 0), QStringLiteral("en") }) {
		QFile f(QStringLiteral(":/help/%1.md").arg(lang));
		if (f.open(QIODevice::ReadOnly)) {
			return beginnerGuide + toolsGuide + QString::fromUtf8(f.readAll());
		}
	}
	return beginnerGuide + toolsGuide;
}

QString HelpPage::shortcutsMarkdown(const QList<QAction *> &commands) const
{
	QString md = QStringLiteral("# %1\n\n%2\n\n| %3 | %4 |\n|---|---|\n")
					 .arg(tr("Commands and Keyboard Shortcuts"),
						 tr("Every command in the menus and the command palette (Ctrl+Shift+P), generated from the running program."),
						 tr("Command"), tr("Shortcut"));
	for (QAction *a : commands) {
		QString text = a->text();
		QString keys = a->shortcut().toString(QKeySequence::NativeText);
		const qsizetype tab = text.indexOf(QLatin1Char('\t'));
		if (tab >= 0) {
			if (keys.isEmpty()) {
				keys = text.mid(tab + 1);
			}
			text = text.left(tab);
		}
		text.remove(QLatin1Char('&'));
		md += QStringLiteral("| %1 | %2 |\n").arg(escapeMd(text), keys.isEmpty() ? QStringLiteral("—") : QStringLiteral("`%1`").arg(escapeMd(keys)));
	}
	return md;
}

QString HelpPage::settingsMarkdown() const
{
	QString md = QStringLiteral("# %1\n\n%2\n\n")
					 .arg(tr("All Settings"),
						 tr("Every setting with its key and default value. Change them in Settings (Ctrl+,) or in settings.json."));
	QString category;
	for (const Settings::Definition &def : Settings::definitions()) {
		if (def.category != category) {
			category = def.category;
			md += QStringLiteral("\n## %1\n\n| %2 | %3 | %4 | %5 |\n|---|---|---|---|\n")
					  .arg(Settings::displayCategory(category), tr("Setting"), tr("Key"), tr("Default"), tr("Description"));
		}
		const QString def0 = defaultText(def);
		md += QStringLiteral("| **%1** | %2 | %3 | %4 |\n")
				  .arg(escapeMd(Settings::displayTitle(def)), def.key, def0.isEmpty() ? QStringLiteral("—") : escapeMd(def0),
					  escapeMd(Settings::displayDescription(def)));
	}
	return md;
}

void HelpPage::buildToc()
{
	m_toc->clear();
	QTreeWidgetItem *current = nullptr;
	for (QTextBlock b = m_view->document()->begin(); b.isValid(); b = b.next()) {
		const int level = b.blockFormat().headingLevel();
		if (level <= 0 || level > 2 || b.text().trimmed().isEmpty()) {
			continue;
		}
		auto *item = level == 1 || !current ? new QTreeWidgetItem(m_toc) : new QTreeWidgetItem(current);
		item->setText(0, b.text());
		item->setData(0, Qt::UserRole, b.position());
		if (level == 1) {
			current = item;
			QFont f = item->font(0);
			f.setBold(true);
			item->setFont(0, f);
		}
	}
	m_toc->collapseAll();
	if (m_toc->topLevelItemCount() > 0) {
		m_toc->topLevelItem(0)->setExpanded(true);
	}
}

void HelpPage::find(bool backwards)
{
	const QString q = m_search->text();
	if (q.isEmpty()) {
		return;
	}
	QTextDocument::FindFlags flags;
	if (backwards) {
		flags |= QTextDocument::FindBackward;
	}
	if (!m_view->find(q, flags)) {
		// Wrap around.
		QTextCursor c(m_view->document());
		if (backwards) {
			c.movePosition(QTextCursor::End);
		}
		m_view->setTextCursor(c);
		m_view->find(q, flags);
	}
}

void HelpPage::showSection(const QString &anchor)
{
	for (QTreeWidgetItemIterator it(m_toc); *it; ++it) {
		if ((*it)->text(0).contains(anchor, Qt::CaseInsensitive)) {
			m_search->clear();
			if ((*it)->parent()) {
				(*it)->parent()->setExpanded(true);
			} else {
				(*it)->setExpanded(true);
			}
			m_toc->setCurrentItem(*it);
			m_toc->scrollToItem(*it);
			emit m_toc->itemClicked(*it, 0);
			return;
		}
	}
}

bool HelpPage::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_search && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ShiftModifier)) {
			find(true);
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}

void HelpPage::syncTocToScroll()
{
	if (m_scrollingFromToc) {
		return;
	}
	// The last heading that starts above the top of the view (plus a little slack).
	const int top = m_view->verticalScrollBar()->value() + 40;
	QAbstractTextDocumentLayout *layout = m_view->document()->documentLayout();
	QTreeWidgetItem *current = nullptr;
	for (QTreeWidgetItemIterator it(m_toc); *it; ++it) {
		const QTextBlock block = m_view->document()->findBlock((*it)->data(0, Qt::UserRole).toInt());
		if (layout->blockBoundingRect(block).top() <= top) {
			current = *it;
		} else {
			break;
		}
	}
	if (!current || current == m_toc->currentItem()) {
		return;
	}
	if (current->parent()) {
		current->parent()->setExpanded(true);
	}
	const QSignalBlocker blocker(m_toc);
	m_toc->setCurrentItem(current);
	m_toc->scrollToItem(current);
}

void HelpPage::findText(const QString &text)
{
	const QSignalBlocker block(m_search);
	m_search->setText(text);
	updateCommandResults(text);
	m_view->moveCursor(QTextCursor::Start);
	find(false);
}

void HelpPage::updateCommandResults(const QString &text)
{
	m_commandResults->clear();
	const QString q = text.trimmed();
	if (q.size() < 2) {
		m_commandResults->hide();
		return;
	}
	QList<QPair<int, int>> scored;
	for (int i = 0; i < m_commandActions.size(); ++i) {
		const QAction *a = m_commandActions.at(i);
		if (!a || a->property("paletteHidden").toBool()) {
			continue;
		}
		const QString name = a->text().section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
		const int score = qMax(CommandPalette::fuzzyScore(q, name), CommandPalette::fuzzyScore(q, a->property("commandId").toString()));
		if (score > 0) {
			scored << qMakePair(score, i);
		}
	}
	std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	for (int n = 0; n < scored.size() && n < 6; ++n) {
		const QAction *a = m_commandActions.at(scored.at(n).second);
		const QString name = a->text().section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
		const QString keys = a->shortcut().toString(QKeySequence::NativeText);
		auto *item = new QListWidgetItem(RYTE_THEME.icon(QStringLiteral("play")), keys.isEmpty() ? name : QStringLiteral("%1    %2").arg(name, keys), m_commandResults);
		item->setData(Qt::UserRole, scored.at(n).second);
	}
	m_commandResults->setVisible(m_commandResults->count() > 0);
}

#include "editor/FindBar.h"
#include "ui/ImeText.h"

#include "core/Settings.h"

#include "editor/CodeEditor.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QHash>
#include <QMouseEvent>
#include <QVariantMap>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

QHash<QString, QVariantMap> &findStates();

FindBar::FindBar(CodeEditor *editor, QWidget *parent)
	: QFrame(parent)
	, m_editor(editor)
{
	setObjectName(QStringLiteral("Popup"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 6);
	layout->setSpacing(6);

	auto *findRow = new QHBoxLayout;
	m_find = new QLineEdit(this);
	m_find->setPlaceholderText(tr("Find"));
	m_find->setClearButtonEnabled(true);
	m_case = new QToolButton(this);
	m_case->setText(QStringLiteral("Aa"));
	m_case->setCheckable(true);
	m_case->setToolTip(tr("Match case"));
	m_regex = new QToolButton(this);
	m_regex->setText(QStringLiteral(".*"));
	m_regex->setCheckable(true);
	m_regex->setToolTip(tr("Regular expression"));
	m_inSelection = new QToolButton(this);
	m_inSelection->setText(QStringLiteral("≡"));
	m_inSelection->setCheckable(true);
	m_inSelection->setToolTip(tr("Find in selection"));
	m_count = new QLabel(this);
	m_count->setObjectName(QStringLiteral("Muted"));
	m_count->setMinimumWidth(70);
	auto *prev = new QToolButton(this);
	prev->setIcon(RYTE_THEME.icon(QStringLiteral("upload")));
	prev->setToolTip(tr("Previous (Shift+Enter)"));
	auto *next = new QToolButton(this);
	next->setIcon(RYTE_THEME.icon(QStringLiteral("download")));
	next->setToolTip(tr("Next (Enter)"));
	auto *closeBtn = new QToolButton(this);
	closeBtn->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
	findRow->addWidget(m_find, 1);
	findRow->addWidget(m_case);
	findRow->addWidget(m_regex);
	findRow->addWidget(m_inSelection);
	findRow->addWidget(m_count);
	findRow->addWidget(prev);
	findRow->addWidget(next);
	// More: every match as a cursor, or the matches / their lines to the clipboard.
	auto *more = new QToolButton(this);
	more->setText(QStringLiteral("⋯"));
	more->setToolTip(tr("More"));
	more->setPopupMode(QToolButton::InstantPopup);
	auto *moreMenu = new QMenu(more);
	moreMenu->addAction(tr("Select All Matches (Alt+Enter)"), this, &FindBar::selectAllMatches);
	moreMenu->addAction(tr("Copy All Matches"), this, [this] { copyMatches(false); });
	moreMenu->addAction(tr("Copy Matching Lines"), this, [this] { copyMatches(true); });
	more->setMenu(moreMenu);
	findRow->addWidget(more);
	findRow->addWidget(closeBtn);
	layout->addLayout(findRow);

	m_replaceRow = new QWidget(this);
	auto *replaceRow = new QHBoxLayout(m_replaceRow);
	replaceRow->setContentsMargins(0, 0, 0, 0);
	m_replace = new QLineEdit(m_replaceRow);
	m_replace->setPlaceholderText(tr("Replace"));
	m_preserveCase = new QToolButton(m_replaceRow);
	m_preserveCase->setText(QStringLiteral("AB"));
	m_preserveCase->setCheckable(true);
	m_preserveCase->setChecked(Settings::boolValue("editor.find.preserveCase"));
	m_preserveCase->setToolTip(tr("Preserve case: foo → bar, Foo → Bar, FOO → BAR"));
	connect(m_preserveCase, &QToolButton::toggled, this, [](bool on) { Settings::setValue(QStringLiteral("editor.find.preserveCase"), on); });
	auto *one = new QPushButton(tr("Replace"), m_replaceRow);
	auto *all = new QPushButton(tr("Replace All"), m_replaceRow);
	replaceRow->addWidget(m_replace, 1);
	replaceRow->addWidget(m_preserveCase);
	replaceRow->addWidget(one);
	replaceRow->addWidget(all);
	layout->addWidget(m_replaceRow);

	connect(m_find, &QLineEdit::textChanged, this, &FindBar::refresh);
	connect(m_case, &QToolButton::toggled, this, &FindBar::refresh);
	connect(m_regex, &QToolButton::toggled, this, &FindBar::refresh);
	connect(m_inSelection, &QToolButton::toggled, this, [this](bool on) {
		if (on && (m_scope.isNull() || !m_scope.hasSelection())) {
			m_scope = m_editor->textCursor();
		}
		refresh();
	});
	connect(m_find, &QLineEdit::returnPressed, this, [this] { find(false); });
	// Shift+Enter and Alt+Enter before the line edit turns them into a plain Enter.
	m_find->installEventFilter(this);
	connect(prev, &QToolButton::clicked, this, [this] { find(true); });
	connect(next, &QToolButton::clicked, this, [this] { find(false); });
	connect(closeBtn, &QToolButton::clicked, this, &FindBar::close);
	connect(one, &QPushButton::clicked, this, &FindBar::replaceOne);
	connect(all, &QPushButton::clicked, this, &FindBar::replaceAll);
	connect(m_replace, &QLineEdit::returnPressed, this, &FindBar::replaceOne);

	hide();
}

void FindBar::open(bool replace)
{
	m_replaceRow->setVisible(replace);
	const bool wasOpen = isVisible();
	if (!wasOpen) {
		m_case->setChecked(Settings::boolValue("editor.find.caseSensitive"));
		m_regex->setChecked(Settings::boolValue("editor.find.regex"));
	}
	// Options, search text and position come back per file.
	const QString key = m_editor->filePath();
	const QVariantMap state = property("ryteRestored").toBool() ? QVariantMap() : findStates().value(key);
	if (!state.isEmpty()) {
		m_find->setText(state.value(QStringLiteral("term")).toString());
		m_case->setChecked(state.value(QStringLiteral("case")).toBool());
		m_regex->setChecked(state.value(QStringLiteral("regex")).toBool());
		m_offset = state.value(QStringLiteral("offset")).toPoint();
		setProperty("ryteRestored", true);
	}
	const QString selected = m_editor->textCursor().selectedText();
	// Several lines selected: search inside them.
	const bool multiLine = selected.contains(QChar::ParagraphSeparator);
	m_inSelection->blockSignals(true);
	m_inSelection->setChecked(multiLine && Settings::boolValue("editor.find.autoFindInSelection"));
	m_inSelection->blockSignals(false);
	m_scope = multiLine ? m_editor->textCursor() : QTextCursor();
	if (Settings::boolValue("editor.find.seedSearchStringFromSelection") && !selected.isEmpty() && !multiLine) {
		m_find->setText(selected);
	}
	const bool wasVisible = isVisible();
	adjustSize();
	if (!wasVisible) {
		Anim::popIn(this, -12, 200);
	}
	m_find->setFocus();
	m_find->selectAll();
	refresh();
}

void FindBar::close()
{
	remember();
	m_editor->setFindHighlights(QString(), false, false);
	Anim::fadeOut(this, 140);
	m_editor->setFocus();
}

bool FindBar::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_find && event->type() == QEvent::KeyPress) {
		const auto *key = static_cast<QKeyEvent *>(event);
		if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
			if (key->modifiers() & Qt::AltModifier) {
				selectAllMatches();
				return true;
			}
			if (key->modifiers() & Qt::ShiftModifier) {
				find(true);
				return true;
			}
		}
	}
	return QFrame::eventFilter(watched, event);
}

void FindBar::selectAllMatches()
{
	const QList<QPair<int, int>> all = matches();
	if (all.isEmpty()) {
		return;
	}
	QList<QTextCursor> cursors;
	// The match at or after the cursor stays the main one.
	const int at = m_editor->textCursor().selectionStart();
	int main = 0;
	for (int i = 0; i < all.size(); ++i) {
		if (all.at(i).first >= at) {
			main = i;
			break;
		}
	}
	for (int k = 0; k < all.size(); ++k) {
		const auto &m = all.at((main + k) % all.size());
		QTextCursor c(m_editor->document());
		c.setPosition(m.first);
		c.setPosition(m.second, QTextCursor::KeepAnchor);
		cursors << c;
	}
	hide();
	m_editor->setCursors(cursors);
	m_editor->setFocus();
}

void FindBar::copyMatches(bool wholeLines)
{
	const QList<QPair<int, int>> all = matches();
	if (all.isEmpty()) {
		return;
	}
	QStringList out;
	int lastLine = -1;
	QTextDocument *doc = m_editor->document();
	for (const auto &m : all) {
		if (wholeLines) {
			const QTextBlock block = doc->findBlock(m.first);
			if (block.blockNumber() != lastLine) {
				out << block.text();
				lastLine = block.blockNumber();
			}
		} else {
			QTextCursor c(doc);
			c.setPosition(m.first);
			c.setPosition(m.second, QTextCursor::KeepAnchor);
			out << c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
		}
	}
	QApplication::clipboard()->setText(out.join(QLatin1Char('\n')));
	m_count->setText(wholeLines ? tr("%n line(s) copied", nullptr, int(out.size())) : tr("%n match(es) copied", nullptr, int(out.size())));
}

void FindBar::keyPressEvent(QKeyEvent *event)
{
	if (event->key() == Qt::Key_Escape) {
		close();
		return;
	}
	if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && (event->modifiers() & Qt::ShiftModifier)) {
		find(true);
		return;
	}
	QFrame::keyPressEvent(event);
}

void FindBar::refresh()
{
	const QString term = ImeText::liveText(m_find);
	m_editor->setFindHighlights(Settings::boolValue("editor.find.highlightAll") ? term : QString(), m_case->isChecked(), m_regex->isChecked());
	if (term.isEmpty()) {
		m_count->clear();
		return;
	}
	// "3 / 27": which match the selection is on, out of all of them.
	const QList<QPair<int, int>> all = matches();
	const int count = int(all.size());
	const QTextCursor c = m_editor->textCursor();
	int current = 0;
	for (int i = 0; i < all.size(); ++i) {
		if (all.at(i).first == c.selectionStart() && all.at(i).second == c.selectionEnd()) {
			current = i + 1;
			break;
		}
	}
	m_count->setText(count == 0 ? tr("No results") : current > 0 ? QStringLiteral("%1 / %2").arg(current).arg(count) : tr("%n result(s)", nullptr, count));
}

void FindBar::find(bool backwards)
{
	const QString term = ImeText::liveText(m_find);
	if (term.isEmpty()) {
		return;
	}
	QTextDocument::FindFlags flags;
	if (m_case->isChecked()) {
		flags |= QTextDocument::FindCaseSensitively;
	}
	if (backwards) {
		flags |= QTextDocument::FindBackward;
	}
	QTextDocument *doc = m_editor->document();
	auto search = [&](const QTextCursor &from) {
		if (m_regex->isChecked()) {
			return doc->find(QRegularExpression(term, m_case->isChecked() ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption), from, flags);
		}
		return doc->find(term, from, flags);
	};
	const bool scoped = m_inSelection->isChecked() && !m_scope.isNull();
	QTextCursor from = m_editor->textCursor();
	if (scoped && (from.position() < m_scope.selectionStart() || from.position() > m_scope.selectionEnd())) {
		from.setPosition(backwards ? m_scope.selectionEnd() : m_scope.selectionStart());
	}
	QTextCursor c = search(from);
	if (scoped && !c.isNull() && !inScope(c)) {
		c = QTextCursor();
	}
	if (c.isNull() && Settings::boolValue("editor.find.loop")) {
		QTextCursor wrap(doc);
		if (scoped) {
			wrap.setPosition(backwards ? m_scope.selectionEnd() : m_scope.selectionStart());
		} else if (backwards) {
			wrap.movePosition(QTextCursor::End);
		}
		c = search(wrap);
		if (scoped && !c.isNull() && !inScope(c)) {
			c = QTextCursor();
		}
	}
	if (!c.isNull()) {
		m_editor->setTextCursor(c);
		m_editor->centerCursor();
	}
	refresh();
}

// With "preserve case", the replacement copies the matched text's case: all caps,
// capitalized or lower case.
QString FindBar::replacementFor(const QString &matched) const
{
	const QString replacement = m_replace->text();
	if (!m_preserveCase->isChecked() || matched.isEmpty() || replacement.isEmpty()) {
		return replacement;
	}
	bool hasLetter = false;
	bool allUpper = true;
	bool allLower = true;
	for (const QChar c : matched) {
		if (c.isLetter()) {
			hasLetter = true;
			allUpper = allUpper && c.isUpper();
			allLower = allLower && c.isLower();
		}
	}
	if (!hasLetter) {
		return replacement;
	}
	if (allUpper && matched.size() > 1) {
		return replacement.toUpper();
	}
	if (allLower) {
		return replacement.toLower();
	}
	if (matched.at(0).isUpper()) {
		return replacement.left(1).toUpper() + replacement.mid(1);
	}
	return replacement;
}

void FindBar::replaceOne()
{
	QTextCursor c = m_editor->textCursor();
	if (c.hasSelection()) {
		const QString sel = c.selectedText();
		const bool matches = m_regex->isChecked()
			? QRegularExpression(QStringLiteral("^(?:%1)$").arg(ImeText::liveText(m_find))).match(sel).hasMatch()
			: sel.compare(ImeText::liveText(m_find), m_case->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0;
		if (matches) {
			c.insertText(replacementFor(sel));
		}
	}
	find(false);
	refresh();
}

void FindBar::replaceAll()
{
	const QString term = ImeText::liveText(m_find);
	if (term.isEmpty()) {
		return;
	}
	QTextDocument *doc = m_editor->document();
	QTextDocument::FindFlags flags;
	if (m_case->isChecked()) {
		flags |= QTextDocument::FindCaseSensitively;
	}
	QTextCursor edit(doc);
	edit.beginEditBlock();
	QTextCursor c(doc);
	int replaced = 0;
	while (replaced < 100000) {
		c = m_regex->isChecked()
			? doc->find(QRegularExpression(term, m_case->isChecked() ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption), c, flags)
			: doc->find(term, c, flags);
		if (c.isNull() || !c.hasSelection()) {
			break;
		}
		if (m_inSelection->isChecked() && !m_scope.isNull() && !inScope(c)) {
			if (c.selectionStart() > m_scope.selectionEnd()) {
				break;
			}
			continue;
		}
		c.insertText(replacementFor(c.selectedText()));
		++replaced;
	}
	edit.endEditBlock();
	m_count->setText(tr("Replaced %n", nullptr, replaced));
	m_editor->setFindHighlights(term, m_case->isChecked(), m_regex->isChecked());
}

// ---------------------------------------------------------------------------
// Scope, match list, per-file memory and dragging
// ---------------------------------------------------------------------------

QHash<QString, QVariantMap> &findStates()
{
	static QHash<QString, QVariantMap> states;
	return states;
}

bool FindBar::inScope(const QTextCursor &match) const
{
	return match.selectionStart() >= m_scope.selectionStart() && match.selectionEnd() <= m_scope.selectionEnd();
}

QList<QPair<int, int>> FindBar::matches() const
{
	QList<QPair<int, int>> list;
	const QString term = ImeText::liveText(m_find);
	if (term.isEmpty()) {
		return list;
	}
	const QString text = m_editor->toPlainText();
	const bool scoped = m_inSelection->isChecked() && !m_scope.isNull();
	const int from = scoped ? m_scope.selectionStart() : 0;
	const int to = scoped ? m_scope.selectionEnd() : int(text.size());
	if (m_regex->isChecked()) {
		const QRegularExpression re(term, m_case->isChecked() ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
		if (!re.isValid()) {
			return list;
		}
		auto it = re.globalMatch(text, from);
		while (it.hasNext() && list.size() < 99999) {
			const QRegularExpressionMatch m = it.next();
			if (m.capturedLength() == 0 || m.capturedEnd() > to) {
				break;
			}
			list << qMakePair(int(m.capturedStart()), int(m.capturedEnd()));
		}
	} else {
		const Qt::CaseSensitivity cs = m_case->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
		for (qsizetype i = text.indexOf(term, from, cs); i >= 0 && i + term.size() <= to && list.size() < 99999; i = text.indexOf(term, i + term.size(), cs)) {
			list << qMakePair(int(i), int(i + term.size()));
		}
	}
	return list;
}

void FindBar::remember() const
{
	if (m_editor->filePath().isEmpty()) {
		return;
	}
	QVariantMap state;
	state.insert(QStringLiteral("term"), m_find->text());
	state.insert(QStringLiteral("case"), m_case->isChecked());
	state.insert(QStringLiteral("regex"), m_regex->isChecked());
	state.insert(QStringLiteral("offset"), m_offset);
	findStates().insert(m_editor->filePath(), state);
}

// The bar can be dragged by its background; it stays where it was put for this file.
void FindBar::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		m_dragging = true;
		m_dragStart = event->globalPosition().toPoint() - m_offset;
		return;
	}
	QFrame::mousePressEvent(event);
}

void FindBar::mouseMoveEvent(QMouseEvent *event)
{
	if (m_dragging) {
		const QPoint before = m_offset;
		m_offset = event->globalPosition().toPoint() - m_dragStart;
		move(pos() + (m_offset - before));
		return;
	}
	QFrame::mouseMoveEvent(event);
}

void FindBar::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_dragging) {
		m_dragging = false;
		remember();
		return;
	}
	QFrame::mouseReleaseEvent(event);
}

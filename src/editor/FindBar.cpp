#include "editor/FindBar.h"

#include "core/Settings.h"

#include "editor/CodeEditor.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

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
	findRow->addWidget(m_count);
	findRow->addWidget(prev);
	findRow->addWidget(next);
	findRow->addWidget(closeBtn);
	layout->addLayout(findRow);

	m_replaceRow = new QWidget(this);
	auto *replaceRow = new QHBoxLayout(m_replaceRow);
	replaceRow->setContentsMargins(0, 0, 0, 0);
	m_replace = new QLineEdit(m_replaceRow);
	m_replace->setPlaceholderText(tr("Replace"));
	auto *one = new QPushButton(tr("Replace"), m_replaceRow);
	auto *all = new QPushButton(tr("Replace All"), m_replaceRow);
	replaceRow->addWidget(m_replace, 1);
	replaceRow->addWidget(one);
	replaceRow->addWidget(all);
	layout->addWidget(m_replaceRow);

	connect(m_find, &QLineEdit::textChanged, this, &FindBar::refresh);
	connect(m_case, &QToolButton::toggled, this, &FindBar::refresh);
	connect(m_regex, &QToolButton::toggled, this, &FindBar::refresh);
	connect(m_find, &QLineEdit::returnPressed, this, [this] { find(false); });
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
	const QString selected = m_editor->textCursor().selectedText();
	if (Settings::boolValue("editor.find.seedSearchStringFromSelection") && !selected.isEmpty() && !selected.contains(QChar::ParagraphSeparator)) {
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
	m_editor->setFindHighlights(QString(), false, false);
	Anim::fadeOut(this, 140);
	m_editor->setFocus();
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
	const QString term = m_find->text();
	m_editor->setFindHighlights(Settings::boolValue("editor.find.highlightAll") ? term : QString(), m_case->isChecked(), m_regex->isChecked());
	if (term.isEmpty()) {
		m_count->clear();
		return;
	}
	int count = 0;
	const QString text = m_editor->toPlainText();
	if (m_regex->isChecked()) {
		const QRegularExpression re(term, m_case->isChecked() ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
		if (re.isValid()) {
			auto it = re.globalMatch(text);
			while (it.hasNext() && count < 99999) {
				if (it.next().capturedLength() == 0) {
					break;
				}
				++count;
			}
		}
	} else {
		count = text.count(term, m_case->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive);
	}
	m_count->setText(count == 0 ? tr("No results") : tr("%n result(s)", nullptr, count));
}

void FindBar::find(bool backwards)
{
	const QString term = m_find->text();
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
	QTextCursor c = search(m_editor->textCursor());
	if (c.isNull() && Settings::boolValue("editor.find.loop")) {
		QTextCursor wrap(doc);
		if (backwards) {
			wrap.movePosition(QTextCursor::End);
		}
		c = search(wrap);
	}
	if (!c.isNull()) {
		m_editor->setTextCursor(c);
		m_editor->centerCursor();
	}
}

void FindBar::replaceOne()
{
	QTextCursor c = m_editor->textCursor();
	if (c.hasSelection()) {
		const QString sel = c.selectedText();
		const bool matches = m_regex->isChecked()
			? QRegularExpression(QStringLiteral("^(?:%1)$").arg(m_find->text())).match(sel).hasMatch()
			: sel.compare(m_find->text(), m_case->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0;
		if (matches) {
			c.insertText(m_replace->text());
		}
	}
	find(false);
	refresh();
}

void FindBar::replaceAll()
{
	const QString term = m_find->text();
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
		c.insertText(m_replace->text());
		++replaced;
	}
	edit.endEditBlock();
	m_count->setText(tr("Replaced %n", nullptr, replaced));
	m_editor->setFindHighlights(term, m_case->isChecked(), m_regex->isChecked());
}

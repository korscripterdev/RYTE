#include "editor/RegexTester.h"

#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSplitter>
#include <QTextBlock>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
constexpr int kMaxMatches = 5000;
}

RegexTester::RegexTester(const QString &pattern, const QString &text, QWidget *parent)
	: EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 8, 10, 8);
	auto *form = new QFormLayout;
	m_pattern = new QLineEdit(pattern, this);
	m_pattern->setFont(RYTE_THEME.editorFont());
	m_pattern->setPlaceholderText(QStringLiteral("e.g. (\\w+)@(\\w+)\\.com"));
	m_replace = new QLineEdit(this);
	m_replace->setFont(RYTE_THEME.editorFont());
	m_replace->setPlaceholderText(tr("Replacement (\\1 or $1 for groups); empty shows no replacement"));
	form->addRow(tr("Pattern:"), m_pattern);
	form->addRow(tr("Replace:"), m_replace);
	layout->addLayout(form);
	auto *options = new QHBoxLayout;
	m_ignoreCase = new QCheckBox(tr("Ignore case (i)"), this);
	m_multiline = new QCheckBox(tr("^ $ per line (m)"), this);
	m_dotAll = new QCheckBox(tr(". matches newlines (s)"), this);
	m_extended = new QCheckBox(tr("Ignore spaces (x)"), this);
	m_multiline->setChecked(true);
	for (QCheckBox *c : { m_ignoreCase, m_multiline, m_dotAll, m_extended }) {
		options->addWidget(c);
		connect(c, &QCheckBox::toggled, this, &RegexTester::run);
	}
	options->addStretch(1);
	m_status = new QLabel(this);
	options->addWidget(m_status);
	layout->addLayout(options);

	auto *split = new QSplitter(Qt::Vertical, this);
	m_text = new QPlainTextEdit(text.isEmpty() ? tr("Type or paste the text to test here.\nalice@example.com, bob@test.com\n2026-11-20 12:34") : text, split);
	m_text->setFont(RYTE_THEME.editorFont());
	m_matches = new QTreeWidget(split);
	m_matches->setHeaderLabels({ tr("Match"), tr("Position"), tr("Text") });
	m_matches->setRootIsDecorated(true);
	m_matches->header()->setStretchLastSection(true);
	m_result = new QPlainTextEdit(split);
	m_result->setReadOnly(true);
	m_result->setFont(RYTE_THEME.editorFont());
	m_result->setPlaceholderText(tr("The text after replacing appears here."));
	split->setSizes({ 300, 200, 120 });
	layout->addWidget(split, 1);

	connect(m_pattern, &QLineEdit::textChanged, this, &RegexTester::run);
	connect(m_replace, &QLineEdit::textChanged, this, &RegexTester::run);
	connect(m_text, &QPlainTextEdit::textChanged, this, &RegexTester::run);
	connect(m_matches, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
		QTextCursor c(m_text->document());
		c.setPosition(item->data(0, Qt::UserRole).toInt());
		c.setPosition(item->data(0, Qt::UserRole + 1).toInt(), QTextCursor::KeepAnchor);
		m_text->setTextCursor(c);
	});
	run();
	m_pattern->setFocus();
}

void RegexTester::run()
{
	QRegularExpression::PatternOptions options;
	options.setFlag(QRegularExpression::CaseInsensitiveOption, m_ignoreCase->isChecked());
	options.setFlag(QRegularExpression::MultilineOption, m_multiline->isChecked());
	options.setFlag(QRegularExpression::DotMatchesEverythingOption, m_dotAll->isChecked());
	options.setFlag(QRegularExpression::ExtendedPatternSyntaxOption, m_extended->isChecked());
	const QRegularExpression re(m_pattern->text(), options);
	m_matches->clear();
	m_result->clear();
	QList<QTextEdit::ExtraSelection> marks;
	const Theme &t = RYTE_THEME.theme();
	if (m_pattern->text().isEmpty()) {
		m_status->setText(QString());
		m_text->setExtraSelections(marks);
		return;
	}
	if (!re.isValid()) {
		m_status->setText(tr("<span style='color:%1'>Error at %2: %3</span>")
							  .arg(t.color(QStringLiteral("error")).name())
							  .arg(re.patternErrorOffset())
							  .arg(re.errorString().toHtmlEscaped()));
		m_text->setExtraSelections(marks);
		return;
	}
	const QString text = m_text->toPlainText();
	int count = 0;
	QColor match = t.color(QStringLiteral("accent"));
	match.setAlpha(80);
	for (auto it = re.globalMatch(text); it.hasNext() && count < kMaxMatches;) {
		const QRegularExpressionMatch m = it.next();
		++count;
		QTextEdit::ExtraSelection s;
		s.cursor = QTextCursor(m_text->document());
		s.cursor.setPosition(int(m.capturedStart()));
		s.cursor.setPosition(int(m.capturedEnd()), QTextCursor::KeepAnchor);
		s.format.setBackground(match);
		s.format.setFontUnderline(m.capturedLength() == 0);
		marks << s;
		auto *item = new QTreeWidgetItem(m_matches, { QString::number(count), QStringLiteral("%1–%2").arg(m.capturedStart()).arg(m.capturedEnd()), m.captured(0) });
		item->setData(0, Qt::UserRole, int(m.capturedStart()));
		item->setData(0, Qt::UserRole + 1, int(m.capturedEnd()));
		const QStringList names = re.namedCaptureGroups();
		for (int g = 1; g <= re.captureCount(); ++g) {
			const QString label = names.value(g).isEmpty() ? QStringLiteral("$%1").arg(g) : QStringLiteral("$%1 %2").arg(g).arg(names.at(g));
			auto *group = new QTreeWidgetItem(item, { label, m.capturedStart(g) < 0 ? QString() : QStringLiteral("%1–%2").arg(m.capturedStart(g)).arg(m.capturedEnd(g)),
														m.capturedStart(g) < 0 ? tr("(no match)") : m.captured(g) });
			group->setData(0, Qt::UserRole, int(qMax<qsizetype>(0, m.capturedStart(g))));
			group->setData(0, Qt::UserRole + 1, int(qMax<qsizetype>(0, m.capturedEnd(g))));
		}
	}
	m_matches->expandAll();
	m_matches->resizeColumnToContents(0);
	m_matches->resizeColumnToContents(1);
	m_text->setExtraSelections(marks);
	m_status->setText(count >= kMaxMatches ? tr("First %1 matches").arg(kMaxMatches) : tr("%n match(es)", nullptr, count));
	if (!m_replace->text().isEmpty()) {
		// $1 style is common elsewhere; QRegularExpression replacement takes \1.
		QString replacement = m_replace->text();
		replacement.replace(QRegularExpression(QStringLiteral("\\$(\\d+)")), QStringLiteral("\\\\1"));
		m_result->setPlainText(QString(text).replace(re, replacement));
	}
}

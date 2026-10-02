#include "explorer/SearchEditorTab.h"

#include "core/Settings.h"
#include "core/Workspace.h"
#include "editor/CodeEditor.h"
#include "editor/Languages.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace {

QToolButton *toggle(const QString &text, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setText(text);
	b->setToolTip(tip);
	b->setCheckable(true);
	return b;
}

} // namespace

bool SearchEditorTab::isSearchFile(const QString &path)
{
	return path.endsWith(QLatin1String(".code-search"), Qt::CaseInsensitive);
}

SearchEditorTab::SearchEditorTab(QWidget *parent)
	: EditorTab(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 0);
	layout->setSpacing(4);

	auto *row = new QHBoxLayout;
	row->setSpacing(4);
	m_query = new QLineEdit(this);
	m_query->setPlaceholderText(tr("Search (Enter to search)"));
	m_query->setClearButtonEnabled(true);
	m_case = toggle(QStringLiteral("Aa"), tr("Match Case"), this);
	m_word = toggle(QStringLiteral("ab"), tr("Match Whole Word"), this);
	m_regex = toggle(QStringLiteral(".*"), tr("Use Regular Expression"), this);
	m_context = new QSpinBox(this);
	m_context->setRange(0, 20);
	m_context->setValue(1);
	m_context->setPrefix(tr("Context: "));
	m_context->setToolTip(tr("Lines of context around each result"));
	row->addWidget(m_query, 1);
	row->addWidget(m_case);
	row->addWidget(m_word);
	row->addWidget(m_regex);
	row->addWidget(m_context);
	layout->addLayout(row);

	auto *filters = new QHBoxLayout;
	filters->setSpacing(4);
	m_include = new QLineEdit(this);
	m_include->setPlaceholderText(tr("Files to include, e.g. *.cpp, ./src/**"));
	m_exclude = new QLineEdit(this);
	m_exclude->setPlaceholderText(tr("Files to exclude, e.g. build/*, *.min.js"));
	filters->addWidget(m_include, 1);
	filters->addWidget(m_exclude, 1);
	layout->addLayout(filters);

	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(m_summary);

	m_editor = new CodeEditor(this);
	m_editor->setLanguage(Languages::plainText());
	m_editor->setReadOnly(true);
	m_editor->setMinimapVisible(false);
	m_editor->viewport()->installEventFilter(this);
	m_editor->installEventFilter(this);
	layout->addWidget(m_editor, 1);

	for (QLineEdit *edit : { m_query, m_include, m_exclude }) {
		connect(edit, &QLineEdit::returnPressed, this, &SearchEditorTab::runSearch);
	}
	for (QToolButton *b : { m_case, m_word, m_regex }) {
		connect(b, &QToolButton::toggled, this, &SearchEditorTab::runSearch);
	}
	connect(m_context, &QSpinBox::valueChanged, this, &SearchEditorTab::runSearch);
	connect(&m_watcher, &QFutureWatcher<QList<SearchHit>>::finished, this, &SearchEditorTab::showResults);
	m_case->setChecked(::Settings::boolValue("search.caseSensitive"));
	m_regex->setChecked(::Settings::boolValue("search.useRegex"));
	m_context->setValue(qBound(0, ::Settings::intValue("search.searchEditor.defaultContextLines"), 20));
}

QString SearchEditorTab::title() const
{
	if (!m_path.isEmpty()) {
		return QFileInfo(m_path).fileName();
	}
	return m_lastQuery.isEmpty() ? tr("Search") : tr("Search: %1").arg(m_lastQuery.left(30));
}

SearchEditorTab::Settings SearchEditorTab::current() const
{
	Settings s;
	s.query = m_query->text();
	s.include = m_include->text();
	s.exclude = m_exclude->text();
	s.matchCase = m_case->isChecked();
	s.wholeWord = m_word->isChecked();
	s.regex = m_regex->isChecked();
	s.contextLines = m_context->value();
	return s;
}

void SearchEditorTab::setSearch(const Settings &s, bool run)
{
	const QSignalBlocker b1(m_case), b2(m_word), b3(m_regex), b4(m_context);
	m_query->setText(s.query);
	m_include->setText(s.include);
	m_exclude->setText(s.exclude);
	m_case->setChecked(s.matchCase);
	m_word->setChecked(s.wholeWord);
	m_regex->setChecked(s.regex);
	m_context->setValue(s.contextLines);
	if (run) {
		runSearch();
	}
}

void SearchEditorTab::focusQuery()
{
	m_query->setFocus();
	m_query->selectAll();
}

void SearchEditorTab::runSearch()
{
	const Settings s = current();
	if (s.query.isEmpty()) {
		return;
	}
	if (Workspace::paths().isEmpty()) {
		m_summary->setText(tr("Open a folder to search"));
		return;
	}
	QString source = s.regex ? s.query : QRegularExpression::escape(s.query);
	if (s.wholeWord) {
		source = QStringLiteral("\\b(?:%1)\\b").arg(source);
	}
	bool caseSensitive = s.matchCase;
	if (!caseSensitive && ::Settings::boolValue("search.smartCase") && s.query != s.query.toLower()) {
		caseSensitive = true;
	}
	const QRegularExpression re(source, caseSensitive ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
	if (!re.isValid()) {
		m_summary->setText(tr("Invalid regular expression: %1").arg(re.errorString()));
		return;
	}
	m_lastQuery = s.query;
	emit titleChanged();
	m_summary->setText(tr("Searching…"));
	FileSearch::Query q;
	q.roots = Workspace::paths();
	q.pattern = re;
	q.include = s.include;
	q.exclude = s.exclude;
	q.contextLines = s.contextLines;
	q.openTexts = m_openTexts ? m_openTexts() : QHash<QString, QString>();
	FileSearch::prepare(q);
	m_watcher.setFuture(QtConcurrent::run(&FileSearch::search, q));
}

QString SearchEditorTab::header() const
{
	const Settings s = current();
	QStringList flags;
	if (s.matchCase) {
		flags << QStringLiteral("CaseSensitive");
	}
	if (s.wholeWord) {
		flags << QStringLiteral("WordMatch");
	}
	if (s.regex) {
		flags << QStringLiteral("RegExp");
	}
	QString out = QStringLiteral("# Query: %1\n").arg(QString(s.query).replace(QLatin1Char('\n'), QLatin1String("\\n")));
	if (!flags.isEmpty()) {
		out += QStringLiteral("# Flags: %1\n").arg(flags.join(QLatin1Char(' ')));
	}
	if (!s.include.isEmpty()) {
		out += QStringLiteral("# Including: %1\n").arg(s.include);
	}
	if (!s.exclude.isEmpty()) {
		out += QStringLiteral("# Excluding: %1\n").arg(s.exclude);
	}
	if (s.contextLines > 0) {
		out += QStringLiteral("# ContextLines: %1\n").arg(s.contextLines);
	}
	return out;
}

void SearchEditorTab::showResults()
{
	const QList<SearchHit> hits = m_watcher.result();
	m_locations.clear();
	QStringList lines = header().split(QLatin1Char('\n'));
	lines.removeLast();
	lines << QString();
	// Group by file, keeping the order of the search.
	QStringList order;
	QHash<QString, QList<SearchHit>> byFile;
	for (const SearchHit &h : hits) {
		if (!byFile.contains(h.path)) {
			order << h.path;
		}
		byFile[h.path] << h;
	}
	lines << tr("%1 results - %2 files").arg(hits.size()).arg(order.size());
	QHash<int, QColor> lineMarks;
	const Theme &t = RYTE_THEME.theme();
	QColor fileColor = t.color("accent");
	fileColor.setAlpha(30);
	for (const QString &path : std::as_const(order)) {
		lines << QString();
		lineMarks.insert(int(lines.size()), fileColor);
		m_locations.insert(int(lines.size()), Location { path, 0, 0 });
		lines << FileSearch::displayPath(path) + QLatin1Char(':');
		const QList<SearchHit> &fileHits = byFile[path];
		int lastPrinted = -1; // last source line already shown
		for (int i = 0; i < fileHits.size(); ++i) {
			const SearchHit &h = fileHits.at(i);
			const int width = 5;
			// Context before (skipping lines already printed).
			for (int b = 0; b < h.before.size(); ++b) {
				const int src = h.line - h.before.size() + b;
				if (src <= lastPrinted) {
					continue;
				}
				if (lastPrinted >= 0 && src > lastPrinted + 1) {
					lines << QStringLiteral("  ...");
				}
				m_locations.insert(int(lines.size()), Location { path, src, 0 });
				lines << QStringLiteral("  %1  %2").arg(src + 1, width - 1).arg(h.before.at(b));
				lastPrinted = src;
			}
			if (h.line > lastPrinted) {
				if (lastPrinted >= 0 && h.line > lastPrinted + 1 && h.before.isEmpty()) {
					lines << QStringLiteral("  ...");
				}
				m_locations.insert(int(lines.size()), Location { path, h.line, h.column });
				lines << QStringLiteral("  %1: %2").arg(h.line + 1, width - 1).arg(h.text);
				lastPrinted = h.line;
			}
			for (int a = 0; a < h.after.size(); ++a) {
				const int src = h.line + 1 + a;
				// The next hit may be on this line; let it print itself.
				if (i + 1 < fileHits.size() && fileHits.at(i + 1).line <= src) {
					break;
				}
				if (src <= lastPrinted) {
					continue;
				}
				m_locations.insert(int(lines.size()), Location { path, src, 0 });
				lines << QStringLiteral("  %1  %2").arg(src + 1, width - 1).arg(h.after.at(a));
				lastPrinted = src;
			}
		}
	}
	m_editor->setReadOnly(false);
	m_editor->setPlainText(lines.join(QLatin1Char('\n')));
	m_editor->setReadOnly(true);
	m_editor->setDecorations(lineMarks, {});
	const Settings s = current();
	m_editor->setFindHighlights(s.regex ? s.query : s.query, s.matchCase, s.regex);
	m_summary->setText(hits.isEmpty() ? tr("No results") : tr("%1 results in %2 files").arg(hits.size()).arg(order.size()));
}

bool SearchEditorTab::openLineAt(int blockNumber)
{
	// m_locations is keyed by the index in the line list, which equals the block number.
	const auto it = m_locations.constFind(blockNumber);
	if (it == m_locations.constEnd()) {
		return false;
	}
	emit openLocation(it->path, it->line, it->column);
	return true;
}

bool SearchEditorTab::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_editor->viewport() && event->type() == QEvent::MouseButtonDblClick) {
		if (openLineAt(m_editor->textCursor().blockNumber())) {
			return true;
		}
	}
	if (watched == m_editor && event->type() == QEvent::KeyPress) {
		auto *key = static_cast<QKeyEvent *>(event);
		if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter || key->key() == Qt::Key_F12) {
			if (openLineAt(m_editor->textCursor().blockNumber())) {
				return true;
			}
		}
	}
	return EditorTab::eventFilter(watched, event);
}

bool SearchEditorTab::save()
{
	return m_path.isEmpty() ? false : saveAs(m_path);
}

bool SearchEditorTab::saveAs(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	f.write(m_editor->toPlainText().toUtf8());
	m_path = path;
	emit titleChanged();
	return true;
}

bool SearchEditorTab::load(const QString &path)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return false;
	}
	m_path = path;
	Settings s;
	s.contextLines = 0;
	for (const QString &line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
		if (!line.startsWith(QLatin1Char('#'))) {
			break;
		}
		const QString key = line.section(QLatin1Char(':'), 0, 0).mid(2).trimmed();
		const QString value = line.section(QLatin1Char(':'), 1).trimmed();
		if (key == QLatin1String("Query")) {
			s.query = QString(value).replace(QLatin1String("\\n"), QLatin1String("\n"));
		} else if (key == QLatin1String("Flags")) {
			s.matchCase = value.contains(QLatin1String("CaseSensitive"));
			s.wholeWord = value.contains(QLatin1String("WordMatch"));
			s.regex = value.contains(QLatin1String("RegExp"));
		} else if (key == QLatin1String("Including")) {
			s.include = value;
		} else if (key == QLatin1String("Excluding")) {
			s.exclude = value;
		} else if (key == QLatin1String("ContextLines")) {
			s.contextLines = value.toInt();
		}
	}
	setSearch(s, true);
	emit titleChanged();
	return true;
}

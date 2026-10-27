#include "explorer/SearchPanel.h"
#include "ui/ImeText.h"

#include "core/FileSearch.h"
#include "core/Settings.h"
#include "core/Workspace.h"
#include "core/TextCodec.h"
#include "theme/ThemeManager.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QAction>
#include <QPointer>
#include "git/GitService.h"
#include <QFileInfo>
#include <QToolButton>
#include <QTreeWidget>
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

SearchPanel::SearchPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 8, 10, 8);
	layout->setSpacing(6);
	auto *titleRow = new QHBoxLayout;
	auto *title = new QLabel(tr("SEARCH"), this);
	title->setObjectName(QStringLiteral("PanelTitle"));
	auto *openEditor = new QToolButton(this);
	openEditor->setIcon(RYTE_THEME.icon(QStringLiteral("file-code")));
	openEditor->setToolTip(tr("Open in Editor"));
	openEditor->setAutoRaise(true);
	titleRow->addWidget(title, 1);
	titleRow->addWidget(openEditor);
	layout->addLayout(titleRow);
	connect(openEditor, &QToolButton::clicked, this, &SearchPanel::openSearchEditorRequested);

	auto *grid = new QHBoxLayout;
	grid->setSpacing(4);
	m_toggleReplace = new QToolButton(this);
	m_toggleReplace->setIcon(RYTE_THEME.icon(QStringLiteral("chevron-right")));
	m_toggleReplace->setToolTip(tr("Toggle Replace"));
	m_toggleReplace->setAutoRaise(true);
	m_toggleReplace->setCheckable(true);
	auto *fields = new QVBoxLayout;
	fields->setSpacing(4);
	auto *row = new QHBoxLayout;
	m_query = new QLineEdit(this);
	m_query->setPlaceholderText(tr("Search in files"));
	m_query->setClearButtonEnabled(true);
	m_case = toggle(QStringLiteral("Aa"), tr("Match Case"), this);
	m_word = toggle(QStringLiteral("ab"), tr("Match Whole Word"), this);
	m_regex = toggle(QStringLiteral(".*"), tr("Use Regular Expression"), this);
	row->addWidget(m_query, 1);
	row->addWidget(m_case);
	row->addWidget(m_word);
	row->addWidget(m_regex);
	fields->addLayout(row);
	m_replaceRow = new QWidget(this);
	auto *replaceRow = new QHBoxLayout(m_replaceRow);
	replaceRow->setContentsMargins(0, 0, 0, 0);
	m_replace = new QLineEdit(m_replaceRow);
	m_replace->setPlaceholderText(tr("Replace"));
	m_replaceAll = new QPushButton(tr("Replace All"), m_replaceRow);
	m_replaceAll->setToolTip(tr("Replace All (Ctrl+Alt+Enter)"));
	replaceRow->addWidget(m_replace, 1);
	replaceRow->addWidget(m_replaceAll);
	m_replaceRow->hide();
	fields->addWidget(m_replaceRow);
	grid->addWidget(m_toggleReplace, 0, Qt::AlignTop);
	grid->addLayout(fields, 1);
	layout->addLayout(grid);

	m_include = new QLineEdit(this);
	m_include->setPlaceholderText(tr("Files to include, e.g. *.cpp, *.h"));
	m_exclude = new QLineEdit(this);
	m_exclude->setPlaceholderText(tr("Files to exclude, e.g. build/*, *.min.js"));
	layout->addWidget(m_include);
	layout->addWidget(m_exclude);
	// Scope chips: search only some of the files.
	auto *chips = new QHBoxLayout;
	chips->setSpacing(4);
	m_scopeOpen = toggle(tr("Open files"), tr("Search only the files open in editors"), this);
	m_scopeChanged = toggle(tr("Changed files"), tr("Search only files with Git changes"), this);
	m_scopeFolder = toggle(tr("This folder"), tr("Search only the folder of the active file"), this);
	for (QToolButton *chip : { m_scopeOpen, m_scopeChanged, m_scopeFolder }) {
		chip->setObjectName(QStringLiteral("ScopeChip"));
		chips->addWidget(chip);
		connect(chip, &QToolButton::toggled, this, [this] { runSearch(); });
	}
	chips->addStretch(1);
	layout->addLayout(chips);

	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(m_summary);

	m_results = new QTreeWidget(this);
	m_results->setHeaderHidden(true);
	m_results->setIndentation(12);
	m_results->setUniformRowHeights(true);
	m_results->setContextMenuPolicy(Qt::CustomContextMenu);
	layout->addWidget(m_results, 1);

	auto *debounce = new QTimer(this);
	debounce->setSingleShot(true);
	m_case->setChecked(Settings::boolValue("search.caseSensitive"));
	m_regex->setChecked(Settings::boolValue("search.useRegex"));
	const auto typed = [debounce] {
		if (Settings::boolValue("search.searchOnType")) {
			debounce->setInterval(qMax(0, Settings::intValue("search.searchOnTypeDelay")));
			debounce->start();
		}
	};
	connect(m_query, &QLineEdit::textChanged, debounce, typed);
	connect(m_include, &QLineEdit::textChanged, debounce, typed);
	connect(m_exclude, &QLineEdit::textChanged, debounce, typed);
	for (QToolButton *b : { m_case, m_word, m_regex }) {
		connect(b, &QToolButton::toggled, this, &SearchPanel::runSearch);
	}
	connect(m_query, &QLineEdit::returnPressed, this, &SearchPanel::runSearch);
	connect(debounce, &QTimer::timeout, this, &SearchPanel::runSearch);
	connect(m_toggleReplace, &QToolButton::toggled, this, [this](bool on) {
		m_replaceRow->setVisible(on);
		m_toggleReplace->setIcon(RYTE_THEME.icon(on ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right")));
		if (on) {
			m_replace->setFocus();
		}
	});
	connect(m_replaceAll, &QPushButton::clicked, this, [this] { replace(m_resultFiles); });
	connect(m_replace, &QLineEdit::returnPressed, this, [this] { replace(m_resultFiles); });
	connect(&m_watcher, &QFutureWatcher<QList<SearchHit>>::finished, this, &SearchPanel::showResults);
	connect(m_results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		const QString path = item->data(0, Qt::UserRole).toString();
		if (!path.isEmpty() && item->parent()) {
			emit openLocation(path, item->data(0, Qt::UserRole + 1).toInt(), item->data(0, Qt::UserRole + 2).toInt());
		}
	});
	connect(m_results, &QTreeWidget::itemClicked, m_results, &QTreeWidget::itemActivated);
	connect(m_results, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		if (item && item->parent()) {
			editResultLine(item);
		}
	});
	connect(m_results, &QTreeWidget::customContextMenuRequested, this, &SearchPanel::showMenu);
}

void SearchPanel::searchInFolder(const QString &folder)
{
	const QString root = Workspace::folderFor(folder);
	QString rel = root.isEmpty() ? folder : QDir(root).relativeFilePath(folder);
	if (rel == QLatin1String(".")) {
		rel.clear();
	}
	m_include->setText(rel.isEmpty() ? QString() : QStringLiteral("./%1/**").arg(rel));
	focusSearch();
}

QString SearchPanel::includeText() const
{
	return m_include->text();
}

QString SearchPanel::excludeText() const
{
	return m_exclude->text();
}

QString SearchPanel::queryText() const
{
	return ImeText::liveText(m_query);
}

bool SearchPanel::matchCase() const
{
	return m_case->isChecked();
}

bool SearchPanel::wholeWord() const
{
	return m_word->isChecked();
}

bool SearchPanel::useRegex() const
{
	return m_regex->isChecked();
}

void SearchPanel::focusSearch()
{
	m_query->setFocus();
	m_query->selectAll();
}

void SearchPanel::focusReplace()
{
	m_toggleReplace->setChecked(true);
	m_replace->setFocus();
	m_replace->selectAll();
}

void SearchPanel::setQuery(const QString &text)
{
	m_query->setText(text);
	runSearch();
}

QRegularExpression SearchPanel::pattern() const
{
	const QString query = ImeText::liveText(m_query);
	bool caseSensitive = m_case->isChecked();
	if (!caseSensitive && Settings::boolValue("search.smartCase") && query != query.toLower()) {
		caseSensitive = true;
	}
	QString source = m_regex->isChecked() ? query : QRegularExpression::escape(query);
	if (m_word->isChecked()) {
		source = QStringLiteral("\\b(?:%1)\\b").arg(source);
	}
	return QRegularExpression(source, caseSensitive ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
}

QString SearchPanel::replacementFor(const QRegularExpressionMatch &match) const
{
	const QString replacement = m_replace->text();
	if (!m_regex->isChecked()) {
		return replacement;
	}
	// $0..$9 refer to the regular expression's groups, like VS Code; $$ is a dollar sign.
	QString out;
	for (int i = 0; i < replacement.size(); ++i) {
		const QChar c = replacement[i];
		if (c == QLatin1Char('$') && i + 1 < replacement.size()) {
			const QChar n = replacement[i + 1];
			if (n.isDigit()) {
				out += match.captured(n.digitValue());
				++i;
				continue;
			}
			if (n == QLatin1Char('$')) {
				out += QLatin1Char('$');
				++i;
				continue;
			}
		}
		out += c;
	}
	return out;
}

void SearchPanel::runSearch()
{
	const QString query = ImeText::liveText(m_query);
	m_results->clear();
	m_resultFiles.clear();
	if (query.isEmpty() || m_roots.isEmpty()) {
		m_summary->setText(m_roots.isEmpty() ? tr("Open a folder to search") : QString());
		return;
	}
	const QRegularExpression re = pattern();
	if (!re.isValid()) {
		m_summary->setText(tr("Invalid regular expression: %1").arg(re.errorString()));
		return;
	}
	m_summary->setText(tr("Searching…"));
	const QHash<QString, QString> openTexts = m_openTexts ? m_openTexts() : QHash<QString, QString>();
	FileSearch::Query q;
	q.roots = m_roots;
	q.pattern = re;
	q.include = m_include->text();
	q.exclude = m_exclude->text();
	q.openTexts = openTexts;
	FileSearch::prepare(q);
	m_watcher.setFuture(QtConcurrent::run(&FileSearch::search, q));
}

void SearchPanel::showResults()
{
	const QList<SearchHit> hits = m_watcher.result();
	m_results->clear();
	m_resultFiles.clear();
	const Theme &t = RYTE_THEME.theme();
	QHash<QString, QTreeWidgetItem *> files;
	for (const SearchHit &hit : hits) {
		if (!inScope(hit.path)) {
			continue;
		}
		QTreeWidgetItem *parent = files.value(hit.path);
		if (!parent) {
			parent = new QTreeWidgetItem(m_results);
			parent->setText(0, FileSearch::displayPath(hit.path));
			parent->setIcon(0, RYTE_THEME.icon(QStringLiteral("file-code")));
			parent->setData(0, Qt::UserRole, hit.path);
			files.insert(hit.path, parent);
			m_resultFiles << hit.path;
		}
		auto *item = new QTreeWidgetItem(parent);
		const QString text = hit.text.trimmed().left(240);
		item->setText(0, QStringLiteral("%1  %2").arg(hit.line + 1).arg(text));
		item->setForeground(0, t.color("textMuted"));
		item->setToolTip(0, hit.text);
		item->setData(0, Qt::UserRole, hit.path);
		item->setData(0, Qt::UserRole + 1, hit.line);
		item->setData(0, Qt::UserRole + 2, hit.column);
	}
	for (QTreeWidgetItem *parent : std::as_const(files)) {
		parent->setText(0, parent->text(0) + QStringLiteral("  (%1)").arg(parent->childCount()));
	}
	if (Settings::boolValue("search.collapseResults")) {
		m_results->collapseAll();
	} else {
		m_results->expandAll();
	}
	int shown = 0;
	for (QTreeWidgetItem *parent : std::as_const(files)) {
		shown += parent->childCount();
	}
	m_summary->setText(shown == 0 ? tr("No results") : tr("%1 results in %2 files").arg(shown).arg(files.size()));
}

void SearchPanel::replace(const QStringList &paths, int onlyLine, int onlyColumn)
{
	if (paths.isEmpty() || ImeText::liveText(m_query).isEmpty()) {
		return;
	}
	const QRegularExpression re = pattern();
	if (paths.size() > 1 && onlyLine < 0
		&& QMessageBox::question(this, tr("Replace All"),
			   tr("Replace all matches in %n file(s) with '%1'?", nullptr, int(paths.size())).arg(m_replace->text())) != QMessageBox::Yes) {
		return;
	}
	QHash<QString, QString> contents;
	const QHash<QString, QString> openTexts = m_openTexts ? m_openTexts() : QHash<QString, QString>();
	for (const QString &path : paths) {
		QString text = openTexts.value(path);
		if (!openTexts.contains(path)) {
			QFile f(path);
			if (!f.open(QIODevice::ReadOnly)) {
				continue;
			}
			const QByteArray data = f.readAll();
			text = TextCodec::decode(data, TextCodec::detect(data, true));
		}
		QStringList lines = text.split(QLatin1Char('\n'));
		bool changed = false;
		for (int i = 0; i < lines.size(); ++i) {
			if (onlyLine >= 0 && i != onlyLine) {
				continue;
			}
			QString &line = lines[i];
			QString out;
			int last = 0;
			auto matches = re.globalMatch(line);
			while (matches.hasNext()) {
				const QRegularExpressionMatch m = matches.next();
				if (m.capturedLength() == 0) {
					break;
				}
				if (onlyColumn >= 0 && m.capturedStart() != onlyColumn) {
					continue;
				}
				out += line.mid(last, m.capturedStart() - last) + replacementFor(m);
				last = int(m.capturedEnd());
			}
			if (last > 0) {
				out += line.mid(last);
				line = out;
				changed = true;
			}
		}
		if (changed) {
			contents.insert(path, lines.join(QLatin1Char('\n')));
		}
	}
	if (!contents.isEmpty()) {
		emit replaceRequested(contents);
	}
	QTimer::singleShot(150, this, &SearchPanel::runSearch);
}

void SearchPanel::showMenu(const QPoint &pos)
{
	QTreeWidgetItem *item = m_results->itemAt(pos);
	if (!item) {
		return;
	}
	const QString path = item->data(0, Qt::UserRole).toString();
	QMenu menu(this);
	if (item->parent()) {
		const int line = item->data(0, Qt::UserRole + 1).toInt();
		const int column = item->data(0, Qt::UserRole + 2).toInt();
		menu.addAction(tr("Replace"), this, [this, path, line, column] { replace({ path }, line, column); });
	} else {
		menu.addAction(tr("Replace All in File"), this, [this, path] { replace({ path }); });
	}
	menu.addAction(tr("Dismiss"), this, [item] { delete item; });
	menu.exec(m_results->viewport()->mapToGlobal(pos));
}

void SearchPanel::setRegex(bool on)
{
	m_regex->setChecked(on);
}

bool SearchPanel::inScope(const QString &path) const
{
	const QString clean = QDir::cleanPath(path);
	if (m_scopeOpen->isChecked() && m_openFiles) {
		bool open = false;
		for (const QString &f : m_openFiles()) {
			open = open || QDir::cleanPath(f) == clean;
		}
		if (!open) {
			return false;
		}
	}
	if (m_scopeChanged->isChecked()) {
		const GitService &git = GitService::instance();
		bool changed = false;
		for (const GitFileStatus &f : git.files()) {
			changed = changed || QDir::cleanPath(QDir(git.root()).filePath(f.path)) == clean;
		}
		if (!changed) {
			return false;
		}
	}
	if (m_scopeFolder->isChecked() && !m_activeFile.isEmpty()) {
		const QString folder = QFileInfo(m_activeFile).absolutePath();
		if (!clean.startsWith(QDir::cleanPath(folder) + QLatin1Char('/'))) {
			return false;
		}
	}
	return true;
}

// Double-click a result: the whole line becomes editable in place; Enter writes it back
// (into the open editor, or the file), Escape cancels.
void SearchPanel::editResultLine(QTreeWidgetItem *item)
{
	const QString path = item->data(0, Qt::UserRole).toString();
	const int line = item->data(0, Qt::UserRole + 1).toInt();
	const QHash<QString, QString> openTexts = m_openTexts ? m_openTexts() : QHash<QString, QString>();
	QString text = openTexts.value(QDir::cleanPath(path));
	if (!openTexts.contains(QDir::cleanPath(path))) {
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			return;
		}
		const QByteArray data = f.readAll();
		text = TextCodec::decode(data, TextCodec::detect(data, true));
	}
	text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
	const QStringList lines = text.split(QLatin1Char('\n'));
	if (line < 0 || line >= lines.size()) {
		return;
	}
	auto *edit = new QLineEdit(lines.at(line), m_results);
	edit->setFrame(false);
	m_results->setItemWidget(item, 0, edit);
	edit->setFocus();
	QPointer<QLineEdit> guard(edit);
	const auto finish = [this, guard, item, path, line, lines](bool save) {
		if (!guard || guard->property("ryteDone").toBool()) {
			return;
		}
		guard->setProperty("ryteDone", true);
		const QString changed = guard->text();
		m_results->removeItemWidget(item, 0);
		if (save && changed != lines.at(line)) {
			QStringList updated = lines;
			updated[line] = changed;
			emit replaceRequested({ { path, updated.join(QLatin1Char('\n')) } });
			item->setText(0, QStringLiteral("%1  %2").arg(line + 1).arg(changed.trimmed().left(240)));
		}
	};
	connect(edit, &QLineEdit::returnPressed, this, [finish] { finish(true); });
	connect(edit, &QLineEdit::editingFinished, this, [finish] { finish(false); });
	auto *escape = new QAction(edit);
	escape->setShortcut(Qt::Key_Escape);
	escape->setShortcutContext(Qt::WidgetShortcut);
	edit->addAction(escape);
	connect(escape, &QAction::triggered, this, [finish] { finish(false); });
}

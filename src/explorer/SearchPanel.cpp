#include "explorer/SearchPanel.h"

#include "theme/ThemeManager.h"

#include <QDir>
#include <QDirIterator>

#include "core/Settings.h"
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace {

struct SearchOptions {
	QStringList skipDirs;
	int maxResults = 5000;
	qint64 maxFileSize = 2 * 1024 * 1024;
	bool followSymlinks = true;
};

SearchOptions currentOptions()
{
	SearchOptions o;
	o.skipDirs = Settings::listValue("search.exclude") + Settings::listValue("files.exclude");
	o.maxResults = qMax(100, Settings::intValue("search.maxResults"));
	o.maxFileSize = qint64(qMax(16, Settings::intValue("search.maxFileSizeKB"))) * 1024;
	o.followSymlinks = Settings::boolValue("search.followSymlinks");
	return o;
}

QList<SearchHit> searchFiles(const QString &root, const QString &query, bool caseSensitive, bool regex, const QString &include, const SearchOptions &options)
{
	QList<SearchHit> hits;
	if (root.isEmpty() || query.isEmpty()) {
		return hits;
	}
	const QStringList &skipDirs = options.skipDirs;
	const int maxResults = options.maxResults;
	QRegularExpression re;
	if (regex) {
		re = QRegularExpression(query, caseSensitive ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
		if (!re.isValid()) {
			return hits;
		}
	}
	QStringList includeGlobs = include.split(QLatin1Char(','), Qt::SkipEmptyParts);
	for (QString &g : includeGlobs) {
		g = g.trimmed();
	}

	QDirIterator it(root, includeGlobs, QDir::Files | QDir::Hidden,
		options.followSymlinks ? QDirIterator::Subdirectories | QDirIterator::FollowSymlinks : QDirIterator::Subdirectories);
	while (it.hasNext() && hits.size() < maxResults) {
		const QString path = it.next();
		const QString rel = QDir(root).relativeFilePath(path);
		bool skip = false;
		for (const QString &part : rel.split(QLatin1Char('/'))) {
			if (skipDirs.contains(part)) {
				skip = true;
				break;
			}
		}
		if (skip || it.fileInfo().size() > options.maxFileSize) {
			continue;
		}
		QFile f(path);
		if (!f.open(QIODevice::ReadOnly)) {
			continue;
		}
		const QByteArray data = f.readAll();
		if (data.left(8000).contains('\0')) {
			continue; // binary
		}
		const QStringList lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
		for (int i = 0; i < lines.size(); ++i) {
			const QString &line = lines.at(i);
			int col = -1;
			if (regex) {
				const QRegularExpressionMatch m = re.match(line);
				col = m.hasMatch() ? m.capturedStart() : -1;
			} else {
				col = line.indexOf(query, 0, caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
			}
			if (col >= 0) {
				hits << SearchHit { path, i, col, line.trimmed().left(240) };
				if (hits.size() >= maxResults) {
					break;
				}
			}
		}
	}
	return hits;
}

} // namespace

SearchPanel::SearchPanel(QWidget *parent)
	: QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 8, 10, 8);
	layout->setSpacing(6);
	auto *title = new QLabel(tr("SEARCH"), this);
	title->setObjectName(QStringLiteral("PanelTitle"));
	layout->addWidget(title);

	auto *row = new QHBoxLayout;
	m_query = new QLineEdit(this);
	m_query->setPlaceholderText(tr("Search in files"));
	m_query->setClearButtonEnabled(true);
	m_case = new QToolButton(this);
	m_case->setText(QStringLiteral("Aa"));
	m_case->setCheckable(true);
	m_regex = new QToolButton(this);
	m_regex->setText(QStringLiteral(".*"));
	m_regex->setCheckable(true);
	row->addWidget(m_query, 1);
	row->addWidget(m_case);
	row->addWidget(m_regex);
	layout->addLayout(row);

	m_include = new QLineEdit(this);
	m_include->setPlaceholderText(tr("Files to include, e.g. *.cpp, *.h"));
	layout->addWidget(m_include);

	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(m_summary);

	m_results = new QTreeWidget(this);
	m_results->setHeaderHidden(true);
	m_results->setIndentation(12);
	m_results->setUniformRowHeights(true);
	layout->addWidget(m_results, 1);

	auto *debounce = new QTimer(this);
	debounce->setSingleShot(true);
	debounce->setInterval(qMax(0, Settings::intValue("search.searchOnTypeDelay")));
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
	connect(m_case, &QToolButton::toggled, this, &SearchPanel::runSearch);
	connect(m_regex, &QToolButton::toggled, this, &SearchPanel::runSearch);
	connect(m_query, &QLineEdit::returnPressed, this, &SearchPanel::runSearch);
	connect(debounce, &QTimer::timeout, this, &SearchPanel::runSearch);
	connect(&m_watcher, &QFutureWatcher<QList<SearchHit>>::finished, this, &SearchPanel::showResults);
	connect(m_results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		const QString path = item->data(0, Qt::UserRole).toString();
		if (!path.isEmpty()) {
			emit openLocation(path, item->data(0, Qt::UserRole + 1).toInt(), item->data(0, Qt::UserRole + 2).toInt());
		}
	});
	connect(m_results, &QTreeWidget::itemClicked, m_results, &QTreeWidget::itemActivated);
}

void SearchPanel::focusSearch()
{
	m_query->setFocus();
	m_query->selectAll();
}

void SearchPanel::runSearch()
{
	const QString query = m_query->text();
	m_results->clear();
	if (query.isEmpty() || m_root.isEmpty()) {
		m_summary->setText(m_root.isEmpty() ? tr("Open a folder to search") : QString());
		return;
	}
	m_summary->setText(tr("Searching…"));
	++m_generation;
	bool caseSensitive = m_case->isChecked();
	if (!caseSensitive && Settings::boolValue("search.smartCase") && query != query.toLower()) {
		caseSensitive = true;
	}
	m_watcher.setFuture(QtConcurrent::run(searchFiles, m_root, query, caseSensitive, m_regex->isChecked(), m_include->text(), currentOptions()));
}

void SearchPanel::showResults()
{
	const QList<SearchHit> hits = m_watcher.result();
	m_results->clear();
	const Theme &t = RYTE_THEME.theme();
	QHash<QString, QTreeWidgetItem *> files;
	for (const SearchHit &hit : hits) {
		QTreeWidgetItem *parent = files.value(hit.path);
		if (!parent) {
			parent = new QTreeWidgetItem(m_results);
			parent->setText(0, QDir(m_root).relativeFilePath(hit.path));
			parent->setIcon(0, RYTE_THEME.icon(QStringLiteral("file-code")));
			parent->setExpanded(true);
			files.insert(hit.path, parent);
		}
		auto *item = new QTreeWidgetItem(parent);
		item->setText(0, QStringLiteral("%1  %2").arg(hit.line + 1).arg(hit.text));
		item->setForeground(0, t.color("textMuted"));
		item->setToolTip(0, hit.text);
		item->setData(0, Qt::UserRole, hit.path);
		item->setData(0, Qt::UserRole + 1, hit.line);
		item->setData(0, Qt::UserRole + 2, hit.column);
	}
	if (Settings::boolValue("search.collapseResults")) {
		m_results->collapseAll();
	} else {
		m_results->expandAll();
	}
	m_summary->setText(hits.isEmpty() ? tr("No results") : tr("%1 results in %2 files").arg(hits.size()).arg(files.size()));
}

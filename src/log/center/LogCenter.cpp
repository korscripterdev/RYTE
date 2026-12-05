#include "log/center/LogCenter.h"

#include "core/Settings.h"
#include "log/LogBookmarks.h"
#include "log/LogEngine.h"
#include "log/LogStorage.h"
#include "log/center/LogDetailView.h"
#include "log/center/LogFilterBar.h"
#include "log/center/LogStatsView.h"
#include "log/center/LogTableModel.h"
#include "theme/ThemeManager.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QProgressBar>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace {

constexpr int kPollMs = 250;
constexpr int kPollBatch = 20000;

QToolButton *toolButton(QWidget *parent, const QString &icon, const QString &text, const QString &tip)
{
	auto *b = new QToolButton(parent);
	if (!icon.isEmpty()) b->setIcon(RYTE_THEME.icon(icon));
	b->setText(text);
	b->setToolTip(tip.isEmpty() ? text : tip);
	b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
	b->setAutoRaise(true);
	return b;
}

} // namespace

LogCenter::LogCenter(QWidget *parent)
	: EditorTab(parent)
	, m_source(std::make_shared<Log::LogSource>())
	, m_model(new LogTableModel(this))
	, m_poll(new QTimer(this))
	, m_fileRefresh(new QTimer(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 6, 8, 4);
	layout->setSpacing(6);
	buildToolbar();
	m_filters = new LogFilterBar(this);
	layout->addWidget(m_filters);

	m_table = new QTableView(this);
	m_table->setModel(m_model);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_table->setShowGrid(false);
	m_table->setWordWrap(false);
	m_table->setAlternatingRowColors(true);
	m_table->setContextMenuPolicy(Qt::ActionsContextMenu);
	m_table->verticalHeader()->hide();
	m_table->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed); // no per-row measuring: millions of rows scroll fast
	m_table->verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 6);
	QHeaderView *header = m_table->horizontalHeader();
	header->setStretchLastSection(false);
	header->setSectionResizeMode(LogTableModel::Message, QHeaderView::Stretch);
	header->resizeSection(LogTableModel::Time, fontMetrics().horizontalAdvance(QStringLiteral("2026-01-01 00:00:00.000")) + 16);
	header->resizeSection(LogTableModel::Level, 80);
	header->resizeSection(LogTableModel::Category, 110);
	header->resizeSection(LogTableModel::Module, 100);
	header->resizeSection(LogTableModel::Studio, 70);
	header->resizeSection(LogTableModel::Source, 200);
	m_table->setColumnHidden(LogTableModel::Source, !Settings::boolValue("logging.view.showSource"));

	m_stats = new LogStatsView(this);
	m_stats->hide();
	m_detail = new LogDetailView(this);
	auto *horizontal = new QSplitter(Qt::Horizontal, this);
	m_vertical = new QSplitter(Qt::Vertical, horizontal);
	m_vertical->addWidget(m_stats);
	m_vertical->addWidget(m_table);
	m_vertical->setStretchFactor(1, 1);
	horizontal->addWidget(m_detail);
	horizontal->setStretchFactor(0, 3);
	horizontal->setStretchFactor(1, 1);
	horizontal->setSizes({ 900, 380 });
	layout->addWidget(horizontal, 1);

	auto *statusRow = new QHBoxLayout;
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("Muted"));
	statusRow->addWidget(m_status, 1);
	m_progress = new QProgressBar(this);
	m_progress->setMaximumWidth(160);
	m_progress->setTextVisible(false);
	m_progress->hide();
	statusRow->addWidget(m_progress);
	layout->addLayout(statusRow);

	// Row actions (context menu and keys that only work inside the list).
	const auto rowAction = [this](const QString &text, const QKeySequence &key, auto fn) {
		auto *a = new QAction(text, m_table);
		a->setShortcut(key);
		a->setShortcutContext(Qt::WidgetShortcut);
		connect(a, &QAction::triggered, this, fn);
		m_table->addAction(a);
		return a;
	};
	rowAction(tr("Copy"), QKeySequence::Copy, [this] { copySelected(false); });
	rowAction(tr("Copy as JSON"), QKeySequence(), [this] { copySelected(true); });
	rowAction(tr("Bookmark"), QKeySequence(Qt::Key_F2), [this] { toggleBookmark(); });
	rowAction(tr("Open Source"), QKeySequence(Qt::Key_F4), [this] { openSelectedSource(); });
	rowAction(tr("Compare Private and General"), QKeySequence(), [this] {
		QString error;
		if (!compare(0, &error)) emit message(error, true);
	});
	auto *find = new QShortcut(QKeySequence::Find, this, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
	connect(find, &QShortcut::activated, m_filters, &LogFilterBar::focusSearch);

	connect(m_filters, &LogFilterBar::changed, this, &LogCenter::applyFilter);
	connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &LogCenter::selectionChanged);
	connect(m_table, &QTableView::doubleClicked, this, [this] { openSelectedSource(); });
	connect(m_detail, &LogDetailView::openSource, this, &LogCenter::openSource);
	connect(m_detail, &LogDetailView::selectEvent, this, [this](quint64 id) {
		if (!selectId(id)) emit message(tr("Event #%1 isn't in the list (filters, or it was in another session).").arg(id), true);
	});
	connect(m_stats, &LogStatsView::levelClicked, this, [this](Log::Level l) { m_filters->setLevels(1u << int(l)); });
	connect(m_stats, &LogStatsView::categoryClicked, this, [this](const QString &c) { m_filters->setCategories({ c }); });
	connect(m_stats, &LogStatsView::minuteClicked, this, [this](qint64 from, qint64 to) { m_filters->setTimeRange(from, to); });
	connect(&m_filterWatcher, &QFutureWatcher<std::vector<int>>::finished, this, &LogCenter::filterFinished);
	connect(&m_statsWatcher, &QFutureWatcher<Log::Statistics>::finished, this, [this] { m_stats->setStatistics(m_statsWatcher.result()); });
	connect(m_poll, &QTimer::timeout, this, &LogCenter::poll);
	connect(m_fileRefresh, &QTimer::timeout, this, [this] {
		// This session's files grow while it runs.
		if (m_loading || m_filtering || isLive() || m_source->isMemory()) return;
		const int before = m_source->count();
		if (m_source->refresh() <= 0) return;
		std::vector<int> matching;
		if (!m_model->showsAll()) {
			for (int r = before; r < m_source->count(); ++r) {
				Log::Event e;
				if (m_source->event(r, &e) && m_query.matches(e)) matching.push_back(r);
			}
		}
		m_model->appendRows(matching);
		updateStatus();
	});
	connect(Settings::notifier(), &Settings::Notifier::changed, this, [this](const QString &key) {
		if (key == QLatin1String("logging.view.showSource")) m_table->setColumnHidden(LogTableModel::Source, !Settings::boolValue("logging.view.showSource"));
		if (key == QLatin1String("logging.view.colorLevels")) m_model->setColorLevels(Settings::boolValue("logging.view.colorLevels"));
		if (key == QLatin1String("logging.privateLog")) m_privateButton->setEnabled(true);
	});
	m_model->setColorLevels(Settings::boolValue("logging.view.colorLevels"));
	m_cancel = std::make_shared<std::atomic<bool>>(false);
	m_bookmarks = Log::Bookmarks::load(Log::Engine::instance().root(), Log::Engine::instance().session());
	m_model->setBookmarks(m_bookmarks);
	m_source->setEvents({}); // live: events from the engine's memory, appended as they come
	m_model->setSource(m_source);
	fillSessions();
	m_poll->start(kPollMs);
	m_fileRefresh->start(1000);
	poll();
	updateStatus();
}

LogCenter::~LogCenter()
{
	m_cancel->store(true);
	m_filterWatcher.waitForFinished();
	m_statsWatcher.waitForFinished();
}

void LogCenter::buildToolbar()
{
	auto *bar = new QHBoxLayout;
	bar->setSpacing(4);
	m_pause = toolButton(this, QStringLiteral("pause"), tr("Pause"), tr("Pause or resume the live view"));
	m_pause->setCheckable(true);
	connect(m_pause, &QToolButton::toggled, this, &LogCenter::setPaused);
	bar->addWidget(m_pause);
	QToolButton *clear = toolButton(this, QStringLiteral("trash"), QString(), tr("Clear the live view (the log files keep everything)"));
	connect(clear, &QToolButton::clicked, this, &LogCenter::clearView);
	bar->addWidget(clear);

	m_sessions = new QComboBox(this);
	m_sessions->setMinimumContentsLength(28);
	m_sessions->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_sessions->setToolTip(tr("This session live, or an earlier session"));
	connect(m_sessions, &QComboBox::activated, this, [this] {
		QString error;
		if (!openSession(m_sessions->currentData().toString(), &error)) emit message(error, true);
	});
	bar->addWidget(m_sessions);

	m_general = toolButton(this, QStringLiteral("shield"), tr("General"), tr("The general log: user name, paths, addresses and project names masked"));
	m_privateButton = toolButton(this, QStringLiteral("lock"), tr("Private"), tr("The private log: everything, on this computer only"));
	for (QToolButton *b : { m_general, m_privateButton }) {
		b->setCheckable(true);
		bar->addWidget(b);
	}
	m_general->setChecked(true);
	connect(m_general, &QToolButton::clicked, this, [this] {
		QString error;
		showPrivate(false, &error);
	});
	connect(m_privateButton, &QToolButton::clicked, this, [this] {
		QString error;
		if (!showPrivate(true, &error) && !error.isEmpty()) emit message(error, true);
	});
	bar->addSpacing(8);
	m_statsButton = toolButton(this, QStringLiteral("grid"), tr("Statistics"), QString());
	m_statsButton->setCheckable(true);
	connect(m_statsButton, &QToolButton::toggled, this, &LogCenter::showStatistics);
	bar->addWidget(m_statsButton);
	QToolButton *exportButton = toolButton(this, QStringLiteral("download"), tr("Export…"), tr("Save the events the filters keep as a file to share"));
	connect(exportButton, &QToolButton::clicked, this, &LogCenter::exportInteractive);
	bar->addWidget(exportButton);
	bar->addStretch(1);
	QToolButton *folder = toolButton(this, QStringLiteral("folder-open"), QString(), tr("Open the logs folder"));
	connect(folder, &QToolButton::clicked, this, [this] { emit openPath(Log::Engine::instance().root()); });
	bar->addWidget(folder);
	QToolButton *more = toolButton(this, QStringLiteral("more"), QString(), tr("More"));
	more->setPopupMode(QToolButton::InstantPopup);
	buildMenu(more);
	bar->addWidget(more);
	static_cast<QVBoxLayout *>(layout())->addLayout(bar);
}

void LogCenter::reload()
{
	fillSessions();
	if (!isLive()) {
		QString error;
		openSession(m_session, &error);
	}
}

void LogCenter::fillSessions()
{
	const QSignalBlocker block(m_sessions);
	m_sessions->clear();
	m_sessions->addItem(RYTE_THEME.icon(QStringLiteral("live")), tr("This session (live)"), QStringLiteral("live"));
	m_sessions->addItem(RYTE_THEME.icon(QStringLiteral("file")), tr("This session (all files)"), QStringLiteral("current"));
	const QString current = Log::Engine::instance().session();
	const QLocale locale;
	for (const Log::LogStorage::SessionInfo &s : Log::LogStorage::sessions(Log::Engine::instance().root())) {
		if (s.id == current) continue;
		QString label = s.start.isValid() ? locale.toString(s.start, QLocale::ShortFormat) : s.id;
		if (s.unclean) label += QStringLiteral(" — ") + tr("ended without quitting");
		if (s.generalFiles.isEmpty() && s.privateFiles.isEmpty()) label += QStringLiteral(" — ") + tr("archived");
		m_sessions->addItem(RYTE_THEME.icon(s.unclean ? QStringLiteral("warning") : QStringLiteral("clock")), label, s.id);
	}
	const int i = m_sessions->findData(m_session);
	m_sessions->setCurrentIndex(i >= 0 ? i : 0);
}

QStringList LogCenter::sessionFiles(const QString &id, bool privateLog) const
{
	const QString want = id == QLatin1String("current") ? Log::Engine::instance().session() : id;
	for (const Log::LogStorage::SessionInfo &s : Log::LogStorage::sessions(Log::Engine::instance().root())) {
		if (s.id != want) continue;
		QStringList files;
		const QString archive = privateLog ? s.privateArchive : s.generalArchive;
		if (!archive.isEmpty()) files << archive;
		files << (privateLog ? s.privateFiles : s.generalFiles);
		return files;
	}
	return {};
}

void LogCenter::setBusy(const QString &text)
{
	m_progress->setVisible(!text.isEmpty());
	m_progress->setRange(0, 0);
	if (!text.isEmpty()) m_status->setText(text);
}

bool LogCenter::openSession(const QString &idIn, QString *error)
{
	const QString id = idIn.isEmpty() ? QStringLiteral("live") : idIn;
	if (id == QLatin1String("live")) {
		m_session = id;
		m_lastId = 0;
		m_source = std::make_shared<Log::LogSource>();
		m_source->setEvents({});
		m_model->setSource(m_source);
		m_bookmarks = Log::Bookmarks::load(Log::Engine::instance().root(), Log::Engine::instance().session());
		m_model->setBookmarks(m_bookmarks);
		m_other.reset();
		fillSessions();
		poll();
		applyFilter();
		return true;
	}
	const QStringList files = sessionFiles(id, m_private);
	if (files.isEmpty()) {
		if (error) {
			*error = m_private ? tr("Session %1 has no private log (it was off then).").arg(id) : tr("No log files for session %1.").arg(id);
		}
		return false;
	}
	m_session = id;
	const QString sessionId = id == QLatin1String("current") ? Log::Engine::instance().session() : id;
	m_bookmarks = Log::Bookmarks::load(Log::Engine::instance().root(), sessionId);
	m_model->setBookmarks(m_bookmarks);
	m_other.reset();
	fillSessions();
	loadFiles(files, sessionId);
	return true;
}

bool LogCenter::openLogFile(const QString &path, QString *error)
{
	if (!QFileInfo::exists(path)) {
		if (error) *error = tr("%1 doesn't exist.").arg(QDir::toNativeSeparators(path));
		return false;
	}
	m_session = QStringLiteral("file:") + path;
	m_other.reset();
	loadFiles({ path }, QFileInfo(path).fileName());
	return true;
}

void LogCenter::loadFiles(const QStringList &files, const QString &label)
{
	m_cancel->store(true);
	m_cancel = std::make_shared<std::atomic<bool>>(false);
	m_loading = true;
	m_lastFiles = files;
	setBusy(tr("Reading %1…").arg(label));
	auto source = std::make_shared<Log::LogSource>();
	auto *watcher = new QFutureWatcher<QString>(this);
	connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, source, files] {
		watcher->deleteLater();
		if (files != m_lastFiles) return; // another log was opened meanwhile
		m_loading = false;
		const QString error = watcher->result();
		if (!error.isEmpty() && source->count() == 0) emit message(error, true);
		m_source = source;
		m_model->setSource(m_source);
		updateKnown();
		applyFilter();
	});
	watcher->setFuture(QtConcurrent::run([source, files] {
		QString error;
		source->setFiles(files, &error);
		return error;
	}));
}

void LogCenter::poll()
{
	if (!isLive() || m_paused || m_filtering || m_loading) return;
	const QList<Log::Event> events = Log::Engine::instance().recent(m_private, m_lastId, kPollBatch);
	if (events.isEmpty()) return;
	m_lastId = events.last().id;
	QScrollBar *bar = m_table->verticalScrollBar();
	const bool atBottom = bar->value() >= bar->maximum() - 2;
	const int keep = qMax(1000, Settings::intValue("logging.memoryEvents"));
	const int before = m_source->count();
	const int drop = qBound(0, before + int(events.size()) - keep, before);
	if (drop) {
		m_source->removeFront(drop);
		m_model->dropFront(drop);
	}
	const int start = m_source->count();
	m_source->appendEvents(events.mid(qMax<qsizetype>(0, events.size() - keep)), 0);
	std::vector<int> matching;
	if (!m_model->showsAll()) {
		for (int r = start; r < m_source->count(); ++r) {
			Log::Event e;
			if (m_source->event(r, &e) && m_query.matches(e)) matching.push_back(r);
		}
	}
	m_model->appendRows(matching);
	if (atBottom && Settings::boolValue("logging.view.autoScroll")) m_table->scrollToBottom();
	updateKnown();
	updateStatus();
}

void LogCenter::setPaused(bool paused)
{
	m_paused = paused;
	if (m_pause->isChecked() != paused) {
		const QSignalBlocker block(m_pause);
		m_pause->setChecked(paused);
	}
	m_pause->setIcon(RYTE_THEME.icon(paused ? QStringLiteral("play") : QStringLiteral("pause")));
	m_pause->setText(paused ? tr("Resume") : tr("Pause"));
	if (!paused) poll();
	updateStatus();
}

void LogCenter::clearView()
{
	if (!isLive()) {
		QString error;
		openSession(QStringLiteral("live"), &error);
	}
	m_source->removeFront(m_source->count());
	m_model->setSource(m_source);
	m_detail->clear();
	updateStatus();
}

void LogCenter::search(const QString &text, bool regex, bool caseSensitive)
{
	m_filters->setSearch(text, regex, caseSensitive);
}

void LogCenter::setMinimumLevel(Log::Level level)
{
	m_filters->setMinimumLevel(level);
}

void LogCenter::setCategories(const QStringList &categories)
{
	m_filters->setCategories(categories);
}

void LogCenter::setTimeRange(qint64 fromMs, qint64 toMs)
{
	m_filters->setTimeRange(fromMs, toMs);
}

void LogCenter::resetFilters()
{
	m_filters->reset();
}

void LogCenter::applyFilter()
{
	Log::Query q = m_filters->query();
	if (!m_filters->error().isEmpty()) {
		m_status->setText(tr("Regular expression: %1").arg(m_filters->error()));
		return;
	}
	q.bookmarks = m_bookmarks;
	m_query = q;
	if (m_loading) return; // applied when the log is read
	if (m_filtering) {
		m_refilter = true;
		m_cancel->store(true);
		return;
	}
	if (q.isEmpty()) {
		m_model->setRows({}, true);
		updateStatus();
		refreshStatistics();
		return;
	}
	m_filtering = true;
	m_cancel = std::make_shared<std::atomic<bool>>(false);
	setBusy(tr("Filtering…"));
	auto source = m_source;
	auto cancel = m_cancel;
	m_filterWatcher.setFuture(QtConcurrent::run([source, q, cancel] { return Log::filter(*source, q, cancel.get()); }));
}

void LogCenter::filterFinished()
{
	m_filtering = false;
	m_progress->hide();
	if (m_refilter) {
		m_refilter = false;
		applyFilter();
		return;
	}
	const quint64 selected = selectedId();
	m_model->setRows(m_filterWatcher.result(), false);
	if (selected) selectId(selected);
	updateStatus();
	refreshStatistics();
	poll();
}

bool LogCenter::waitUntilIdle(int timeoutMs)
{
	QElapsedTimer t;
	t.start();
	const auto settle = [&] {
		while ((m_filtering || m_loading || m_filters->isPending()) && t.elapsed() < timeoutMs) {
			QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
		}
	};
	settle();
	if (isLive() && !m_paused) {
		// Everything written so far, in view (the engine keeps events in memory once written).
		Log::Engine::instance().flush(qMax(0, timeoutMs - int(t.elapsed())));
		poll();
		settle();
	}
	return !m_filtering && !m_loading;
}

void LogCenter::updateKnown()
{
	// Categories, studios and projects the filters can offer: what this log has, from a sample.
	QSet<QString> cats, studios, projects;
	const int n = m_source->count();
	const int step = qMax(1, n / 4000);
	for (int r = 0; r < n; r += step) {
		Log::Event e;
		if (!m_source->event(r, &e)) continue;
		cats.insert(e.category);
		if (!e.studio.isEmpty()) studios.insert(e.studio);
		if (!e.project.isEmpty()) projects.insert(e.project);
	}
	QStringList c(cats.begin(), cats.end()), s(studios.begin(), studios.end()), p(projects.begin(), projects.end());
	s.sort();
	p.sort();
	m_filters->setKnown(c, s, p);
}

void LogCenter::updateStatus()
{
	if (m_filtering || m_loading) return;
	const QLocale locale;
	QString text = m_model->showsAll() ? tr("%1 events").arg(locale.toString(m_source->count()))
									   : tr("%1 of %2 events").arg(locale.toString(m_model->rowCount()), locale.toString(m_source->count()));
	if (isLive()) {
		text += QStringLiteral(" · ") + (m_paused ? tr("paused") : tr("live"));
		const Log::EngineStats s = Log::Engine::instance().stats();
		if (s.dropped) text += QStringLiteral(" · ") + tr("%1 dropped under load").arg(locale.toString(qint64(s.dropped)));
		if (s.storage.stopped) text += QStringLiteral(" · ") + tr("disk full: files paused");
		else if (s.storage.fallback) text += QStringLiteral(" · ") + tr("writing to %1").arg(QDir::toNativeSeparators(s.storage.root));
	}
	text += QStringLiteral(" · ") + (m_private ? tr("private log") : tr("general log"));
	m_status->setText(text);
}

void LogCenter::selectionChanged()
{
	const QModelIndex current = m_table->currentIndex();
	Log::Event e;
	if (!current.isValid() || !m_model->eventAt(current.row(), &e)) {
		m_detail->clear();
		return;
	}
	m_detail->display(e, m_query.highlights(e.message));
	m_detail->setRelated(relatedTo(e));
	Log::Event other;
	const bool have = counterpart(e, &other);
	m_detail->setCounterpart(have ? &other : nullptr, !m_private);
}

QList<Log::Event> LogCenter::relatedTo(const Log::Event &e) const
{
	// Same trace, the event it follows, and events that follow it: looked for near it.
	QList<Log::Event> out;
	const int center = m_source->indexOfId(e.id);
	if (center < 0) return out;
	const int from = qMax(0, center - 2000), to = qMin(m_source->count(), center + 2000);
	for (int r = from; r < to && out.size() < 200; ++r) {
		Log::Event x;
		if (!m_source->event(r, &x) || x.id == e.id) continue;
		if ((!e.traceId.isEmpty() && x.traceId == e.traceId) || x.id == e.related || x.related == e.id) out << x;
	}
	return out;
}

bool LogCenter::counterpart(const Log::Event &e, Log::Event *out)
{
	if (isLive()) {
		if (!m_private && !Log::Engine::instance().config().storage.privateLog) return false;
		const QList<Log::Event> one = Log::Engine::instance().recent(!m_private, e.id - 1, 1);
		if (one.isEmpty() || one.first().id != e.id) return false;
		*out = one.first();
		return true;
	}
	if (m_session.startsWith(QLatin1String("file:"))) return false;
	if (!m_other || m_otherSession != m_session) {
		const QStringList files = sessionFiles(m_session, !m_private);
		if (files.isEmpty()) return false;
		m_other = std::make_shared<Log::LogSource>();
		m_other->setFiles(files, nullptr);
		m_otherSession = m_session;
	}
	const int row = m_other->indexOfId(e.id);
	return row >= 0 && m_other->event(row, out);
}

bool LogCenter::compare(quint64 id, QString *error)
{
	if (id && !selectId(id)) {
		if (error) *error = tr("Event #%1 isn't in the list.").arg(id);
		return false;
	}
	if (!selectedId()) {
		if (error) *error = tr("Select an event first.");
		return false;
	}
	Log::Event e, other;
	m_model->eventAt(m_table->currentIndex().row(), &e);
	if (!counterpart(e, &other)) {
		if (error) *error = tr("Event #%1 isn't in the other log (is the private log on?).").arg(e.id);
		return false;
	}
	m_detail->showCompare();
	return true;
}

int LogCenter::shownCount() const
{
	return m_model->rowCount();
}

int LogCenter::totalCount() const
{
	return m_source->count();
}

quint64 LogCenter::selectedId() const
{
	const QModelIndex i = m_table->currentIndex();
	return i.isValid() ? m_model->data(i, LogTableModel::EventIdRole).toULongLong() : 0;
}

bool LogCenter::selectId(quint64 id)
{
	const int row = m_model->rowOfId(id);
	if (row < 0) return false;
	const QModelIndex index = m_model->index(row, LogTableModel::Message);
	m_table->setCurrentIndex(index);
	m_table->scrollTo(index, QAbstractItemView::PositionAtCenter);
	return true;
}

void LogCenter::showStatistics(bool show)
{
	if (m_statsButton->isChecked() != show) {
		const QSignalBlocker block(m_statsButton);
		m_statsButton->setChecked(show);
	}
	m_stats->setVisible(show);
	if (show) {
		m_vertical->setSizes({ 230, qMax(200, m_vertical->height() - 230) });
		refreshStatistics();
	}
}

void LogCenter::refreshStatistics()
{
	if (!m_stats->isVisible()) return;
	m_statsWatcher.waitForFinished();
	m_stats->setBusy(true);
	auto source = m_source;
	auto rows = std::make_shared<std::vector<int>>(m_model->rows());
	const bool all = m_model->showsAll();
	auto cancel = m_cancel;
	m_statsWatcher.setFuture(QtConcurrent::run([source, rows, all, cancel] { return Log::statistics(*source, all ? nullptr : rows.get(), cancel.get()); }));
}

QString LogCenter::statisticsText()
{
	const std::vector<int> rows = m_model->rows();
	return LogStatsView::text(Log::statistics(*m_source, m_model->showsAll() ? nullptr : &rows, nullptr));
}

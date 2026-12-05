// The Log Center's actions beyond viewing: private log consent, bookmarks, copying, exporting,
// opening sources, crash reports, and the logs folder's upkeep.
#include "log/center/LogCenter.h"

#include "core/Settings.h"
#include "log/CrashHandler.h"
#include "log/LogBookmarks.h"
#include "log/LogDiagnostics.h"
#include "log/LogEngine.h"
#include "log/LogSetup.h"
#include "log/LogStorage.h"
#include "log/center/LogDetailView.h"
#include "log/center/LogFilterBar.h"
#include "log/center/LogTableModel.h"
#include "theme/ThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QTableView>
#include <QToolButton>
#include <QtConcurrent>

bool LogCenter::askPrivateConsent(QWidget *parent)
{
	QMessageBox box(QMessageBox::Question, tr("Private Full Log"),
		tr("Keep a private log with everything RYTE records?"), QMessageBox::NoButton, parent);
	box.setInformativeText(tr("It contains your user name, full file paths, project and workspace names, system details, connection details, "
							  "internal calls and full stack traces, and how sign-ins went (never passwords or keys: only their length and form).\n\n"
							  "It stays on this computer, readable only by your account; older parts are archived encrypted with a key in the "
							  "system keychain. Nothing is ever sent anywhere. You can turn it off again in Settings › Logging."));
	QPushButton *yes = box.addButton(tr("Keep a Private Log"), QMessageBox::AcceptRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(qobject_cast<QPushButton *>(box.button(QMessageBox::Cancel)));
	box.exec();
	if (box.clickedButton() != yes) return false;
	Log::Setup::setPrivateConsent(true);
	Settings::setValue(QStringLiteral("logging.privateLog"), true);
	return true;
}

bool LogCenter::showPrivate(bool privateLog, QString *error)
{
	const auto syncButtons = [this] {
		m_general->setChecked(!m_private);
		m_privateButton->setChecked(m_private);
	};
	if (privateLog && !Log::Setup::privateConsented()) {
		if (!askPrivateConsent(this)) {
			syncButtons();
			if (error) error->clear(); // the user said no: nothing to report
			return false;
		}
	}
	if (privateLog && !Settings::boolValue("logging.privateLog")) Settings::setValue(QStringLiteral("logging.privateLog"), true);
	m_private = privateLog;
	syncButtons();
	if (isLive()) {
		m_lastId = 0;
		m_source = std::make_shared<Log::LogSource>();
		m_source->setEvents({});
		m_model->setSource(m_source);
		poll();
		applyFilter();
		updateStatus();
		return true;
	}
	if (m_session.startsWith(QLatin1String("file:"))) return true;
	if (!openSession(m_session, error)) {
		m_private = !privateLog;
		syncButtons();
		return false;
	}
	return true;
}

void LogCenter::toggleBookmark()
{
	const QString session = isLive() || m_session == QLatin1String("current") ? Log::Engine::instance().session() : m_session;
	for (const QModelIndex &row : m_table->selectionModel()->selectedRows()) {
		const quint64 id = m_model->data(row, LogTableModel::EventIdRole).toULongLong();
		if (m_bookmarks.contains(id)) {
			m_bookmarks.remove(id);
		} else {
			m_bookmarks.insert(id);
		}
	}
	Log::Bookmarks::save(Log::Engine::instance().root(), session, m_bookmarks);
	m_model->setBookmarks(m_bookmarks);
	m_query.bookmarks = m_bookmarks;
}

void LogCenter::copySelected(bool json)
{
	QModelIndexList rows = m_table->selectionModel()->selectedRows();
	std::sort(rows.begin(), rows.end(), [](const QModelIndex &a, const QModelIndex &b) { return a.row() < b.row(); });
	QString text;
	for (const QModelIndex &row : std::as_const(rows).mid(0, 10000)) {
		Log::Event e;
		if (!m_model->eventAt(row.row(), &e)) continue;
		text += json ? QString::fromUtf8(e.toJsonLine()) : Log::Export::detailText(e) + QLatin1Char('\n');
	}
	QApplication::clipboard()->setText(text);
}

void LogCenter::openSelectedSource()
{
	Log::Event e;
	if (!m_model->eventAt(m_table->currentIndex().row(), &e) || e.file.isEmpty()) return;
	emit openSource(e.file, e.line);
}

Log::Export::Result LogCenter::exportTo(const QString &path, Log::Export::Format format)
{
	const std::vector<int> rows = m_model->rows();
	const QString title = tr("RYTE log — %1").arg(isLive() || m_session == QLatin1String("current") ? Log::Engine::instance().session() : m_session);
	return Log::Export::write(*m_source, m_model->showsAll() ? nullptr : &rows, format, path, title);
}

void LogCenter::exportInteractive()
{
	if (m_private) {
		const auto answer = QMessageBox::warning(this, tr("Export the Private Log"),
			tr("The private log has your user name, paths, project names and more. Export it anyway? (The general log is safer to share.)"),
			QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
		if (answer != QMessageBox::Yes) return;
	}
	const QStringList filters { tr("Text (*.txt)"), tr("Log file (*.log)"), tr("JSON Lines (*.jsonl)"), tr("JSON (*.json)"), tr("CSV (*.csv)"), tr("Web page (*.html)"),
		tr("ZIP archive with a diagnostics report (*.zip)") };
	QString selected = filters.first();
	const QString dir = Log::LogStorage::sub(Log::Engine::instance().root(), QStringLiteral("exports"));
	QDir().mkpath(dir);
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Log"), dir + QStringLiteral("/ryte-log.txt"), filters.join(QStringLiteral(";;")), &selected);
	if (path.isEmpty()) return;
	const auto format = Log::Export::Format(qMax(0, int(filters.indexOf(selected))));
	setBusy(tr("Exporting…"));
	auto source = m_source;
	auto rows = std::make_shared<std::vector<int>>(m_model->rows());
	const bool all = m_model->showsAll();
	const QString title = tr("RYTE log — %1").arg(isLive() ? Log::Engine::instance().session() : m_session);
	auto *watcher = new QFutureWatcher<Log::Export::Result>(this);
	connect(watcher, &QFutureWatcher<Log::Export::Result>::finished, this, [this, watcher, path] {
		watcher->deleteLater();
		m_progress->hide();
		updateStatus();
		const Log::Export::Result r = watcher->result();
		if (r.ok) {
			emit message(tr("Exported %n events to %1", nullptr, r.events).arg(QDir::toNativeSeparators(path)), false);
		} else {
			emit message(tr("Couldn't export: %1").arg(r.error), true);
		}
	});
	watcher->setFuture(QtConcurrent::run([source, rows, all, format, path, title] { return Log::Export::write(*source, all ? nullptr : rows.get(), format, path, title); }));
}

void LogCenter::buildMenu(QToolButton *more)
{
	auto *menu = new QMenu(more);
	const auto add = [&](const QString &icon, const QString &text, auto fn) {
		QAction *a = menu->addAction(icon.isEmpty() ? QIcon() : RYTE_THEME.icon(icon), text);
		connect(a, &QAction::triggered, this, fn);
		return a;
	};
	add(QStringLiteral("file"), tr("Open Log File…"), [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("Open Log File"), Log::Engine::instance().root(), tr("RYTE logs (*.jsonl *.zip)"));
		QString error;
		if (!path.isEmpty() && !openLogFile(path, &error)) emit message(error, true);
	});
	add(QStringLiteral("file-code"), tr("Open Current Log in the Editor"), [this] {
		emit openPath(Log::LogStorage::sub(Log::Engine::instance().root(), m_private ? QStringLiteral("full/private/latest.log") : QStringLiteral("full/general/latest.log")));
	});
	add(QStringLiteral("bug"), tr("Crash Reports…"), [this] { showCrashReports(); });
	add(QStringLiteral("zap"), tr("Write Diagnostics Report"), [this] { writeDiagnostics(); });
	menu->addSeparator();
	add(QStringLiteral("save"), tr("Write Waiting Events Now"), [this] {
		Log::Engine::instance().flush();
		emit message(tr("The log files are up to date."), false);
	});
	add(QStringLiteral("refresh"), tr("Start a New Log File"), [this] {
		QString error;
		if (Log::Engine::instance().rotate(&error)) {
			emit message(tr("A new log file was started."), false);
		} else {
			emit message(error.isEmpty() ? tr("Log files are off.") : error, true);
		}
		fillSessions();
	});
	add(QStringLiteral("package"), tr("Compress Finished Logs"), [this] {
		QString error;
		const int n = Log::Engine::instance().compress(&error);
		emit message(error.isEmpty() ? tr("%n log files compressed.", nullptr, n) : error, !error.isEmpty());
		fillSessions();
	});
	add(QStringLiteral("trash"), tr("Clean Up Old Logs…"), [this] {
		const auto answer = QMessageBox::question(this, tr("Clean Up Logs"),
			tr("Remove every finished session's logs, or only those past the retention period and size limit?"), QMessageBox::YesAll | QMessageBox::Yes | QMessageBox::Cancel,
			QMessageBox::Yes);
		if (answer == QMessageBox::Cancel) return;
		QString error;
		const int n = Log::Engine::instance().clean(answer == QMessageBox::YesAll, &error);
		emit message(tr("%n log files removed.", nullptr, n), false);
		fillSessions();
	});
	add(QStringLiteral("check"), tr("Check and Repair Logs"), [this] { repairLogs(); });
	menu->addSeparator();
	add(QStringLiteral("settings"), tr("Logging Settings"), [this] { emit openPath(QStringLiteral("settings:logging.")); });
	more->setMenu(menu);
}

void LogCenter::showCrashReports()
{
	const QList<Log::CrashHandler::Report> reports = Log::CrashHandler::reports(Log::Engine::instance().root());
	if (reports.isEmpty()) {
		emit message(tr("No crash reports. RYTE hasn't crashed or been stopped without quitting."), false);
		return;
	}
	QMenu menu(this);
	for (const Log::CrashHandler::Report &r : reports.mid(0, 30)) {
		const QString kind = r.kind == QLatin1String("crash") ? tr("Crash") : tr("Ended without quitting");
		QAction *a = menu.addAction(RYTE_THEME.icon(r.kind == QLatin1String("crash") ? QStringLiteral("bug") : QStringLiteral("warning")),
			QStringLiteral("%1 — %2%3").arg(QLocale().toString(r.time, QLocale::ShortFormat), kind, r.summary.isEmpty() ? QString() : QStringLiteral(": ") + r.summary.left(80)));
		connect(a, &QAction::triggered, this, [this, r] { emit openPath(r.path); });
	}
	menu.exec(QCursor::pos());
}

void LogCenter::repairLogs()
{
	int files = 0, fixed = 0, dropped = 0;
	QDirIterator it(Log::LogStorage::sub(Log::Engine::instance().root(), QStringLiteral("full")), { QStringLiteral("*.jsonl") }, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString path = it.next();
		if (QFileInfo(path).fileName() == QLatin1String("latest.jsonl")) continue; // being written
		++files;
		int good = 0, bad = 0;
		QString error;
		if (Log::LogStorage::repair(path, &good, &bad, &error) && bad > 0) {
			++fixed;
			dropped += bad;
		}
	}
	const QStringList changed = Log::LogStorage::verify(Log::Engine::instance().root());
	QString text = tr("%n log files checked.", nullptr, files);
	if (fixed) text += QLatin1Char(' ') + tr("%n damaged lines moved to .bad files.", nullptr, dropped);
	if (!changed.isEmpty()) text += QLatin1Char(' ') + tr("Changed since written: %1").arg(changed.join(QStringLiteral(", ")));
	emit message(text, fixed || !changed.isEmpty());
}

void LogCenter::writeDiagnostics()
{
	QString error;
	const QString path = Log::Diagnostics::writeReport(&error);
	if (path.isEmpty()) {
		emit message(tr("Couldn't write the report: %1").arg(error), true);
		return;
	}
	emit openPath(path);
}

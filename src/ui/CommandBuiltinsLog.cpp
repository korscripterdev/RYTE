// COMMAND.LOG.*: the Log Center, its filters and the log files. They drive the same functions as
// the Log Center's toolbar and menus (docs/LOGGING.md lists them with examples).
#include "ui/CommandSystem.h"
#include "ui/CommandSystemGui.h"
#include "ui/MainWindow.h"

#include "core/Settings.h"
#include "log/CrashHandler.h"
#include "log/LogCategories.h"
#include "log/LogDiagnostics.h"
#include "log/LogEngine.h"
#include "log/LogExport.h"
#include "log/LogSetup.h"
#include "log/LogStorage.h"
#include "log/center/LogCenter.h"
#include "ui/FileActions.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QTimer>

#include <algorithm>

namespace {

QStringList levelChoices()
{
	QStringList names = Log::levelNames();
	for (QString &n : names) n = n.toUpper();
	return names;
}

QString sizeText(qint64 bytes)
{
	return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

// The newest finished session with an archive of the log being shown, or "".
QString newestArchive(bool privateLog)
{
	QList<Log::LogStorage::SessionInfo> sessions = Log::LogStorage::sessions(Log::Engine::instance().root());
	std::sort(sessions.begin(), sessions.end(), [](const auto &a, const auto &b) { return a.start > b.start; });
	for (const Log::LogStorage::SessionInfo &s : std::as_const(sessions)) {
		const QString zip = privateLog ? s.privateArchive : s.generalArchive;
		if (!zip.isEmpty()) return zip;
	}
	return QString();
}

} // namespace

void CommandSystem::addLogBuiltins()
{
	// The Log Center, opened when a command needs it.
	const auto center = [this] { return m_window->openLogCenter(true); };
	const auto settled = [center] {
		LogCenter *c = center();
		c->waitUntilIdle(30000);
		return c;
	};

	m_builtins << Builtin { QStringLiteral("LOG.OPEN"), QT_TR_NOOP("Open the Log Center with this session's live log"), {}, { QStringLiteral("COMMAND.LOG.OPEN") }, false,
		QString(), [center](const CommandLine::Call &) {
			LogCenter *c = center();
			QString error;
			if (!c->isLive() && !c->openSession(QStringLiteral("live"), &error)) return Result { false, error };
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.CLOSE"), QT_TR_NOOP("Close the Log Center (logging goes on)"), {}, { QStringLiteral("COMMAND.LOG.CLOSE") }, false, QString(),
		[this](const CommandLine::Call &) {
			if (LogCenter *c = m_window->logCenter()) m_window->closeTab(c);
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.PAUSE"), QT_TR_NOOP("Pause the live view (events are still recorded)"), {}, { QStringLiteral("COMMAND.LOG.PAUSE") }, false,
		QT_TR_NOOP("COMMAND.LOG.RESUME"), [center](const CommandLine::Call &) {
			center()->setPaused(true);
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.RESUME"), QT_TR_NOOP("Resume the live view, catching up on what came in"), {}, { QStringLiteral("COMMAND.LOG.RESUME") }, false,
		QString(), [center](const CommandLine::Call &) {
			center()->setPaused(false);
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.CLEAR"), QT_TR_NOOP("Empty the live view (the log files keep everything)"), {}, { QStringLiteral("COMMAND.LOG.CLEAR") }, false,
		QString(), [center](const CommandLine::Call &) {
			center()->clearView();
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.SEARCH"), QT_TR_NOOP("Search the log shown: text, or a regular expression"),
		{ { QStringLiteral("text"), QStringLiteral("text"), false }, { QStringLiteral("regex"), QStringLiteral("bool"), false, QStringLiteral("false") },
			{ QStringLiteral("case"), QStringLiteral("bool"), false, QStringLiteral("false") } },
		{ QStringLiteral("COMMAND.LOG.SEARCH \"timed out\""), QStringLiteral("COMMAND.LOG.SEARCH \"HTTP [45]\\d\\d\" regex=true"), QStringLiteral("COMMAND.LOG.SEARCH") }, false,
		QString(), [settled, center](const CommandLine::Call &c) {
			// Words left unquoted belong to the search text too.
			QStringList words { c.args.value(0) };
			words += c.args.mid(3);
			const QString text = words.join(QLatin1Char(' ')).trimmed();
			const bool regex = CommandGui::truthy(c.args.value(1));
			center()->search(text, regex, CommandGui::truthy(c.args.value(2)));
			if (regex && !text.isEmpty()) {
				Log::Query q;
				q.text = text;
				q.regex = true;
				const QString error = q.compile();
				if (!error.isEmpty()) return Result { false, error };
			}
			LogCenter *lc = settled();
			return Result { true, tr("%1 of %2 events").arg(lc->shownCount()).arg(lc->totalCount()) };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.FILTER"), QT_TR_NOOP("Filter the log shown by level, categories and time; RESET shows everything"),
		{ { QStringLiteral("level"), QStringLiteral("choice"), false, QString(), levelChoices() + QStringList { QStringLiteral("RESET") } },
			{ QStringLiteral("category"), QStringLiteral("text"), false }, { QStringLiteral("minutes"), QStringLiteral("number"), false } },
		{ QStringLiteral("COMMAND.LOG.FILTER WARNING"), QStringLiteral("COMMAND.LOG.FILTER level=ERROR category=Build,Network minutes=30"),
			QStringLiteral("COMMAND.LOG.FILTER RESET") },
		false, QString(), [center, settled](const CommandLine::Call &c) {
			LogCenter *lc = center();
			const QString level = c.args.value(0);
			if (level == QLatin1String("RESET")) {
				lc->resetFilters();
			} else {
				if (!level.isEmpty()) {
					Log::Level l;
					Log::levelFromName(level, &l);
					lc->setMinimumLevel(l);
				}
				const QString cats = c.args.value(1).trimmed();
				if (!cats.isEmpty()) {
					lc->setCategories(cats.compare(QLatin1String("all"), Qt::CaseInsensitive) == 0 ? QStringList()
																									: cats.split(QLatin1Char(','), Qt::SkipEmptyParts));
				}
				const double minutes = c.args.value(2).toDouble();
				if (minutes > 0) lc->setTimeRange(QDateTime::currentMSecsSinceEpoch() - qint64(minutes * 60000), 0);
			}
			lc = settled();
			return Result { true, tr("%1 of %2 events").arg(lc->shownCount()).arg(lc->totalCount()) };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.LEVEL"), QT_TR_NOOP("Show events from a level up, or with FILES, record from that level up"),
		{ { QStringLiteral("level"), QStringLiteral("choice"), false, QString(), levelChoices() },
			{ QStringLiteral("target"), QStringLiteral("choice"), false, QStringLiteral("VIEW"), { QStringLiteral("VIEW"), QStringLiteral("FILES") } } },
		{ QStringLiteral("COMMAND.LOG.LEVEL WARNING"), QStringLiteral("COMMAND.LOG.LEVEL DEBUG FILES"), QStringLiteral("COMMAND.LOG.LEVEL") }, true,
		QT_TR_NOOP("COMMAND.LOG.LEVEL with the level it showed before"), [center](const CommandLine::Call &c) {
			const QString current = Settings::stringValue("logging.level");
			if (c.args.value(0).isEmpty()) {
				return Result { true, tr("Recorded from %1 up").arg(current.toUpper()) };
			}
			Log::Level l;
			Log::levelFromName(c.args.value(0), &l);
			if (c.args.value(1) == QLatin1String("FILES")) {
				Settings::setValue(QStringLiteral("logging.level"), QString::fromLatin1(Log::levelName(l)).toLower());
				return Result { true, tr("Recorded from %1 up (was %2)").arg(QString::fromLatin1(Log::levelName(l)), current.toUpper()) };
			}
			center()->setMinimumLevel(l);
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.CATEGORY"), QT_TR_NOOP("List categories, show only some, or mute and unmute one in the files"),
		{ { QStringLiteral("category"), QStringLiteral("text"), false },
			{ QStringLiteral("action"), QStringLiteral("choice"), false, QStringLiteral("ONLY"), { QStringLiteral("ONLY"), QStringLiteral("MUTE"), QStringLiteral("UNMUTE") } } },
		{ QStringLiteral("COMMAND.LOG.CATEGORY"), QStringLiteral("COMMAND.LOG.CATEGORY Build,Compiler"), QStringLiteral("COMMAND.LOG.CATEGORY Input MUTE"),
			QStringLiteral("COMMAND.LOG.CATEGORY ALL") },
		true, QT_TR_NOOP("COMMAND.LOG.CATEGORY with UNMUTE or MUTE"), [center](const CommandLine::Call &c) {
			const QString name = c.args.value(0).trimmed();
			QStringList muted = Settings::listValue("logging.disabledCategories");
			if (name.isEmpty()) {
				QStringList lines;
				for (const Log::Categories::Category &cat : Log::Categories::all()) {
					lines << QStringLiteral("%1%2 — %3").arg(cat.name, muted.contains(cat.name) ? QStringLiteral(" (") + tr("muted") + QLatin1Char(')') : QString(),
						cat.owner.isEmpty() ? QCoreApplication::translate("Log", cat.description.toUtf8().constData()) : cat.description);
				}
				return Result { true, lines.join(QLatin1Char('\n')) };
			}
			const QString action = c.args.value(1);
			if (action == QLatin1String("ONLY")) {
				center()->setCategories(name.compare(QLatin1String("all"), Qt::CaseInsensitive) == 0 ? QStringList() : name.split(QLatin1Char(','), Qt::SkipEmptyParts));
				return Result {};
			}
			const QStringList known = Log::categories();
			for (const QString &n : name.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
				const QString cat = n.trimmed();
				if (!known.contains(cat)) return Result { false, tr("No category %1 (COMMAND.LOG.CATEGORY lists them)").arg(cat) };
				if (action == QLatin1String("MUTE")) {
					if (!muted.contains(cat)) muted << cat;
				} else {
					muted.removeAll(cat);
				}
			}
			Settings::setValue(QStringLiteral("logging.disabledCategories"), muted);
			return Result { true, muted.isEmpty() ? tr("No category is muted") : tr("Muted: %1").arg(muted.join(QStringLiteral(", "))) };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.PRIVATE.OPEN"), QT_TR_NOOP("Show the private full log (asks for consent the first time)"), {},
		{ QStringLiteral("COMMAND.LOG.PRIVATE.OPEN") }, false, QT_TR_NOOP("COMMAND.LOG.GENERAL.OPEN"), [this, center](const CommandLine::Call &) {
			const auto show = [center](QString *error) { return center()->showPrivate(true, error); };
			if (Log::Setup::privateConsented()) {
				QString error;
				if (!show(&error)) return Result { false, error };
				return Result {};
			}
			// The consent question comes after the command returns, so a macro or the console isn't held by it.
			QTimer::singleShot(0, this, [this, show] {
				QString error;
				if (show(&error)) {
					emit output(tr("Showing the private log."), false);
				} else {
					emit output(error.isEmpty() ? tr("The private log stays off.") : error, !error.isEmpty());
				}
			});
			return Result { true, tr("Asking for consent to the private log…") };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.GENERAL.OPEN"), QT_TR_NOOP("Show the general (de-identified) log"), {}, { QStringLiteral("COMMAND.LOG.GENERAL.OPEN") },
		false, QString(), [center](const CommandLine::Call &) {
			QString error;
			if (!center()->showPrivate(false, &error)) return Result { false, error };
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.COMPARE"), QT_TR_NOOP("Compare an event in the private and general logs (by default the selected one)"),
		{ { QStringLiteral("id"), QStringLiteral("number"), false } }, { QStringLiteral("COMMAND.LOG.COMPARE"), QStringLiteral("COMMAND.LOG.COMPARE 1024") }, false, QString(),
		[settled](const CommandLine::Call &c) {
			QString error;
			if (!settled()->compare(c.args.value(0).toULongLong(), &error)) return Result { false, error };
			return Result {};
		} };

	// Files.
	m_builtins << Builtin { QStringLiteral("LOG.FILE.OPEN"), QT_TR_NOOP("Open a log file (.jsonl or archive) in the Log Center, or with no path the current log in an editor"),
		{ { QStringLiteral("path"), QStringLiteral("path"), false } }, { QStringLiteral("COMMAND.LOG.FILE.OPEN"), QStringLiteral("COMMAND.LOG.FILE.OPEN \"C:/logs/session.jsonl\"") },
		false, QString(), [this, center](const CommandLine::Call &c) {
			const QString path = c.args.value(0);
			if (path.isEmpty()) {
				LogCenter *lc = m_window->logCenter();
				const bool priv = lc && lc->isPrivate();
				const QString file = Log::LogStorage::sub(Log::Engine::instance().root(), priv ? QStringLiteral("full/private/latest.log") : QStringLiteral("full/general/latest.log"));
				Log::Engine::instance().flush();
				if (!QFileInfo::exists(file)) return Result { false, tr("No log file yet: %1").arg(QDir::toNativeSeparators(file)) };
				m_window->openFile(file);
				return Result { true, QDir::toNativeSeparators(file) };
			}
			QString error;
			if (!center()->openLogFile(path, &error)) return Result { false, error };
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.FILE.LOCATION"), QT_TR_NOOP("Show the logs folder in the file manager"), {}, { QStringLiteral("COMMAND.LOG.FILE.LOCATION") },
		false, QString(), [](const CommandLine::Call &) {
			const QString root = Log::Engine::instance().root();
			QDir().mkpath(root);
			FileActions::reveal(Log::LogStorage::sub(root, QStringLiteral("full")));
			return Result { true, QDir::toNativeSeparators(root) };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.FILE.FLUSH"), QT_TR_NOOP("Write every waiting event to the log files now"), {}, { QStringLiteral("COMMAND.LOG.FILE.FLUSH") },
		false, QString(), [](const CommandLine::Call &) {
			Log::Engine::instance().flush();
			return Result { true, tr("The log files are up to date.") };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.FILE.ROTATE"), QT_TR_NOOP("Start a new log file (the current one moves to sessions/)"), {},
		{ QStringLiteral("COMMAND.LOG.FILE.ROTATE") }, true, QString(), [](const CommandLine::Call &) {
			QString error;
			if (!Log::Engine::instance().rotate(&error)) return Result { false, error.isEmpty() ? tr("Log files are off.") : error };
			return Result { true, tr("A new log file was started.") };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.FILE.COMPRESS"), QT_TR_NOOP("Compress finished sessions' logs into archives/ (private ones encrypted)"), {},
		{ QStringLiteral("COMMAND.LOG.FILE.COMPRESS") }, true, QString(), [](const CommandLine::Call &) {
			QString error;
			const int n = Log::Engine::instance().compress(&error);
			if (!error.isEmpty()) return Result { false, error };
			return Result { true, tr("%n log files compressed.", nullptr, n) };
		} };

	// Sessions, archives and crashes.
	m_builtins << Builtin { QStringLiteral("LOG.SESSION.LIST"), QT_TR_NOOP("List the sessions with logs, newest first"), {}, { QStringLiteral("COMMAND.LOG.SESSION.LIST") },
		false, QString(), [](const CommandLine::Call &) {
			QList<Log::LogStorage::SessionInfo> sessions = Log::LogStorage::sessions(Log::Engine::instance().root());
			std::sort(sessions.begin(), sessions.end(), [](const auto &a, const auto &b) { return a.start > b.start; });
			QStringList lines;
			for (const Log::LogStorage::SessionInfo &s : std::as_const(sessions)) {
				QStringList flags;
				if (s.current) flags << tr("this session");
				if (s.unclean) flags << tr("ended without quitting");
				if (!s.generalArchive.isEmpty() || !s.privateArchive.isEmpty()) flags << tr("archived");
				if (!s.privateFiles.isEmpty() || !s.privateArchive.isEmpty()) flags << tr("private log");
				lines << QStringLiteral("%1  %2  %3%4").arg(s.id, QLocale().toString(s.start, QLocale::ShortFormat), sizeText(s.bytes),
							 flags.isEmpty() ? QString() : QStringLiteral("  (") + flags.join(QStringLiteral(", ")) + QLatin1Char(')'));
			}
			return Result { true, lines.isEmpty() ? tr("No logs yet") : lines.join(QLatin1Char('\n')) };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.SESSION.OPEN"), QT_TR_NOOP("Open a session's log: an id from LOG.SESSION.LIST, LIVE, CURRENT or PREVIOUS"),
		{ { QStringLiteral("session"), QStringLiteral("text"), false, QStringLiteral("PREVIOUS") } },
		{ QStringLiteral("COMMAND.LOG.SESSION.OPEN PREVIOUS"), QStringLiteral("COMMAND.LOG.SESSION.OPEN LIVE") }, false, QString(), [center](const CommandLine::Call &c) {
			QString id = c.args.value(0);
			if (id.compare(QLatin1String("live"), Qt::CaseInsensitive) == 0 || id.compare(QLatin1String("current"), Qt::CaseInsensitive) == 0) {
				id = id.toLower();
			} else if (id.compare(QLatin1String("previous"), Qt::CaseInsensitive) == 0) {
				QList<Log::LogStorage::SessionInfo> sessions = Log::LogStorage::sessions(Log::Engine::instance().root());
				std::sort(sessions.begin(), sessions.end(), [](const auto &a, const auto &b) { return a.start > b.start; });
				id.clear();
				for (const Log::LogStorage::SessionInfo &s : std::as_const(sessions)) {
					if (!s.current) {
						id = s.id;
						break;
					}
				}
				if (id.isEmpty()) return Result { false, tr("No earlier session has logs") };
			}
			QString error;
			if (!center()->openSession(id, &error)) return Result { false, error };
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.ARCHIVE.OPEN"), QT_TR_NOOP("Open a log archive (.zip), by default the newest one"), { { QStringLiteral("path"), QStringLiteral("path"), false } },
		{ QStringLiteral("COMMAND.LOG.ARCHIVE.OPEN") }, false, QString(), [this, center](const CommandLine::Call &c) {
			LogCenter *lc = m_window->logCenter();
			QString path = c.args.value(0);
			if (path.isEmpty()) path = newestArchive(lc && lc->isPrivate());
			if (path.isEmpty()) return Result { false, tr("No archived logs yet (COMMAND.LOG.FILE.COMPRESS makes them)") };
			QString error;
			if (!center()->openLogFile(path, &error)) return Result { false, error };
			return Result { true, QDir::toNativeSeparators(path) };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.ARCHIVE.CLEAN"), QT_TR_NOOP("Remove logs past the retention period and size limit; ALL removes every finished session's"),
		{ { QStringLiteral("scope"), QStringLiteral("choice"), false, QStringLiteral("OLD"), { QStringLiteral("OLD"), QStringLiteral("ALL") } } },
		{ QStringLiteral("COMMAND.LOG.ARCHIVE.CLEAN"), QStringLiteral("COMMAND.LOG.ARCHIVE.CLEAN ALL") }, true, QString(), [](const CommandLine::Call &c) {
			QString error;
			const int n = Log::Engine::instance().clean(c.args.value(0) == QLatin1String("ALL"), &error);
			if (!error.isEmpty()) return Result { false, error };
			return Result { true, tr("%n log files removed.", nullptr, n) };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.CRASH.OPEN"), QT_TR_NOOP("Open a crash report (1 = the newest) or list them with LIST"),
		{ { QStringLiteral("report"), QStringLiteral("text"), false, QStringLiteral("1") } }, { QStringLiteral("COMMAND.LOG.CRASH.OPEN"), QStringLiteral("COMMAND.LOG.CRASH.OPEN LIST") },
		false, QString(), [this](const CommandLine::Call &c) {
			const QList<Log::CrashHandler::Report> reports = Log::CrashHandler::reports(Log::Engine::instance().root());
			if (reports.isEmpty()) return Result { true, tr("No crash reports. RYTE hasn't crashed or been stopped without quitting.") };
			if (c.args.value(0).compare(QLatin1String("list"), Qt::CaseInsensitive) == 0) {
				QStringList lines;
				for (int i = 0; i < reports.size(); ++i) {
					const Log::CrashHandler::Report &r = reports.at(i);
					lines << QStringLiteral("%1. %2  %3%4").arg(i + 1).arg(QLocale().toString(r.time, QLocale::ShortFormat),
								 r.kind == QLatin1String("crash") ? tr("Crash") : tr("Ended without quitting"), r.summary.isEmpty() ? QString() : QStringLiteral(": ") + r.summary);
				}
				return Result { true, lines.join(QLatin1Char('\n')) };
			}
			bool ok = false;
			const int n = c.args.value(0).toInt(&ok);
			if (!ok || n < 1 || n > reports.size()) return Result { false, tr("There are %n crash reports.", nullptr, int(reports.size())) };
			m_window->openFile(reports.at(n - 1).path);
			return Result { true, QDir::toNativeSeparators(reports.at(n - 1).path) };
		} };

	// Reports, settings, help.
	m_builtins << Builtin { QStringLiteral("LOG.DIAGNOSTICS"), QT_TR_NOOP("Write a diagnostics report (system, RYTE, logging health) and open it"), {},
		{ QStringLiteral("COMMAND.LOG.DIAGNOSTICS") }, false, QString(), [this](const CommandLine::Call &) {
			QString error;
			const QString path = Log::Diagnostics::writeReport(&error);
			if (path.isEmpty()) return Result { false, tr("Couldn't write the report: %1").arg(error) };
			m_window->openFile(path);
			return Result { true, QDir::toNativeSeparators(path) };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.STATISTICS"), QT_TR_NOOP("Show statistics of the events the filters keep"), {}, { QStringLiteral("COMMAND.LOG.STATISTICS") },
		false, QString(), [settled](const CommandLine::Call &) {
			LogCenter *lc = settled();
			lc->showStatistics(true);
			return Result { true, lc->statisticsText() };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.EXPORT"), QT_TR_NOOP("Export the events the filters keep: txt, log, jsonl, json, csv, html or zip"),
		{ { QStringLiteral("path"), QStringLiteral("path") }, { QStringLiteral("format"), QStringLiteral("choice"), false, QString(), [] {
			  QStringList f = Log::Export::formatNames();
			  for (QString &n : f) n = n.toUpper();
			  return f;
		  }() } },
		{ QStringLiteral("COMMAND.LOG.EXPORT \"C:/Users/me/Desktop/ryte-log.html\""), QStringLiteral("COMMAND.LOG.EXPORT report.zip ZIP") }, true, QString(),
		[settled](const CommandLine::Call &c) {
			QString path = c.args.value(0);
			QString name = c.args.value(1).toLower();
			if (name.isEmpty()) name = QFileInfo(path).suffix().toLower();
			Log::Export::Format format;
			if (!Log::Export::formatFromName(name, &format)) format = Log::Export::Format::Text;
			if (QFileInfo(path).suffix().isEmpty()) path += QLatin1Char('.') + Log::Export::extension(format);
			if (QFileInfo(path).isRelative()) {
				const QString dir = Log::LogStorage::sub(Log::Engine::instance().root(), QStringLiteral("exports"));
				QDir().mkpath(dir);
				path = QDir(dir).filePath(path);
			}
			LogCenter *lc = settled();
			const Log::Export::Result r = lc->exportTo(path, format);
			if (!r.ok) return Result { false, r.error };
			QString text = tr("%n events exported to %1", nullptr, r.events).arg(QDir::toNativeSeparators(path));
			if (lc->isPrivate()) text += QLatin1Char('\n') + tr("This is the private log: it has your user name, paths and project names.");
			return Result { true, text };
		} };
	m_builtins << Builtin { QStringLiteral("LOG.SETTINGS"), QT_TR_NOOP("Open the logging settings"), {}, { QStringLiteral("COMMAND.LOG.SETTINGS") }, false, QString(),
		[this](const CommandLine::Call &) {
			m_window->openSettingsAt(QStringLiteral("logging."));
			return Result {};
		} };
	m_builtins << Builtin { QStringLiteral("LOG.HELP"), QT_TR_NOOP("List the LOG commands"), {}, { QStringLiteral("COMMAND.LOG.HELP") }, false, QString(),
		[this](const CommandLine::Call &) { return Result { true, helpIndex(QStringLiteral("LOG")) }; } };
}

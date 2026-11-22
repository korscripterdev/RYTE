#include "core/Archives.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace Archives {

namespace {

constexpr qint64 kOwnZipLimit = 512LL * 1024 * 1024; // whole file in memory
constexpr qint64 kCreateLimit = 1536LL * 1024 * 1024;

const QStringList &suffixes()
{
	static const QStringList s { QStringLiteral(".zip"), QStringLiteral(".7z"), QStringLiteral(".rar"), QStringLiteral(".tar"), QStringLiteral(".tgz"),
		QStringLiteral(".tar.gz"), QStringLiteral(".tbz"), QStringLiteral(".tbz2"), QStringLiteral(".tar.bz2"), QStringLiteral(".txz"), QStringLiteral(".tar.xz"),
		QStringLiteral(".tzst"), QStringLiteral(".tar.zst"), QStringLiteral(".iso"), QStringLiteral(".cab"), QStringLiteral(".xar"), QStringLiteral(".cpio"),
		QStringLiteral(".lzh"), QStringLiteral(".lha"), QStringLiteral(".deb"), QStringLiteral(".rpm") };
	return s;
}

bool isZip(const QString &path)
{
	return path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive);
}

QDateTime fromDos(quint16 date, quint16 time)
{
	const QDate d(1980 + (date >> 9), (date >> 5) & 15, date & 31);
	const QTime t(time >> 11, (time >> 5) & 63, (time & 31) * 2);
	return d.isValid() ? QDateTime(d, t.isValid() ? t : QTime(0, 0)) : QDateTime();
}

QProcessEnvironment utf8Environment()
{
	QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
#ifdef Q_OS_MACOS
	env.insert(QStringLiteral("LC_ALL"), QStringLiteral("en_US.UTF-8"));
#else
	env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
#endif
	return env;
}

bool runTool(const QString &program, const QStringList &args, QByteArray *out, QString *error, int timeoutMs = 600000)
{
	QProcess p;
	p.setProcessEnvironment(utf8Environment());
	p.start(program, args);
	if (!p.waitForStarted(10000)) {
		*error = QStringLiteral("Could not start %1").arg(QFileInfo(program).fileName());
		return false;
	}
	if (!p.waitForFinished(timeoutMs)) {
		p.kill();
		p.waitForFinished(2000);
		*error = QStringLiteral("%1 took too long").arg(QFileInfo(program).fileName());
		return false;
	}
	if (out) {
		*out = p.readAllStandardOutput();
	}
	if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
		const QString err = QString::fromUtf8(p.readAllStandardError()).trimmed();
		*error = err.isEmpty() ? QStringLiteral("%1 failed (exit code %2)").arg(QFileInfo(program).fileName()).arg(p.exitCode()) : err.right(600);
		return false;
	}
	return true;
}

QString noTool()
{
#ifdef Q_OS_LINUX
	return QStringLiteral("This archive needs bsdtar: install libarchive-tools (apt install libarchive-tools, dnf install bsdtar, pacman -S libarchive).");
#else
	return QStringLiteral("This archive needs bsdtar (tar), which was not found.");
#endif
}

// Inside `folder` for real: no symlink on the way leads out of it.
bool staysInside(const QString &folder, const QString &path)
{
	const QString root = QFileInfo(folder).canonicalFilePath();
	// The nearest folder on the way that exists already (folders still to be made can't be links).
	QString dir = QFileInfo(path).absolutePath();
	while (!QFileInfo::exists(dir)) {
		const QString up = QFileInfo(dir).absolutePath();
		if (up == dir) {
			return false;
		}
		dir = up;
	}
	const QString real = QFileInfo(dir).canonicalFilePath();
	return !root.isEmpty() && (real == root || real.startsWith(root + QLatin1Char('/')));
}

} // namespace

bool isArchive(const QString &path)
{
	for (const QString &s : suffixes()) {
		if (path.endsWith(s, Qt::CaseInsensitive)) {
			return true;
		}
	}
	return false;
}

QString bsdtar()
{
	QString p = QStandardPaths::findExecutable(QStringLiteral("bsdtar"));
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
	if (p.isEmpty()) {
		p = QStandardPaths::findExecutable(QStringLiteral("tar")); // libarchive's tar on both
	}
#endif
	return p;
}

QString baseName(const QString &path)
{
	QString name = QFileInfo(path).fileName();
	for (const QString &s : suffixes()) {
		if (name.endsWith(s, Qt::CaseInsensitive)) {
			return name.left(name.size() - s.size());
		}
	}
	return QFileInfo(path).completeBaseName();
}

QString extensionOf(Format format)
{
	switch (format) {
	case Format::Zip: return QStringLiteral(".zip");
	case Format::SevenZip: return QStringLiteral(".7z");
	case Format::TarGz: return QStringLiteral(".tar.gz");
	case Format::TarXz: return QStringLiteral(".tar.xz");
	case Format::TarBz2: return QStringLiteral(".tar.bz2");
	case Format::Tar: return QStringLiteral(".tar");
	case Format::Iso: return QStringLiteral(".iso");
	}
	return QString();
}

QByteArray passwordBytes(const QString &password)
{
	return password.normalized(QString::NormalizationForm_C).toUtf8();
}

QString safeRelative(const QString &entry)
{
	QString p = entry;
	p.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (p.startsWith(QLatin1String("./"))) {
		p = p.mid(2);
	}
	if (p.startsWith(QLatin1Char('/')) || (p.size() > 1 && p.at(1) == QLatin1Char(':'))) {
		return QString();
	}
	QStringList parts;
	for (const QString &part : p.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
		if (part == QLatin1String("..")) {
			return QString();
		}
		if (part != QLatin1String(".")) {
			parts << part;
		}
	}
	return parts.join(QLatin1Char('/'));
}

bool list(const QString &archive, QList<Entry> *entries, QString *error)
{
	entries->clear();
	if (isZip(archive) && QFileInfo(archive).size() <= kOwnZipLimit) {
		Zip::Archive zip;
		if (!zip.open(archive, error)) {
			return false;
		}
		for (const Zip::Entry &z : zip.entries()) {
			QString name = z.name;
			while (name.startsWith(QLatin1String("./"))) {
				name = name.mid(2);
			}
			if (!name.isEmpty() && name != QLatin1String(".")) {
				entries->append(Entry { name, z.isDir() ? -1 : z.size, fromDos(z.dosDate, z.dosTime), z.encrypted });
			}
		}
		return true;
	}
	const QString tool = bsdtar();
	if (tool.isEmpty()) {
		*error = noTool();
		return false;
	}
	QByteArray out;
	if (!runTool(tool, { QStringLiteral("-tvf"), archive }, &out, error)) {
		return false;
	}
	// "-rw-r--r--  0 0      0           6 Nov 22 11:39 ./a.txt"
	static const QRegularExpression line(QStringLiteral("^(\\S+)\\s+\\d+\\s+\\S+\\s+\\S+\\s+(\\d+)\\s+(\\w{3})\\s+(\\d{1,2})\\s+(\\d{1,2}:\\d{2}|\\d{4})\\s(.*)$"));
	static const QStringList months { QStringLiteral("Jan"), QStringLiteral("Feb"), QStringLiteral("Mar"), QStringLiteral("Apr"), QStringLiteral("May"),
		QStringLiteral("Jun"), QStringLiteral("Jul"), QStringLiteral("Aug"), QStringLiteral("Sep"), QStringLiteral("Oct"), QStringLiteral("Nov"), QStringLiteral("Dec") };
	for (const QString &l : QString::fromUtf8(out).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
		const QRegularExpressionMatch m = line.match(l);
		Entry e;
		if (m.hasMatch()) {
			const QString mode = m.captured(1);
			e.path = m.captured(6);
			if (mode.startsWith(QLatin1Char('l'))) {
				e.path = e.path.section(QStringLiteral(" -> "), 0, 0);
			}
			e.size = mode.startsWith(QLatin1Char('d')) ? -1 : m.captured(2).toLongLong();
			if (mode.startsWith(QLatin1Char('d')) && !e.path.endsWith(QLatin1Char('/'))) {
				e.path += QLatin1Char('/');
			}
			const int month = int(months.indexOf(m.captured(3))) + 1;
			const QString when = m.captured(5);
			const int year = when.contains(QLatin1Char(':')) ? QDate::currentDate().year() : when.toInt();
			const QTime time = when.contains(QLatin1Char(':')) ? QTime::fromString(when, QStringLiteral("H:mm")) : QTime(0, 0);
			e.modified = QDateTime(QDate(year, qMax(1, month), m.captured(4).toInt()), time);
		} else {
			e.path = l;
		}
		while (e.path.startsWith(QLatin1String("./"))) {
			e.path = e.path.mid(2);
		}
		if (!e.path.isEmpty() && e.path != QLatin1String(".") && e.path != QLatin1String("./")) {
			entries->append(e);
		}
	}
	return true;
}

ExtractResult extract(const QString &archive, const QString &folder, const QStringList &only, const QString &password)
{
	ExtractResult r;
	if (!QDir().mkpath(folder)) {
		r.error = QStringLiteral("Could not create %1").arg(QDir::toNativeSeparators(folder));
		return r;
	}
	const auto wanted = [&only](const QString &name) {
		if (only.isEmpty()) {
			return true;
		}
		const QString clean = safeRelative(name);
		for (const QString &o : only) {
			const QString w = safeRelative(o);
			if (clean == w || clean.startsWith(w + QLatin1Char('/'))) {
				return true;
			}
		}
		return false;
	};
	if (isZip(archive) && QFileInfo(archive).size() <= kOwnZipLimit) {
		Zip::Archive zip;
		if (!zip.open(archive, &r.error)) {
			return r;
		}
		const QByteArray pw = passwordBytes(password);
		for (const Zip::Entry &z : zip.entries()) {
			if (!wanted(z.name)) {
				continue;
			}
			const QString rel = safeRelative(z.name);
			if (rel.isEmpty()) {
				continue; // "../x", "/etc/x": never outside the folder
			}
			const QString target = QDir(folder).filePath(rel);
			if (!staysInside(folder, target)) {
				continue;
			}
			const quint32 unixMode = z.externalAttributes >> 16;
			if ((unixMode & 0170000) == 0120000) {
				continue; // symbolic links are not recreated
			}
			if (z.isDir()) {
				QDir().mkpath(target);
				continue;
			}
			bool needs = false;
			const QByteArray data = zip.read(z.name, &r.error, 2047LL * 1024 * 1024, pw, &needs);
			if (needs) {
				r.needsPassword = true;
				return r;
			}
			if (data.isEmpty() && z.size > 0) {
				return r; // r.error says why
			}
			QDir().mkpath(QFileInfo(target).absolutePath());
			QSaveFile f(target);
			if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
				r.error = QStringLiteral("Could not write %1: %2").arg(QDir::toNativeSeparators(target), f.errorString());
				return r;
			}
			if (unixMode & 0100) {
				QFile::setPermissions(target, QFile::permissions(target) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
			}
			const QDateTime when = fromDos(z.dosDate, z.dosTime);
			if (when.isValid()) {
				QFile t(target);
				if (t.open(QIODevice::ReadWrite)) {
					t.setFileTime(when, QFileDevice::FileModificationTime);
				}
			}
			r.written << target;
		}
		r.ok = true;
		return r;
	}
	if (!password.isEmpty()) {
		r.error = QStringLiteral("Passwords can be used with ZIP files only.");
		return r;
	}
	const QString tool = bsdtar();
	if (tool.isEmpty()) {
		r.error = noTool();
		return r;
	}
	// bsdtar refuses absolute paths, ".." and extracting through symbolic links unless -P is given.
	QStringList args { QStringLiteral("-x"), QStringLiteral("--no-same-owner"), QStringLiteral("-f"), archive, QStringLiteral("-C"), folder };
	if (!only.isEmpty()) {
		QByteArray raw;
		QString ignored;
		runTool(tool, { QStringLiteral("-tf"), archive }, &raw, &ignored);
		for (const QString &name : QString::fromUtf8(raw).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
			if (wanted(name) && !name.endsWith(QLatin1Char('/'))) {
				args << name;
			}
		}
	}
	if (!runTool(tool, args, nullptr, &r.error)) {
		if (r.error.contains(QLatin1String("passphrase"), Qt::CaseInsensitive) || r.error.contains(QLatin1String("encrypt"), Qt::CaseInsensitive)) {
			r.error = QStringLiteral("This archive is encrypted, which RYTE can open for ZIP files only: %1").arg(r.error);
		}
		return r;
	}
	r.ok = true;
	return r;
}

bool create(const QStringList &inputs, const QString &archive, Format format, const QString &password, Zip::Encryption encryption, QString *error)
{
	if (inputs.isEmpty()) {
		*error = QStringLiteral("Nothing to put in the archive");
		return false;
	}
	if (!password.isEmpty() && format != Format::Zip) {
		*error = QStringLiteral("Passwords can be used with ZIP files only.");
		return false;
	}
	const QString tool = bsdtar();
	if (format == Format::Zip && (!password.isEmpty() || tool.isEmpty())) {
		// RYTE's own ZIP writer: encrypts, and needs no outside tool.
		Zip::Writer w;
		w.setPassword(passwordBytes(password), encryption);
		const auto addFile = [&](const QString &path, const QString &name) {
			QFile f(path);
			if (!f.open(QIODevice::ReadOnly)) {
				*error = QStringLiteral("Could not read %1").arg(QDir::toNativeSeparators(path));
				return false;
			}
			if (w.totalSize() + f.size() > kCreateLimit) {
				*error = QStringLiteral("More than 1.5 GB: choose 7z or a TAR format for files this large.");
				return false;
			}
			const QFileInfo fi(path);
			w.add(name, f.readAll(), true, fi.lastModified(), fi.isExecutable() ? 0100755 : 0100644);
			return true;
		};
		for (const QString &input : inputs) {
			const QFileInfo fi(input);
			if (fi.isSymLink()) {
				continue;
			}
			if (fi.isDir()) {
				const QDir parent = fi.absoluteDir();
				w.add(fi.fileName() + QLatin1Char('/'), QByteArray(), false, fi.lastModified(), 040755);
				QDirIterator it(fi.absoluteFilePath(), QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
				while (it.hasNext()) {
					const QFileInfo child(it.next());
					const QString name = parent.relativeFilePath(child.absoluteFilePath());
					if (child.isDir()) {
						w.add(name + QLatin1Char('/'), QByteArray(), false, child.lastModified(), 040755);
					} else if (!addFile(child.absoluteFilePath(), name)) {
						return false;
					}
				}
			} else if (!addFile(fi.absoluteFilePath(), fi.fileName())) {
				return false;
			}
		}
		return w.save(archive, error);
	}
	QString program = tool;
	if (program.isEmpty() && (format == Format::TarGz || format == Format::TarXz || format == Format::TarBz2 || format == Format::Tar)) {
		program = QStandardPaths::findExecutable(QStringLiteral("tar")); // GNU tar does these too
	}
	if (program.isEmpty()) {
		*error = noTool();
		return false;
	}
	QStringList args { QStringLiteral("-c") };
	switch (format) {
	case Format::Zip: args << QStringLiteral("--format") << QStringLiteral("zip"); break;
	case Format::SevenZip: args << QStringLiteral("--format") << QStringLiteral("7zip"); break;
	case Format::TarGz: args << QStringLiteral("-z"); break;
	case Format::TarXz: args << QStringLiteral("-J"); break;
	case Format::TarBz2: args << QStringLiteral("-j"); break;
	case Format::Tar: break;
	case Format::Iso: args << QStringLiteral("--format") << QStringLiteral("iso9660"); break;
	}
	args << QStringLiteral("-f") << archive;
	for (const QString &input : inputs) {
		const QFileInfo fi(input);
		args << QStringLiteral("-C") << fi.absolutePath() << fi.fileName();
	}
	const bool existed = QFileInfo::exists(archive);
	if (!runTool(program, args, nullptr, error)) {
		if (!existed) {
			QFile::remove(archive); // no half-written archive left behind
		}
		return false;
	}
	return true;
}

} // namespace Archives

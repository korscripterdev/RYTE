#include "core/FileSearch.h"

#include "core/Settings.h"
#include "core/TextCodec.h"
#include "core/Workspace.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>

namespace FileSearch {

namespace {

QList<QRegularExpression> globs(const QString &text)
{
	QList<QRegularExpression> out;
	for (QString g : text.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
		g = g.trimmed();
		if (!g.isEmpty()) {
			out << QRegularExpression(QRegularExpression::wildcardToRegularExpression(g, QRegularExpression::UnanchoredWildcardConversion),
				QRegularExpression::CaseInsensitiveOption);
		}
	}
	return out;
}

QString decodeFile(const QByteArray &data)
{
	return TextCodec::decode(data, TextCodec::detect(data, true));
}

// A VS Code style path glob: ** spans folders, * and ? stay inside one; "dir" or "dir/" means everything below.
QRegularExpression pathGlob(QString glob)
{
	if (glob.startsWith(QLatin1String("./"))) {
		glob = glob.mid(2);
	}
	if (glob.endsWith(QLatin1Char('/'))) {
		glob += QStringLiteral("**");
	}
	QString re;
	for (int i = 0; i < glob.size(); ++i) {
		const QChar c = glob.at(i);
		if (c == QLatin1Char('*') && i + 1 < glob.size() && glob.at(i + 1) == QLatin1Char('*')) {
			re += QStringLiteral(".*");
			++i;
			if (i + 1 < glob.size() && glob.at(i + 1) == QLatin1Char('/')) {
				++i;
				re += QStringLiteral("(?:/)?");
			}
		} else if (c == QLatin1Char('*')) {
			re += QStringLiteral("[^/]*");
		} else if (c == QLatin1Char('?')) {
			re += QStringLiteral("[^/]");
		} else {
			re += QRegularExpression::escape(QString(c));
		}
	}
	// A plain folder name also matches what is inside it.
	return QRegularExpression(QStringLiteral("^(?:%1)(?:/.*)?$").arg(re), QRegularExpression::CaseInsensitiveOption);
}

void searchRoot(const QString &root, const Query &options, QList<SearchHit> &hits)
{
	const QRegularExpression &re = options.pattern;
	const QString &include = options.include;
	const QHash<QString, QString> &openTexts = options.openTexts;
	const QList<QRegularExpression> exclude = globs(options.exclude);
	if (root.isEmpty() || !re.isValid() || re.pattern().isEmpty()) {
		return;
	}
	// "*.cpp" matches file names; globs with a slash ("./src/**", "src/*.h") match relative paths.
	QList<QRegularExpression> nameGlobs;
	QList<QRegularExpression> pathGlobs;
	for (QString g : include.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
		g = g.trimmed();
		if (g.isEmpty()) {
			continue;
		}
		if (g.contains(QLatin1Char('/'))) {
			pathGlobs << pathGlob(g);
		} else {
			nameGlobs << QRegularExpression(QRegularExpression::wildcardToRegularExpression(g), QRegularExpression::CaseInsensitiveOption);
		}
	}
	QDirIterator it(root, QDir::Files | QDir::Hidden,
		options.followSymlinks ? QDirIterator::Subdirectories | QDirIterator::FollowSymlinks : QDirIterator::Subdirectories);
	const QDir base(root);
	while (it.hasNext() && hits.size() < options.maxResults) {
		const QString path = it.next();
		const QString rel = base.relativeFilePath(path);
		if (!nameGlobs.isEmpty() || !pathGlobs.isEmpty()) {
			bool included = false;
			for (const QRegularExpression &g : std::as_const(nameGlobs)) {
				included = included || g.match(it.fileName()).hasMatch();
			}
			for (const QRegularExpression &g : std::as_const(pathGlobs)) {
				included = included || g.match(rel).hasMatch();
			}
			if (!included) {
				continue;
			}
		}
		bool skip = false;
		for (const QString &part : rel.split(QLatin1Char('/'))) {
			if (options.skipDirs.contains(part)) {
				skip = true;
				break;
			}
		}
		for (const QRegularExpression &ex : exclude) {
			if (ex.match(rel).hasMatch()) {
				skip = true;
				break;
			}
		}
		if (skip || it.fileInfo().size() > options.maxFileSize) {
			continue;
		}
		QString text;
		if (openTexts.contains(path)) {
			text = openTexts.value(path); // unsaved edits count, like VS Code
		} else {
			QFile f(path);
			if (!f.open(QIODevice::ReadOnly)) {
				continue;
			}
			const QByteArray data = f.readAll();
			if (data.left(8000).contains('\0')) {
				continue; // binary
			}
			text = decodeFile(data);
		}
		const QStringList lines = text.split(QLatin1Char('\n'));
		for (int i = 0; i < lines.size() && hits.size() < options.maxResults; ++i) {
			QString line = lines.at(i);
			if (line.endsWith(QLatin1Char('\r'))) {
				line.chop(1);
			}
			auto matches = re.globalMatch(line);
			while (matches.hasNext()) {
				const QRegularExpressionMatch m = matches.next();
				if (m.capturedLength() == 0) {
					break;
				}
				SearchHit hit { path, i, int(m.capturedStart()), int(m.capturedLength()), line, {}, {} };
				for (int c = qMax(0, i - options.contextLines); c < i; ++c) {
					hit.before << QString(lines.at(c)).remove(QLatin1Char('\r'));
				}
				for (int c = i + 1; c < qMin(int(lines.size()), i + 1 + options.contextLines); ++c) {
					hit.after << QString(lines.at(c)).remove(QLatin1Char('\r'));
				}
				hits << hit;
			}
		}
	}
}

} // namespace

void prepare(Query &query)
{
	query.skipDirs = query.useExcludeSettings ? Settings::listValue("search.exclude") + Settings::listValue("files.exclude") : QStringList();
	query.maxResults = qMax(100, Settings::intValue("search.maxResults"));
	query.maxFileSize = qint64(qMax(16, Settings::intValue("search.maxFileSizeKB"))) * 1024;
	query.followSymlinks = Settings::boolValue("search.followSymlinks");
}

QList<SearchHit> search(const Query &query)
{
	QList<SearchHit> hits;
	for (const QString &root : query.roots) {
		if (hits.size() >= query.maxResults) {
			break;
		}
		searchRoot(root, query, hits);
	}
	return hits;
}

QString displayPath(const QString &path)
{
	const QString folder = Workspace::folderFor(path);
	if (folder.isEmpty()) {
		return QDir::toNativeSeparators(path);
	}
	const QString rel = QDir(folder).relativeFilePath(path);
	return Workspace::folders().size() > 1 ? Workspace::displayName(folder) + QStringLiteral(" › ") + rel : rel;
}

}

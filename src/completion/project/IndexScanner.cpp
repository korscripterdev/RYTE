// Walking the project for the index: exclusions, change detection and parsing one file.
#include "completion/project/ProjectIndex.h"
#include "completion/semantic/DeclParser.h"
#include "completion/syntax/LanguageRules.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace Completion {

namespace {

const QSet<QString> &defaultExcludedFolders()
{
	static const QSet<QString> names { QStringLiteral(".git"), QStringLiteral(".hg"), QStringLiteral(".svn"), QStringLiteral("node_modules"),
		QStringLiteral("build"), QStringLiteral("out"), QStringLiteral("dist"), QStringLiteral("target"), QStringLiteral("bin"), QStringLiteral("obj"),
		QStringLiteral(".venv"), QStringLiteral("venv"), QStringLiteral("__pycache__"), QStringLiteral(".idea"), QStringLiteral(".vs"),
		QStringLiteral(".vscode"), QStringLiteral(".cache"), QStringLiteral(".gradle"), QStringLiteral("Pods"), QStringLiteral("DerivedData"),
		QStringLiteral(".next"), QStringLiteral(".nuxt"), QStringLiteral("coverage"), QStringLiteral(".tox"), QStringLiteral(".mypy_cache") };
	return names;
}

// Text that is code worth remembering for retrieval: not braces, not comments, not too long.
bool retrievable(const QString &line)
{
	if (line.size() < 8 || line.size() > 160) {
		return false;
	}
	const QChar first = line.at(0);
	if (first == QLatin1Char('/') || first == QLatin1Char('*') || first == QLatin1Char('#') || first == QLatin1Char('}') || first == QLatin1Char('"')) {
		return false;
	}
	int letters = 0;
	for (QChar c : line) {
		letters += c.isLetter();
	}
	return letters >= 4;
}

bool looksBinary(const QByteArray &data)
{
	return data.left(8192).contains('\0');
}

} // namespace

bool ProjectIndex::excluded(const QString &relativePath, bool isDirectory) const
{
	const QString name = relativePath.section(QLatin1Char('/'), -1);
	if (isDirectory && defaultExcludedFolders().contains(name)) {
		return true;
	}
	if (isDirectory && name.startsWith(QLatin1Char('.')) && name.size() > 1) {
		return true; // hidden folders
	}
	for (const QString &pattern : m_options.excludes) {
		const QString p = pattern.trimmed();
		if (p.isEmpty()) {
			continue;
		}
		const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(p, QRegularExpression::UnanchoredWildcardConversion),
			QRegularExpression::CaseInsensitiveOption);
		if (re.match(relativePath).hasMatch() || re.match(name).hasMatch()) {
			return true;
		}
	}
	return false;
}

ProjectIndex::FileEntry ProjectIndex::parseFile(const QString &path, const QString &language, const QString &text) const
{
	FileEntry entry;
	entry.language = language;
	const LanguageRules &rules = rulesFor(language);
	const Lexer lexer(rules);
	const QList<Token> tokens = lexer.tokenize(text, 0, 200000);
	const FileModel model = DeclParser(rules).parse(text, tokens);
	for (int i = 0; i < model.symbols.size(); ++i) {
		const Symbol &s = model.symbols.at(i);
		const Scope &scope = model.scopes.at(model.symbolScope.at(i));
		// Only what other files can see: file / namespace / class level declarations.
		if (scope.kind == Scope::Function || scope.kind == Scope::Block || s.kind == SymbolKind::Parameter) {
			continue;
		}
		Symbol kept = s;
		kept.file = path;
		kept.position = -1;
		if (kept.type.startsWith(QLatin1Char('@'))) {
			kept.type.clear(); // markers refer to this file's locals
		}
		if (kept.doc.size() > 600) {
			kept.doc = kept.doc.left(600) + QStringLiteral("…");
		}
		entry.symbols << kept;
	}
	if (m_options.retrievalLines) {
		QSet<QString> seen;
		for (const QStringView line : QStringView(text).split(QLatin1Char('\n'))) {
			const QString t = line.trimmed().toString();
			if (retrievable(t) && !seen.contains(t)) {
				seen.insert(t);
				entry.lines << t;
				if (entry.lines.size() >= 600) {
					break;
				}
			}
		}
	}
	return entry;
}

void ProjectIndex::updateFile(const QString &path, const QString &text)
{
	const QString language = languageForFile(path);
	if (language.isEmpty()) {
		return;
	}
	FileEntry entry = parseFile(path, language, text);
	const QFileInfo info(path);
	entry.size = info.size();
	entry.modified = info.lastModified().toMSecsSinceEpoch();
	QWriteLocker lock(&m_lock);
	putLocked(path, std::move(entry));
}

int ProjectIndex::scan(const Cancellation &cancel)
{
	QElapsedTimer timer;
	timer.start();
	const Options options = this->options();
	if (options.root.isEmpty() || !QFileInfo(options.root).isDir()) {
		return 0;
	}
	const QDir root(options.root);
	QSet<QString> present;
	QList<QFileInfo> changed;
	int skipped = 0;
	bool limitHit = false;
	// Breadth first with pruning: excluded folders are never entered.
	QStringList queue { options.root };
	while (!queue.isEmpty() && !cancel.stop()) {
		const QString dir = queue.takeFirst();
		const QFileInfoList entries = QDir(dir).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
		for (const QFileInfo &fi : entries) {
			const QString rel = root.relativeFilePath(fi.absoluteFilePath());
			if (excluded(rel, fi.isDir())) {
				continue;
			}
			if (fi.isDir()) {
				queue << fi.absoluteFilePath();
				continue;
			}
			if (languageForFile(fi.fileName()).isEmpty()) {
				continue;
			}
			if (fi.size() > options.maxFileBytes) {
				++skipped;
				continue;
			}
			if (present.size() >= options.maxFiles) {
				limitHit = true;
				break;
			}
			const QString path = fi.absoluteFilePath();
			present.insert(path);
			QReadLocker lock(&m_lock);
			const auto it = m_files.constFind(path);
			if (it == m_files.cend() || it->size != fi.size() || it->modified != fi.lastModified().toMSecsSinceEpoch()) {
				changed << fi;
			}
		}
		if (limitHit) {
			break;
		}
	}
	if (cancel.stop()) {
		return 0;
	}
	{
		// Files that disappeared.
		QWriteLocker lock(&m_lock);
		const QStringList known = m_files.keys();
		for (const QString &path : known) {
			if (!present.contains(path)) {
				dropLocked(path);
			}
		}
		m_stats.skipped = skipped;
		m_stats.truncated = limitHit;
	}
	int parsed = 0;
	for (const QFileInfo &fi : changed) {
		if (cancel.cancelled()) {
			break;
		}
		QFile file(fi.absoluteFilePath());
		if (!file.open(QIODevice::ReadOnly)) {
			continue;
		}
		const QByteArray data = file.readAll();
		if (looksBinary(data)) {
			QWriteLocker lock(&m_lock);
			++m_stats.skipped;
			continue;
		}
		FileEntry entry = parseFile(fi.absoluteFilePath(), languageForFile(fi.fileName()), QString::fromUtf8(data));
		entry.size = fi.size();
		entry.modified = fi.lastModified().toMSecsSinceEpoch();
		QWriteLocker lock(&m_lock);
		putLocked(fi.absoluteFilePath(), std::move(entry));
		++parsed;
	}
	QWriteLocker lock(&m_lock);
	m_stats.lastScanMs = timer.elapsed();
	return parsed;
}

} // namespace Completion

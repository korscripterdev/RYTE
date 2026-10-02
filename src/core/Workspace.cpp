#include "core/Workspace.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QUrl>

namespace Workspace {

namespace {

QList<Folder> g_folders;
QString g_file;
QJsonObject g_extra; // other keys of the workspace file, kept when saving

QString clean(const QString &path)
{
	return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool samePath(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
	return a.compare(b, Qt::CaseInsensitive) == 0;
#else
	return a == b;
#endif
}

// Workspace files are JSON with comments and trailing commas.
QByteArray stripComments(const QByteArray &in)
{
	QByteArray out;
	bool inString = false;
	for (int i = 0; i < in.size(); ++i) {
		const char c = in.at(i);
		if (inString) {
			out += c;
			if (c == '\\' && i + 1 < in.size()) {
				out += in.at(++i);
			} else if (c == '"') {
				inString = false;
			}
		} else if (c == '"') {
			inString = true;
			out += c;
		} else if (c == '/' && i + 1 < in.size() && in.at(i + 1) == '/') {
			while (i < in.size() && in.at(i) != '\n') {
				++i;
			}
			out += '\n';
		} else if (c == '/' && i + 1 < in.size() && in.at(i + 1) == '*') {
			i += 2;
			while (i + 1 < in.size() && !(in.at(i) == '*' && in.at(i + 1) == '/')) {
				++i;
			}
			++i;
		} else if (c == ',') {
			int j = i + 1;
			while (j < in.size() && QChar(in.at(j)).isSpace()) {
				++j;
			}
			if (!(j < in.size() && (in.at(j) == '}' || in.at(j) == ']'))) {
				out += c;
			}
		} else {
			out += c;
		}
	}
	return out;
}

} // namespace

QList<Folder> folders()
{
	return g_folders;
}

QStringList paths()
{
	QStringList out;
	for (const Folder &f : g_folders) {
		out << f.path;
	}
	return out;
}

QString primary()
{
	return g_folders.isEmpty() ? QString() : g_folders.first().path;
}

QString file()
{
	return g_file;
}

bool isMultiRoot()
{
	return g_folders.size() > 1 || !g_file.isEmpty();
}

QString title()
{
	if (!g_file.isEmpty()) {
		return QFileInfo(g_file).completeBaseName();
	}
	if (g_folders.size() == 1) {
		return QFileInfo(g_folders.first().path).fileName();
	}
	return QString();
}

QString folderFor(const QString &path)
{
	const QString p = QDir::cleanPath(path);
	QString best;
	for (const Folder &f : g_folders) {
		if ((samePath(p, f.path) || samePath(p.left(f.path.size() + 1), f.path + QLatin1Char('/'))) && f.path.size() > best.size()) {
			best = f.path;
		}
	}
	return best;
}

QString displayName(const QString &folder)
{
	for (const Folder &f : g_folders) {
		if (samePath(f.path, folder)) {
			return f.name.isEmpty() ? QFileInfo(f.path).fileName() : f.name;
		}
	}
	return QFileInfo(folder).fileName();
}

void setFolders(const QList<Folder> &folders, const QString &workspaceFile)
{
	g_folders.clear();
	for (Folder f : folders) {
		f.path = clean(f.path);
		bool duplicate = false;
		for (const Folder &existing : std::as_const(g_folders)) {
			duplicate = duplicate || samePath(existing.path, f.path);
		}
		if (!duplicate && !f.path.isEmpty()) {
			g_folders << f;
		}
	}
	g_file = workspaceFile.isEmpty() ? QString() : clean(workspaceFile);
	if (g_file.isEmpty()) {
		g_extra = QJsonObject();
	}
}

bool addFolder(const QString &path)
{
	const QString p = clean(path);
	for (const Folder &f : std::as_const(g_folders)) {
		if (samePath(f.path, p)) {
			return false;
		}
	}
	g_folders << Folder { p, QString() };
	return true;
}

bool removeFolder(const QString &path)
{
	const QString p = clean(path);
	for (int i = 0; i < g_folders.size(); ++i) {
		if (samePath(g_folders.at(i).path, p)) {
			g_folders.removeAt(i);
			return true;
		}
	}
	return false;
}

QByteArray stripJsonComments(const QByteArray &json)
{
	return stripComments(json);
}

bool isWorkspaceFile(const QString &path)
{
	return path.endsWith(QLatin1String(".code-workspace"), Qt::CaseInsensitive);
}

bool load(const QString &path, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = f.errorString();
		}
		return false;
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(stripComments(f.readAll()), &parseError);
	if (!doc.isObject()) {
		if (error) {
			*error = parseError.errorString();
		}
		return false;
	}
	QJsonObject root = doc.object();
	const QDir base = QFileInfo(path).absoluteDir();
	QList<Folder> list;
	for (const QJsonValue &v : root.value(QStringLiteral("folders")).toArray()) {
		const QJsonObject o = v.toObject();
		QString p = o.value(QStringLiteral("path")).toString();
		if (p.isEmpty()) {
			p = QUrl(o.value(QStringLiteral("uri")).toString()).toLocalFile();
		}
		if (p.isEmpty()) {
			continue;
		}
		list << Folder { QDir::cleanPath(base.absoluteFilePath(p)), o.value(QStringLiteral("name")).toString() };
	}
	root.remove(QStringLiteral("folders"));
	setFolders(list, path);
	g_extra = root;
	return true;
}

bool save(const QString &path, QString *error)
{
	const QDir base = QFileInfo(path).absoluteDir();
	QJsonArray folders;
	for (const Folder &f : std::as_const(g_folders)) {
		QJsonObject o;
		// Relative paths keep the workspace file portable, like VS Code.
		const QString rel = base.relativeFilePath(f.path);
		o.insert(QStringLiteral("path"), rel.startsWith(QLatin1String("../../../")) ? f.path : rel);
		if (!f.name.isEmpty()) {
			o.insert(QStringLiteral("name"), f.name);
		}
		folders.append(o);
	}
	QJsonObject root = g_extra;
	root.insert(QStringLiteral("folders"), folders);
	if (!root.contains(QStringLiteral("settings"))) {
		root.insert(QStringLiteral("settings"), QJsonObject());
	}
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		if (error) {
			*error = f.errorString();
		}
		return false;
	}
	f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	g_file = clean(path);
	return true;
}

}

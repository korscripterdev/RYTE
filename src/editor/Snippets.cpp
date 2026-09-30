#include "editor/Snippets.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

namespace Snippets {

namespace {

void loadFile(const QString &path, QList<Snippet> *out)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return;
	}
	const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
	for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
		const QJsonObject o = it.value().toObject();
		const QJsonValue prefixValue = o.value(QStringLiteral("prefix"));
		const QJsonValue bodyValue = o.value(QStringLiteral("body"));
		QString body;
		if (bodyValue.isArray()) {
			QStringList lines;
			for (const QJsonValue &line : bodyValue.toArray()) {
				lines << line.toString();
			}
			body = lines.join(QLatin1Char('\n'));
		} else {
			body = bodyValue.toString();
		}
		const QString description = o.value(QStringLiteral("description")).toString(it.key());
		QStringList prefixes;
		if (prefixValue.isArray()) {
			for (const QJsonValue &p : prefixValue.toArray()) {
				prefixes << p.toString();
			}
		} else {
			prefixes << prefixValue.toString();
		}
		for (const QString &prefix : prefixes) {
			if (!prefix.isEmpty()) {
				out->append(Snippet { prefix, description, body });
			}
		}
	}
}

} // namespace

QString userSnippetsDir()
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/snippets");
	QDir().mkpath(dir);
	return dir;
}

QList<Snippet> forLanguage(const QString &languageId)
{
	static QHash<QString, QList<Snippet>> cache;
	auto it = cache.constFind(languageId);
	if (it != cache.constEnd()) {
		return *it;
	}
	QList<Snippet> list;
	loadFile(QStringLiteral(":/snippets/%1.json").arg(languageId), &list);
	loadFile(userSnippetsDir() + QStringLiteral("/%1.json").arg(languageId), &list);
	cache.insert(languageId, list);
	return list;
}

QString expand(const QString &body, const QString &indent, int *cursorOffset, int *selectLength)
{
	static const QRegularExpression token(QStringLiteral("\\$\\{(\\d+):([^}]*)\\}|\\$(\\d+)"));
	QString out;
	QHash<int, QString> defaults;
	int firstPos = -1;
	int firstIndex = 1 << 30;
	int firstLen = 0;
	int zeroPos = -1;
	int pos = 0;
	auto it = token.globalMatch(body);
	while (it.hasNext()) {
		const QRegularExpressionMatch m = it.next();
		out += body.mid(pos, m.capturedStart() - pos);
		pos = int(m.capturedEnd());
		const bool hasDefault = !m.captured(1).isEmpty();
		const int index = hasDefault ? m.captured(1).toInt() : m.captured(3).toInt();
		const QString text = hasDefault ? m.captured(2) : defaults.value(index);
		if (hasDefault) {
			defaults.insert(index, text);
		}
		if (index == 0) {
			if (zeroPos < 0) {
				zeroPos = int(out.size());
			}
		} else if (index < firstIndex) {
			firstIndex = index;
			firstPos = int(out.size());
			firstLen = int(text.size());
		}
		out += text;
	}
	out += body.mid(pos);

	auto shift = [&](int offset) {
		return offset + int(out.left(offset).count(QLatin1Char('\n')) * indent.size());
	};
	const int caret = firstPos >= 0 ? firstPos : (zeroPos >= 0 ? zeroPos : int(out.size()));
	*cursorOffset = shift(caret);
	*selectLength = firstPos >= 0 ? firstLen : 0;
	out.replace(QLatin1Char('\n'), QLatin1Char('\n') + indent);
	return out;
}

}

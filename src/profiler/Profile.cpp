#include "profiler/Profile.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

#include <functional>

Profile::Profile()
{
	ProfileNode root;
	root.name = QStringLiteral("all");
	m_nodes.append(root);
}

int Profile::child(int parent, const ProfileFrame &frame)
{
	// One node per function and call path: the same function called from two lines of its
	// caller is one box in the flame graph.
	for (int c : std::as_const(m_nodes[parent].children)) {
		const ProfileNode &n = m_nodes.at(c);
		if (n.name == frame.name && n.module == frame.module && n.file == frame.file) {
			return c;
		}
	}
	ProfileNode n;
	n.name = frame.name;
	n.module = frame.module;
	n.file = frame.file;
	n.line = frame.line;
	n.parent = parent;
	m_nodes.append(n);
	const int index = int(m_nodes.size()) - 1;
	m_nodes[parent].children.append(index);
	return index;
}

void Profile::addStack(const QList<ProfileFrame> &stack, qint64 weight)
{
	if (weight <= 0) {
		return;
	}
	int at = 0;
	m_nodes[0].total += weight;
	for (const ProfileFrame &frame : stack) {
		at = child(at, frame);
		m_nodes[at].total += weight;
	}
	m_nodes[at].self += weight;
}

QList<ProfileFunction> Profile::functions() const
{
	QHash<QString, ProfileFunction> byKey;
	QList<QString> order;
	QHash<QString, int> onPath; // functions on the path from the root, so recursion counts once
	std::function<void(int)> walk = [&](int index) {
		const ProfileNode &n = m_nodes.at(index);
		const QString key = n.name + QChar(0x1f) + n.module + QChar(0x1f) + n.file;
		auto it = byKey.find(key);
		if (it == byKey.end()) {
			it = byKey.insert(key, ProfileFunction { n.name, n.module, n.file, n.line, 0, 0 });
			order.append(key);
		}
		it->self += n.self;
		if (onPath.value(key) == 0) {
			it->total += n.total;
		}
		++onPath[key];
		for (int c : n.children) {
			walk(c);
		}
		--onPath[key];
	};
	for (int c : m_nodes.first().children) {
		walk(c);
	}
	QList<ProfileFunction> out;
	out.reserve(order.size());
	for (const QString &key : order) {
		out.append(byKey.value(key));
	}
	return out;
}

Profile Profile::fromSampleText(const QString &text)
{
	// "    + ! 9517 main  (in busy) + 64  [0x104d384a0]  busy.c:4": the count's column gives
	// the depth (two characters a level), each count includes the lines below it.
	static const QRegularExpression lineRe(QStringLiteral("^([ +!:|]*?)(\\d+) (.*)$"));
	static const QRegularExpression frameRe(QStringLiteral("^(.*?)  \\(in ([^)]*)\\)(?:.*\\]  (.+):(\\d+))?"));
	Profile p;
	const qsizetype start = text.indexOf(QLatin1String("Call graph:"));
	if (start < 0) {
		return p;
	}
	QList<int> path; // node index per depth
	int baseColumn = -1;
	for (const QString &line : text.mid(start).split(QLatin1Char('\n')).mid(1)) {
		if (line.trimmed().isEmpty()) {
			break; // the call graph ends at the first blank line
		}
		const QRegularExpressionMatch m = lineRe.match(line);
		if (!m.hasMatch()) {
			continue;
		}
		const int column = int(m.capturedLength(1));
		if (baseColumn < 0) {
			baseColumn = column;
		}
		const int depth = qMax(0, (column - baseColumn) / 2);
		const qint64 count = m.captured(2).toLongLong();
		ProfileFrame frame;
		const QString rest = m.captured(3);
		const QRegularExpressionMatch f = frameRe.match(rest);
		if (f.hasMatch()) {
			frame.name = f.captured(1).trimmed();
			frame.module = f.captured(2);
			frame.file = f.captured(3);
			frame.line = f.captured(4).toInt();
		} else {
			frame.name = rest.section(QRegularExpression(QStringLiteral("[: ]")), 0, 0); // a thread line: "Thread_42: Main Thread" and "Thread_42   DispatchQueue_1" are one thread
		}
		while (path.size() > depth) {
			path.removeLast();
		}
		const int parent = path.isEmpty() ? 0 : path.last();
		const int index = p.child(parent, frame);
		p.m_nodes[index].total += count;
		if (depth == 0) {
			p.m_nodes[0].total += count;
		}
		path.append(index);
	}
	for (ProfileNode &n : p.m_nodes) {
		qint64 below = 0;
		for (int c : n.children) {
			below += p.m_nodes.at(c).total;
		}
		n.self = qMax<qint64>(0, n.total - below);
	}
	p.m_nodes[0].self = 0;
	return p;
}

Profile Profile::fromPerfScript(const QString &text)
{
	// Blocks of "comm pid time: period event:" followed by indented "addr symbol+0x1f (dso)"
	// frames, innermost first, ended by a blank line.
	static const QRegularExpression frameRe(QStringLiteral("^\\s+[0-9a-fA-F]+\\s+(.+?)(?:\\+0x[0-9a-fA-F]+)?\\s+\\((.*)\\)\\s*$"));
	Profile p;
	QList<ProfileFrame> stack;
	const auto flush = [&] {
		if (!stack.isEmpty()) {
			std::reverse(stack.begin(), stack.end());
			p.addStack(stack, 1);
			stack.clear();
		}
	};
	for (const QString &line : text.split(QLatin1Char('\n'))) {
		if (line.trimmed().isEmpty()) {
			flush();
			continue;
		}
		if (!line.at(0).isSpace()) {
			flush(); // a new sample's header
			continue;
		}
		const QRegularExpressionMatch m = frameRe.match(line);
		if (m.hasMatch()) {
			ProfileFrame frame;
			frame.name = m.captured(1);
			frame.module = m.captured(2).section(QLatin1Char('/'), -1);
			stack.append(frame);
		}
	}
	flush();
	return p;
}

Profile Profile::fromPythonJson(const QByteArray &json, QString *error)
{
	Profile p;
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
	if (!doc.isObject()) {
		*error = parseError.errorString();
		return p;
	}
	for (const QJsonValue &entry : doc.object().value(QStringLiteral("stacks")).toArray()) {
		const QJsonArray pair = entry.toArray();
		QList<ProfileFrame> stack;
		for (const QJsonValue &f : pair.at(0).toArray()) {
			const QJsonArray a = f.toArray();
			stack.append(ProfileFrame { a.at(0).toString(), QString(), a.at(1).toString(), a.at(2).toInt() });
		}
		p.addStack(stack, pair.at(1).toInteger());
	}
	return p;
}

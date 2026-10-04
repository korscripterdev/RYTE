// Language features (completion, hover, definition, formatting, inline
// suggestions) from extension providers, in the same types as language servers.
#include "extensions/ExtensionManager.h"

#include <QDir>
#include <QJsonArray>
#include <QPointer>
#include <QTimer>

#include <memory>

namespace {

QJsonObject position(int line, int character)
{
	return QJsonObject { { "line", line }, { "character", character } };
}

LspTextEdit editFrom(const QJsonObject &range, const QString &text)
{
	LspTextEdit e;
	const QJsonObject start = range.value(QStringLiteral("start")).toObject();
	const QJsonObject end = range.value(QStringLiteral("end")).toObject();
	e.startLine = start.value(QStringLiteral("line")).toInt();
	e.startCharacter = start.value(QStringLiteral("character")).toInt();
	e.endLine = end.value(QStringLiteral("line")).toInt();
	e.endCharacter = end.value(QStringLiteral("character")).toInt();
	e.newText = text;
	return e;
}

// Calls every provider, then done() once with all answers (slow providers are dropped after a timeout).
void gather(ExtensionManager *manager, const QList<ExtensionProvider> &providers, const QJsonObject &params, int timeoutMs,
	std::function<void(const QList<QJsonValue> &)> done)
{
	if (providers.isEmpty()) {
		done({});
		return;
	}
	struct State {
		QList<QJsonValue> results;
		int remaining = 0;
		bool finished = false;
	};
	auto state = std::make_shared<State>();
	state->remaining = int(providers.size());
	const auto finish = [state, done] {
		if (!state->finished) {
			state->finished = true;
			done(state->results);
		}
	};
	for (const ExtensionProvider &p : providers) {
		manager->provide(p, params, [state, finish](const QJsonValue &result, const QString &error) {
			if (state->finished) {
				return;
			}
			if (error.isEmpty() && !result.isNull() && !result.isUndefined()) {
				state->results << result;
			}
			if (--state->remaining == 0) {
				finish();
			}
		});
	}
	QTimer::singleShot(timeoutMs, manager, finish);
}

QJsonObject baseParams(const QString &path, const QString &languageId, int line, int character)
{
	return QJsonObject { { "path", QDir::toNativeSeparators(path) }, { "languageId", languageId }, { "position", position(line, character) } };
}

} // namespace

bool ExtensionManager::hasProviders(const QString &kind, const QString &languageId) const
{
	return !providers(kind, languageId).isEmpty();
}

void ExtensionManager::completions(const QString &path, const QString &languageId, int line, int character, const QString &triggerCharacter,
	std::function<void(QList<LspCompletionItem>, bool)> done)
{
	QJsonObject params = baseParams(path, languageId, line, character);
	params.insert(QStringLiteral("triggerCharacter"), triggerCharacter);
	QList<ExtensionProvider> list;
	for (const ExtensionProvider &p : providers(QStringLiteral("completion"), languageId)) {
		// A trigger character only asks the providers that registered it.
		if (triggerCharacter.isEmpty() || p.triggerCharacters.contains(triggerCharacter)) {
			list << p;
		}
	}
	gather(this, list, params, 2500, [done](const QList<QJsonValue> &results) {
		QList<LspCompletionItem> items;
		bool incomplete = false;
		for (const QJsonValue &r : results) {
			const QJsonObject o = r.toObject();
			incomplete = incomplete || o.value(QStringLiteral("incomplete")).toBool();
			for (const QJsonValue &v : o.value(QStringLiteral("items")).toArray()) {
				const QJsonObject x = v.toObject();
				LspCompletionItem item;
				item.label = x.value(QStringLiteral("label")).toString();
				item.kind = x.value(QStringLiteral("kind")).toInt(1);
				item.detail = x.value(QStringLiteral("detail")).toString();
				item.documentation = x.value(QStringLiteral("documentation")).toString();
				item.insertText = x.value(QStringLiteral("insertText")).toString();
				item.isSnippet = x.value(QStringLiteral("isSnippet")).toBool();
				item.filterText = x.value(QStringLiteral("filterText")).toString();
				item.sortText = x.value(QStringLiteral("sortText")).toString();
				item.preselect = x.value(QStringLiteral("preselect")).toBool();
				for (const QJsonValue &c : x.value(QStringLiteral("commitCharacters")).toArray()) {
					item.commitCharacters << c.toString();
				}
				if (x.value(QStringLiteral("range")).isObject()) {
					item.hasEdit = true;
					item.edit = editFrom(x.value(QStringLiteral("range")).toObject(), item.insertText);
				}
				if (!item.label.isEmpty()) {
					items << item;
				}
			}
		}
		done(items, incomplete);
	});
}

void ExtensionManager::hover(const QString &path, const QString &languageId, int line, int character, std::function<void(QString)> done)
{
	gather(this, providers(QStringLiteral("hover"), languageId), baseParams(path, languageId, line, character), 2500,
		[done](const QList<QJsonValue> &results) {
			QStringList parts;
			for (const QJsonValue &r : results) {
				const QString text = r.toObject().value(QStringLiteral("contents")).toString().trimmed();
				if (!text.isEmpty()) {
					parts << text;
				}
			}
			done(parts.join(QStringLiteral("\n\n")));
		});
}

void ExtensionManager::definitions(const QString &path, const QString &languageId, int line, int character, std::function<void(QList<LspLocation>)> done)
{
	gather(this, providers(QStringLiteral("definition"), languageId), baseParams(path, languageId, line, character), 4000,
		[done](const QList<QJsonValue> &results) {
			QList<LspLocation> locations;
			for (const QJsonValue &r : results) {
				for (const QJsonValue &v : r.toArray()) {
					const QJsonObject o = v.toObject();
					LspLocation l;
					l.path = QDir::fromNativeSeparators(o.value(QStringLiteral("path")).toString());
					l.line = l.endLine = o.value(QStringLiteral("line")).toInt();
					l.character = l.endCharacter = o.value(QStringLiteral("character")).toInt();
					if (!l.path.isEmpty()) {
						locations << l;
					}
				}
			}
			done(locations);
		});
}

void ExtensionManager::formatting(const QString &path, const QString &languageId, int tabSize, bool insertSpaces, std::function<void(QList<LspTextEdit>)> done)
{
	QJsonObject params = baseParams(path, languageId, 0, 0);
	params.insert(QStringLiteral("tabSize"), tabSize);
	params.insert(QStringLiteral("insertSpaces"), insertSpaces);
	// One formatter: the first registered.
	QList<ExtensionProvider> list = providers(QStringLiteral("formatting"), languageId);
	if (list.size() > 1) {
		list = list.mid(0, 1);
	}
	gather(this, list, params, 8000, [done](const QList<QJsonValue> &results) {
		QList<LspTextEdit> edits;
		for (const QJsonValue &r : results) {
			for (const QJsonValue &v : r.toArray()) {
				const QJsonObject o = v.toObject();
				edits << editFrom(o.value(QStringLiteral("range")).toObject(), o.value(QStringLiteral("newText")).toString());
			}
		}
		done(edits);
	});
}

void ExtensionManager::inlineCompletions(const QString &path, const QString &languageId, int line, int character, bool explicitRequest,
	std::function<void(QList<LspInlineCompletion>)> done)
{
	QJsonObject params = baseParams(path, languageId, line, character);
	params.insert(QStringLiteral("explicit"), explicitRequest);
	gather(this, providers(QStringLiteral("inlineCompletion"), languageId), params, 3000, [done](const QList<QJsonValue> &results) {
		QList<LspInlineCompletion> out;
		for (const QJsonValue &r : results) {
			for (const QJsonValue &v : r.toArray()) {
				const QJsonObject o = v.toObject();
				LspInlineCompletion c;
				c.text = o.value(QStringLiteral("text")).toString();
				if (o.value(QStringLiteral("range")).isObject()) {
					c.hasRange = true;
					c.range = editFrom(o.value(QStringLiteral("range")).toObject(), QString());
				}
				if (!c.text.isEmpty()) {
					out << c;
				}
			}
		}
		done(out);
	});
}

// Extensions and the Studio editors: ryte.studio.* requests, spreadsheet functions written in
// JavaScript, extension tools (processors) and change events. Every editor that implements
// Scriptable takes part (documents, sheets, slides, 3D, CAD, sound, video, game scenes).
#include "ui/MainWindow.h"

#include "extensions/ExtensionHost.h"
#include "extensions/ExtensionManager.h"
#include "media/video/VideoEditor.h"
#include "office/document/DocumentEditor.h"
#include "office/cad/DrawingEditor.h"
#include "office/common/EditorKit.h"
#include "office/model3d/Scene3D.h"
#include "office/common/Scriptable.h"
#include "office/sheet/SheetEditor.h"
#include "office/slides/SlideEditor.h"
#include "office/sheet/Workbook.h"
#include "studio/game/SceneEditor.h"
#include "ui/Toast.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>

namespace {

struct Processor {
	QString id, extension, kind, title;
};

QList<Processor> &processors()
{
	static QList<Processor> list;
	return list;
}

QHash<QString, QString> &extensionCss()
{
	static QHash<QString, QString> css;
	return css;
}

// Answers of JavaScript sheet functions, by name and arguments; asked once, then cached.
QHash<QString, Sheets::Value> &sheetCache()
{
	static QHash<QString, Sheets::Value> cache;
	return cache;
}
QSet<QString> &sheetPending()
{
	static QSet<QString> pending;
	return pending;
}
QHash<QString, QString> &sheetOwners() // function name -> extension id
{
	static QHash<QString, QString> owners;
	return owners;
}

bool extensionActive(const QString &id)
{
	const ExtensionInfo *e = ExtensionManager::instance().find(id);
	return e && e->active;
}

void forgetSheetFunction(const QString &name)
{
	Sheets::unregisterFunction(name);
	sheetOwners().remove(name);
	for (auto it = sheetCache().begin(); it != sheetCache().end();) {
		it = it.key().startsWith(name + QLatin1Char('[')) ? sheetCache().erase(it) : std::next(it);
	}
}

QJsonValue toJson(const Sheets::Value &v)
{
	switch (v.type) {
	case Sheets::Value::Number: return v.number;
	case Sheets::Value::Bool: return v.number != 0;
	case Sheets::Value::Text: return v.text;
	case Sheets::Value::Error: return v.text;
	default: return QJsonValue();
	}
}

Sheets::Value fromJson(const QJsonValue &j)
{
	if (j.isDouble()) return Sheets::Value::num(j.toDouble());
	if (j.isBool()) return Sheets::Value::boolean(j.toBool());
	if (j.isString()) return j.toString().startsWith(QLatin1Char('#')) ? Sheets::Value::error(j.toString()) : Sheets::Value::str(j.toString());
	if (j.isNull() || j.isUndefined()) return Sheets::Value();
	return Sheets::Value::str(QString::fromUtf8(QJsonDocument(j.toObject()).toJson(QJsonDocument::Compact)));
}

} // namespace

bool MainWindow::handleStudioRequest(const QString &method, const QJsonObject &params, const ExtensionReply &reply)
{
	const auto ok = [&reply](const QJsonValue &v = QJsonValue()) {
		if (reply) reply(v, QString());
		return true;
	};
	const auto fail = [&reply](const QString &error) {
		if (reply) reply(QJsonValue(), error);
		return true;
	};
	const QString ext = params.value(QStringLiteral("extension")).toString();
	EditorTab *tab = currentTab();
	auto *scriptable = dynamic_cast<Scriptable *>(tab);
	if (method == QLatin1String("ryte/studio/info")) {
		return ok(QJsonObject { { "studio", studioOf(tab) }, { "kind", scriptable ? scriptable->scriptKind() : QString() },
			{ "path", tab ? tab->filePath() : QString() }, { "editable", scriptable != nullptr } });
	}
	if (method == QLatin1String("ryte/studio/state")) {
		if (!scriptable) return fail(tr("The active editor is not a Studio editor"));
		return ok(scriptable->scriptState(params.value(QStringLiteral("query")).toObject()));
	}
	if (method == QLatin1String("ryte/studio/apply")) {
		if (!scriptable) return fail(tr("The active editor is not a Studio editor"));
		QJsonObject result;
		QString error;
		if (!scriptable->scriptApply(QJsonObject { { "operations", params.value(QStringLiteral("operations")).toArray() } }, &result, &error)) {
			return fail(error);
		}
		return ok(result);
	}
	if (method == QLatin1String("ryte/studio/switch")) {
		switchStudio(params.value(QStringLiteral("studio")).toString());
		return ok();
	}
	if (method == QLatin1String("ryte/studio/open")) {
		EditorTab *opened = openFile(params.value(QStringLiteral("path")).toString());
		return opened ? ok(true) : fail(tr("Could not open the file"));
	}
	if (method == QLatin1String("ryte/studio/create")) {
		const QString kind = params.value(QStringLiteral("kind")).toString(), path = params.value(QStringLiteral("path")).toString();
		if (path.isEmpty() || QFileInfo::exists(path)) return fail(tr("Give a path for a file that does not exist yet"));
		QString error;
		bool done = false;
		if (kind == QLatin1String("document")) done = DocumentEditor::createEmpty(path, &error);
		else if (kind == QLatin1String("sheet")) done = SheetEditor::createEmpty(path, &error);
		else if (kind == QLatin1String("slides")) done = SlideEditor::createEmpty(path, &error);
		else if (kind == QLatin1String("drawing")) done = DrawingEditor::createEmpty(path, &error);
		else if (kind == QLatin1String("video")) done = VideoEditor::createEmpty(path, &error);
		else if (kind == QLatin1String("scene")) done = SceneEditor::createEmpty(path, &error);
		else if (kind == QLatin1String("model3d")) done = Scene3D::save(path, Scene3D::Scene(), &error);
		else return fail(tr("Unknown kind \"%1\"").arg(kind));
		if (!done) return fail(error);
		openFile(path);
		return ok(true);
	}
	if (method == QLatin1String("ryte/studio/sheetFunction/register")) {
		const QString name = params.value(QStringLiteral("name")).toString().toUpper();
		static const QRegularExpression valid(QStringLiteral("^[A-Z][A-Z0-9_.]{0,63}$"));
		if (!valid.match(name).hasMatch()) return fail(tr("A function name is letters, digits, _ and ."));
		if (sheetOwners().contains(name) && sheetOwners().value(name) != ext) {
			return fail(tr("=%1() belongs to another extension").arg(name));
		}
		if (!sheetOwners().contains(name) && Sheets::functionNames().contains(name)) {
			return fail(tr("=%1() is a built-in function").arg(name));
		}
		forgetSheetFunction(name); // a new version: old answers go
		sheetOwners().insert(name, ext);
		QPointer<MainWindow> self(this);
		Sheets::registerFunction(name, [self, name](const QList<Sheets::Value> &args) -> Sheets::Value {
			QJsonArray jsonArgs;
			for (const Sheets::Value &a : args) jsonArgs.append(toJson(a));
			const QString key = name + QString::fromUtf8(QJsonDocument(jsonArgs).toJson(QJsonDocument::Compact));
			auto it = sheetCache().constFind(key);
			if (it != sheetCache().cend()) return it.value();
			if (!sheetPending().contains(key)) {
				sheetPending().insert(key);
				ExtensionManager::instance().host()->request(QStringLiteral("studio/sheetFunction/call"), QJsonObject { { "name", name }, { "args", jsonArgs } },
					[self, key](const QJsonValue &result, const QString &error) {
						sheetPending().remove(key);
						const QJsonObject r = result.toObject();
						sheetCache().insert(key, !error.isEmpty() || r.contains(QStringLiteral("error")) ? Sheets::Value::error(QStringLiteral("#EXT!")) : fromJson(r.value(QStringLiteral("value"))));
						if (!self) return;
						// Every open sheet recalculates with the new answer.
						for (EditorTab *t : self->allTabs()) {
							if (auto *sheet = qobject_cast<SheetEditor *>(t)) sheet->recalculateNow();
						}
					});
			}
			return Sheets::Value::error(QStringLiteral("#BUSY!"));
		});
		return ok();
	}
	if (method == QLatin1String("ryte/studio/sheetFunction/unregister")) {
		const QString name = params.value(QStringLiteral("name")).toString().toUpper();
		if (sheetOwners().value(name) == ext) forgetSheetFunction(name);
		return ok();
	}
	if (method == QLatin1String("ryte/studio/processor/register")) {
		processors().removeIf([&](const Processor &p) { return p.id == params.value(QStringLiteral("id")).toString(); });
		processors() << Processor { params.value(QStringLiteral("id")).toString(), ext, params.value(QStringLiteral("kind")).toString(),
			params.value(QStringLiteral("title")).toString() };
		return ok();
	}
	if (method == QLatin1String("ryte/studio/processor/unregister")) {
		processors().removeIf([&](const Processor &p) { return p.id == params.value(QStringLiteral("id")).toString(); });
		return ok();
	}
	if (method == QLatin1String("ryte/studio/styleSheet")) {
		const QString css = params.value(QStringLiteral("css")).toString();
		if (css.isEmpty()) extensionCss().remove(ext); else extensionCss().insert(ext, css);
		QStringList all;
		for (auto it = extensionCss().cbegin(); it != extensionCss().cend(); ++it) all << QStringLiteral("/* %1 */\n%2").arg(it.key(), it.value());
		setStyleSheet(all.join(QLatin1Char('\n'))); // over the theme, for this window
		return ok();
	}
	if (method == QLatin1String("ryte/studio/windowTitle")) {
		const QString title = params.value(QStringLiteral("title")).toString();
		setWindowTitle(title.isEmpty() ? QStringLiteral("RYTE") : title + QStringLiteral(" — RYTE"));
		return ok();
	}
	return false;
}

void MainWindow::applyExtensionStyleSheets()
{
	QStringList all;
	for (auto it = extensionCss().cbegin(); it != extensionCss().cend(); ++it) all << QStringLiteral("/* %1 */\n%2").arg(it.key(), it.value());
	setStyleSheet(all.join(QLatin1Char('\n'))); // over the theme, for this window
}

// An extension stopped (disabled, removed, the host restarted): what it added to the Studios goes.
void MainWindow::pruneStudioExtensions()
{
	processors().removeIf([](const Processor &p) { return !extensionActive(p.extension); });
	bool cssChanged = false;
	for (auto it = extensionCss().begin(); it != extensionCss().end();) {
		if (extensionActive(it.key())) {
			++it;
		} else {
			it = extensionCss().erase(it);
			cssChanged = true;
		}
	}
	if (cssChanged) applyExtensionStyleSheets();
	for (const QString &name : sheetOwners().keys()) {
		if (!extensionActive(sheetOwners().value(name))) forgetSheetFunction(name);
	}
}

void MainWindow::notifyStudioChanged(EditorTab *tab)
{
	auto *s = dynamic_cast<Scriptable *>(tab);
	if (!s || !ExtensionManager::instance().host()) return;
	ExtensionManager::instance().host()->request(QStringLiteral("studio/changed"),
		QJsonObject { { "kind", s->scriptKind() }, { "path", tab->filePath() }, { "modified", tab->isModified() }, { "studio", studioOf(tab) } });
}

void MainWindow::runStudioExtensionTool()
{
	EditorTab *tab = currentTab();
	auto *s = dynamic_cast<Scriptable *>(tab);
	if (!s) {
		notify(tr("Open a document, sheet, slides, 3D, CAD, sound, video or game scene first"), Toast::Warning);
		return;
	}
	QList<Processor> usable;
	pruneStudioExtensions();
	for (const Processor &p : processors()) {
		if (p.kind == s->scriptKind() || p.kind == QLatin1String("*")) usable << p;
	}
	if (usable.isEmpty()) {
		notify(tr("No extension offers a tool for this kind of editor"), Toast::Info);
		return;
	}
	QStringList titles;
	for (const Processor &p : usable) titles << QStringLiteral("%1 (%2)").arg(p.title, p.extension);
	const int i = EditorKit::askChoice(this, tr("Extension Tool"), tr("Tool"), titles);
	if (i < 0) return;
	QPointer<EditorTab> target(tab);
	ExtensionManager::instance().host()->request(QStringLiteral("studio/processor/run"), QJsonObject { { "id", usable[i].id }, { "state", s->scriptState({}) } },
		[this, target](const QJsonValue &result, const QString &error) {
			if (!error.isEmpty()) {
				notify(tr("The extension tool failed: %1").arg(error), Toast::Error);
				return;
			}
			if (!target || result.isNull() || result.isUndefined()) return;
			auto *s2 = dynamic_cast<Scriptable *>(target.data());
			const QJsonArray ops = result.isArray() ? result.toArray() : result.toObject().value(QStringLiteral("operations")).toArray();
			QJsonObject out;
			QString err;
			if (!s2 || !s2->scriptApply(QJsonObject { { "operations", ops } }, &out, &err)) {
				notify(tr("The extension tool's changes were not applied: %1").arg(err), Toast::Error);
			}
		});
}

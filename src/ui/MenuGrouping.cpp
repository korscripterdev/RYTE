#include "ui/MenuGrouping.h"

#include <QAction>
#include <QHash>
#include <QMenu>
#include <QRegularExpression>

namespace {

constexpr char kTitleProperty[] = "commandTitle";
// "Dev Container: Rebuild" has a prefix; "Note: the file is read-only" in a sentence does not.
constexpr int kMaxPrefixLength = 32;

// "파일(&F)" → "파일", "&File" → "File".
QString plainName(QString text)
{
	static const QRegularExpression mnemonic(QStringLiteral("\\s*\\(&.\\)"));
	return text.remove(mnemonic).remove(QLatin1Char('&')).trimmed();
}

// "Docker: Open Containers\tCtrl+D" → "Docker", "Open Containers\tCtrl+D".
bool splitPrefix(const QString &text, QString *prefix, QString *rest)
{
	const QString label = text.section(QLatin1Char('\t'), 0, 0);
	const qsizetype colon = label.indexOf(QStringLiteral(": "));
	if (colon <= 0 || colon > kMaxPrefixLength) {
		return false;
	}
	const QString name = label.mid(colon + 2).trimmed();
	if (name.isEmpty()) {
		return false;
	}
	*prefix = plainName(label.left(colon));
	*rest = name + text.mid(label.size());
	return !prefix->isEmpty();
}

void shorten(QAction *action, const QString &rest)
{
	if (!action->property(kTitleProperty).isValid()) {
		action->setProperty(kTitleProperty, action->text());
	}
	action->setText(rest);
}

} // namespace

namespace MenuGrouping {

QString title(const QAction *action)
{
	const QVariant full = action->property(kTitleProperty);
	return full.isValid() ? full.toString() : action->text();
}

void groupByPrefix(QMenu *menu, int minItems)
{
	const QList<QAction *> actions = menu->actions();
	QHash<QString, QList<QAction *>> byPrefix;
	QStringList order;
	QHash<QString, QMenu *> submenus;
	for (QAction *a : actions) {
		if (QMenu *sub = a->menu()) {
			groupByPrefix(sub, minItems);
			submenus.insert(plainName(a->text()), sub);
			continue;
		}
		QString prefix, rest;
		if (a->isSeparator() || !splitPrefix(a->text(), &prefix, &rest)) {
			continue;
		}
		if (!byPrefix.contains(prefix)) {
			order << prefix;
		}
		byPrefix[prefix] << a;
	}

	const QString menuName = plainName(menu->title());
	for (const QString &prefix : std::as_const(order)) {
		const QList<QAction *> &items = byPrefix[prefix];
		if (items.size() < minItems) {
			continue;
		}
		if (prefix.compare(menuName, Qt::CaseInsensitive) == 0) {
			for (QAction *a : items) {
				QString p, rest;
				splitPrefix(a->text(), &p, &rest);
				shorten(a, rest);
			}
			continue;
		}
		QMenu *sub = submenus.value(prefix);
		if (!sub) {
			sub = new QMenu(prefix, menu);
			menu->insertMenu(items.first(), sub);
			submenus.insert(prefix, sub);
		}
		for (QAction *a : items) {
			QString p, rest;
			splitPrefix(a->text(), &p, &rest);
			menu->removeAction(a);
			shorten(a, rest);
			sub->addAction(a);
		}
	}
}

} // namespace MenuGrouping

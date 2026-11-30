#pragma once

// Helpers the Command System's files share: the inspect overlay, reaching widgets inside RYTE's windows,
// reading and typing into them, and small value parsers. Internal to src/ui/CommandSystem*.cpp.

#include <QKeySequence>
#include <QList>
#include <QPair>
#include <QRect>
#include <QStandardPaths>
#include <QString>
#include <QWidget>

#include <functional>

namespace CommandGui {

// Numbers over the elements GUI.INSPECT found; transparent to the mouse, painted only when asked.
class InspectOverlay : public QWidget
{
public:
	InspectOverlay(QWidget *window, std::function<QList<QPair<int, QRect>>()> items);
	void flash(const QRect &global);

protected:
	void paintEvent(QPaintEvent *) override;

private:
	std::function<QList<QPair<int, QRect>>()> m_items;
	QRect m_flash;
};

QString stateDir(QStandardPaths::StandardLocation where); // made if missing
bool isSecretArg(const QString &key);                      // a key, token or password, kept out of the log
QKeySequence keySequence(QString text);                    // also ENTER, ESC, CMD
QWidget *topWindowAt(const QPoint &global);                // the widget there, in RYTE's windows only
QString widgetText(QWidget *w);
QString kindOf(QWidget *w);                                // the typed handling an element gets, or empty
void commitText(QWidget *target, const QString &text);    // as an input method would
QString valueText(const QString &settingKey);
bool truthy(const QString &value);                         // true, on, 1, yes
const QStringList &dottedCommands();                       // builtins whose first argument can follow a dot

}

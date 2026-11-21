#pragma once

#include "studio/ui/UiDocument.h"

#include <QObject>
#include <QString>
#include <QVariant>

class QWidget;

// Runs a Dev Studio UI design (.ryui) as a real window: every element becomes a widget, links
// open the other screens, and the design's JavaScript (the app script and each element's click
// script) runs with an `app` object. The window takes the design's frame settings: the normal
// system frame, or a frameless window with its own title bar, border colour and width, rounded
// corners, resizing, staying on top and opacity.
namespace AppRunner {

// Opens the app in a new window; returns it (it deletes itself when closed).
QWidget *run(const UiDocument::Document &doc, const QString &folder, QString *error);
bool available(); // built with the JavaScript engine (scripts are skipped without it)

} // namespace AppRunner

// What scripts call: app.text("name"), app.setText("name", "Hi"), app.value("input"),
// app.show/hide("name"), app.setColor / setBackground("name", "#ff0000"), app.navigate("screen"),
// app.message("text"), app.setTitle("t"), app.close(), app.vars (an object kept between screens),
// app.log(...).
class AppApi : public QObject
{
	Q_OBJECT

public:
	explicit AppApi(QObject *parent) : QObject(parent) { }
	Q_INVOKABLE QString text(const QString &name) const;
	Q_INVOKABLE void setText(const QString &name, const QString &text);
	Q_INVOKABLE QString value(const QString &name) const;
	Q_INVOKABLE void show(const QString &name);
	Q_INVOKABLE void hide(const QString &name);
	Q_INVOKABLE void setColor(const QString &name, const QString &color);
	Q_INVOKABLE void setBackground(const QString &name, const QString &color);
	Q_INVOKABLE void navigate(const QString &screen);
	Q_INVOKABLE void message(const QString &text);
	Q_INVOKABLE void setTitle(const QString &title);
	Q_INVOKABLE void close();
	Q_INVOKABLE void log(const QString &text);

	std::function<QWidget *(const QString &)> find;
	std::function<void(const QString &)> onNavigate;
	std::function<void()> onClose;
	std::function<void(const QString &)> onTitle;
	QWidget *window = nullptr;
};

#include "ui/CommandSystemGui.h"
#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include "core/Settings.h"
#include "theme/ThemeManager.h"
#include "ui/MainWindowPanels.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QInputMethodEvent>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QSplitterHandle>
#include <QStandardPaths>
#include <QTabBar>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QRegularExpression>

#include <algorithm>
#include <functional>
#include <tuple>

namespace CommandGui {

InspectOverlay::InspectOverlay(QWidget *window, std::function<QList<QPair<int, QRect>>()> items)
	: QWidget(window)
	, m_items(std::move(items))
{
	setObjectName(QStringLiteral("CommandInspectOverlay"));
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setAttribute(Qt::WA_NoSystemBackground);
	setFocusPolicy(Qt::NoFocus);
	setGeometry(window->rect());
	raise();
	show();
}

void InspectOverlay::flash(const QRect &global)
{
	m_flash = global;
	update();
	QTimer::singleShot(1500, this, [this] {
		m_flash = QRect();
		update();
	});
}

void InspectOverlay::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	const Theme &t = RYTE_THEME.theme();
	QFont f = font();
	f.setPixelSize(10);
	f.setBold(true);
	p.setFont(f);
	const QFontMetrics fm(f);
	for (const auto &[number, global] : m_items()) {
		const QRect r(mapFromGlobal(global.topLeft()), global.size());
		if (!rect().intersects(r)) {
			continue;
		}
		const QString label = QString::number(number);
		const QRect badge(r.topLeft(), QSize(fm.horizontalAdvance(label) + 6, fm.height() + 2));
		p.setPen(Qt::NoPen);
		p.setBrush(t.color("accent"));
		p.drawRoundedRect(badge, 3, 3);
		p.setPen(t.color("accentText"));
		p.drawText(badge, Qt::AlignCenter, label);
	}
	if (!m_flash.isNull()) {
		p.setPen(QPen(t.color("warning"), 2));
		p.setBrush(Qt::NoBrush);
		p.drawRect(QRect(mapFromGlobal(m_flash.topLeft()), m_flash.size()).adjusted(1, 1, -1, -1));
	}
}

// Numbers over the elements GUI.INSPECT found; transparent to the mouse, painted only when asked.


QString stateDir(QStandardPaths::StandardLocation where)
{
	const QString dir = QStandardPaths::writableLocation(where);
	QDir().mkpath(dir);
	return dir;
}

bool isSecretArg(const QString &key)
{
	static const QStringList words { QStringLiteral("password"), QStringLiteral("token"), QStringLiteral("secret"), QStringLiteral("key"), QStringLiteral("apikey") };
	return std::any_of(words.cbegin(), words.cend(), [&key](const QString &w) { return key.contains(w, Qt::CaseInsensitive); });
}

// What a QKeySequence string means, accepting the names people type: ENTER, ESC, CTRL+S.
QKeySequence keySequence(QString text)
{
	text.replace(QRegularExpression(QStringLiteral("\\bENTER\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("Return"));
	text.replace(QRegularExpression(QStringLiteral("\\bESC\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("Escape"));
	text.replace(QRegularExpression(QStringLiteral("\\bCMD\\b"), QRegularExpression::CaseInsensitiveOption), QStringLiteral("Ctrl"));
	return QKeySequence::fromString(text, QKeySequence::PortableText);
}

QWidget *topWindowAt(const QPoint &global)
{
	QList<QWidget *> order;
	if (QWidget *popup = QApplication::activePopupWidget()) {
		order << popup;
	}
	if (QWidget *modal = QApplication::activeModalWidget()) {
		order << modal;
	}
	if (QWidget *active = QApplication::activeWindow()) {
		order << active;
	}
	const QList<QWidget *> tops = QApplication::topLevelWidgets();
	for (auto it = tops.crbegin(); it != tops.crend(); ++it) {
		order << *it;
	}
	for (QWidget *w : std::as_const(order)) {
		if (w->isVisible() && w->isWindow() && QRect(w->mapToGlobal(QPoint()), w->size()).contains(global)) {
			QWidget *child = w->childAt(w->mapFromGlobal(global));
			return child ? child : w;
		}
	}
	return nullptr;
}

QString widgetText(QWidget *w)
{
	if (auto *b = qobject_cast<QAbstractButton *>(w)) {
		return b->text();
	}
	if (auto *l = qobject_cast<QLineEdit *>(w)) {
		return l->echoMode() == QLineEdit::Normal ? l->text() : QStringLiteral("•••");
	}
	if (auto *c = qobject_cast<QComboBox *>(w)) {
		return c->currentText();
	}
	if (auto *l = qobject_cast<QLabel *>(w)) {
		return l->text();
	}
	return QString();
}

// The typed handling an element gets beyond focus and the pointer.
QString kindOf(QWidget *w)
{
	if (qobject_cast<QAbstractButton *>(w)) {
		return QStringLiteral("button");
	}
	if (qobject_cast<QLineEdit *>(w)) {
		return QStringLiteral("text");
	}
	if (qobject_cast<QAbstractSpinBox *>(w)) {
		return QStringLiteral("number");
	}
	if (qobject_cast<QComboBox *>(w)) {
		return QStringLiteral("choice");
	}
	if (qobject_cast<QAbstractSlider *>(w)) {
		return QStringLiteral("slider");
	}
	if (qobject_cast<QAbstractItemView *>(w)) {
		return QStringLiteral("list");
	}
	if (qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QTextEdit *>(w)) {
		return QStringLiteral("document");
	}
	if (qobject_cast<QSplitterHandle *>(w)) {
		return QStringLiteral("splitter");
	}
	if (qobject_cast<QTabBar *>(w) || qobject_cast<QTabWidget *>(w)) {
		return QStringLiteral("tabs");
	}
	return QString();
}

void commitText(QWidget *target, const QString &text)
{
	if (target->testAttribute(Qt::WA_InputMethodEnabled)) {
		QInputMethodEvent event;
		event.setCommitString(text);
		QApplication::sendEvent(target, &event);
		return;
	}
	for (const QChar ch : text) {
		QKeyEvent press(QEvent::KeyPress, ch == QLatin1Char('\n') ? Qt::Key_Return : ch.toUpper().unicode(), Qt::NoModifier, QString(ch));
		QApplication::sendEvent(target, &press);
	}
}

QString valueText(const QString &key)
{
	const QVariant v = Settings::value(key);
	if (v.typeId() == QMetaType::QVariantList || v.typeId() == QMetaType::QStringList || v.typeId() == QMetaType::QVariantMap) {
		return QString::fromUtf8(QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact));
	}
	return v.toString();
}

bool truthy(const QString &value)
{
	return QStringList { QStringLiteral("true"), QStringLiteral("on"), QStringLiteral("1"), QStringLiteral("yes") }.contains(value.toLower());
}

const QStringList &dottedCommands()
{
	static const QStringList names { QStringLiteral("HELP"), QStringLiteral("CLICK"), QStringLiteral("GUIOPEN"), QStringLiteral("GUICLOSE"),
	QStringLiteral("STUDIO.SWITCH"), QStringLiteral("LIST"), QStringLiteral("FOCUS"), QStringLiteral("SCROLL"), QStringLiteral("GUI.INSPECT"),
	QStringLiteral("SYSTEM.COVERAGE"), QStringLiteral("CONSOLE"), QStringLiteral("ON.ERROR") };
	return names;
}

}

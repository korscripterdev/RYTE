#include "ui/ImeText.h"

#include <QAbstractSpinBox>
#include <QInputMethodEvent>
#include <QLineEdit>

namespace {

const char *kComposing = "ryteComposing";

} // namespace

QString ImeText::liveText(const QLineEdit *edit)
{
	QString text = edit->text();
	const QString composing = edit->property(kComposing).toString();
	if (!composing.isEmpty()) {
		text.insert(qBound(0, edit->cursorPosition(), int(text.size())), composing);
	}
	return text;
}

bool ImeText::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() != QEvent::InputMethod) {
		return QObject::eventFilter(watched, event);
	}
	auto *edit = qobject_cast<QLineEdit *>(watched);
	// Number boxes and validated fields must only ever see real text.
	if (!edit || edit->validator() || !edit->inputMask().isEmpty() || qobject_cast<QAbstractSpinBox *>(edit->parentWidget())) {
		return QObject::eventFilter(watched, event);
	}
	const QString before = edit->property(kComposing).toString();
	const QString composing = static_cast<QInputMethodEvent *>(event)->preeditString();
	// Cleared first: a committed syllable makes QLineEdit emit textChanged itself, and its
	// handlers must not see that syllable twice.
	edit->setProperty(kComposing, QString());
	edit->event(event);
	edit->setProperty(kComposing, composing);
	if (!composing.isEmpty() || !before.isEmpty()) {
		emit edit->textChanged(liveText(edit));
	}
	return true;
}

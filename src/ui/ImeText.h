#pragma once

#include <QObject>

class QLineEdit;

// Search and filter boxes react as you type, but with Korean (or any input method) the
// syllable being composed is not part of QLineEdit::text() until it is finished, so "한글"
// searched for "한" until the next key. This application-wide filter re-emits textChanged
// with the composed text included, and liveText() returns it.
class ImeText : public QObject
{
	Q_OBJECT

public:
	using QObject::QObject;

	// The field's text with the syllable being composed inserted at the cursor.
	static QString liveText(const QLineEdit *edit);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
};

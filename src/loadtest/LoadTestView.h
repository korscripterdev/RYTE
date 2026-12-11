#pragma once

#include "editor/EditorTab.h"
#include "loadtest/LoadTest.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

namespace LoadTest { class Chart; }

// Load test: a request, how many users send it at once and for how long; requests and errors
// per second drawn live, then response-time percentiles and status codes.
class LoadTestView : public EditorTab
{
	Q_OBJECT

public:
	explicit LoadTestView(QWidget *parent = nullptr);
	QString title() const override { return tr("Load Test"); }
	QString iconName() const override { return QStringLiteral("gauge"); }

private:
	void startOrStop();
	void second(const LoadTest::Second &s, int elapsed);
	void finished(const LoadTest::Summary &summary);

	LoadTest::Runner *m_runner;
	QComboBox *m_method;
	QLineEdit *m_url;
	QPlainTextEdit *m_headers;
	QPlainTextEdit *m_body;
	QSpinBox *m_users;
	QSpinBox *m_seconds;
	QPushButton *m_start;
	QLabel *m_live;
	QLabel *m_result;
	LoadTest::Chart *m_chart;
	int m_total = 0;
	int m_errors = 0;
};

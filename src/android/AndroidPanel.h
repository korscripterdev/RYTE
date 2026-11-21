#pragma once

#include "android/Adb.h"
#include "editor/EditorTab.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProcess;
class QToolButton;

// Android › Devices and Logcat: the connected devices and emulators, a live, filtered logcat,
// installing an APK and taking a screenshot. Everything runs adb; nothing runs without it.
class AndroidPanel : public EditorTab
{
	Q_OBJECT

public:
	explicit AndroidPanel(QWidget *parent = nullptr);
	~AndroidPanel() override;
	QString title() const override { return tr("Android"); }
	QString iconName() const override { return QStringLiteral("terminal"); }
	void reload() override { refreshDevices(); }

signals:
	void openFileRequested(const QString &path);

private:
	void refreshDevices();
	void toggleLogcat();
	void appendLines(const QByteArray &data);
	void refilter();
	void installApk();
	void screenshot();
	QString serial() const;
	QStringList adbArgs(const QStringList &args) const; // with -s <serial>

	QString m_adb;
	QComboBox *m_devices;
	QComboBox *m_level;
	QLineEdit *m_filter;
	QToolButton *m_logButton;
	QPlainTextEdit *m_log;
	QLabel *m_status;
	QProcess *m_logcat = nullptr;
	QByteArray m_partial;
	QList<Adb::LogLine> m_lines;
};

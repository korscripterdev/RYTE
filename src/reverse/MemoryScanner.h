#pragma once

#include "editor/EditorTab.h"
#include "reverse/MemoryScan.h"

#include <QHash>
#include <QList>

class QComboBox;
class QLineEdit;
class QTableWidget;
class QLabel;
class QTimer;

// Hackable Studio › Memory Scanner: find a value in the debugged process's memory and narrow it on
// rescans (Cheat-Engine style), then edit or freeze it. Reads/writes go through the debug adapter
// (DebugManager::readMemory/writeMemory), so it only works while a debug session is paused.
class MemoryScanner : public EditorTab
{
	Q_OBJECT

public:
	explicit MemoryScanner(QWidget *parent = nullptr);
	QString title() const override { return tr("Memory Scanner"); }
	QString iconName() const override { return QStringLiteral("search"); }

private:
	struct Candidate { quint64 address; QByteArray last; };

	MemoryScan::Type type() const;
	void firstScan();
	void nextScan();
	void refreshTable();
	void editRow(int row);
	void writeFrozen();
	void resetScan();
	void pointerScan(quint64 target); // depth-1 pointers into the scanned region

	quint64 m_start = 0;
	int m_size = 0;
	bool m_scanned = false;
	bool m_updating = false;
	bool m_busy = false;
	quint64 m_generation = 0;
	int m_freezePending = 0;
	qsizetype m_freezeOffset = 0;
	QList<Candidate> m_cands;
	QHash<quint64, QByteArray> m_frozen;

	QComboBox *m_typeBox;
	QLineEdit *m_value;
	QLineEdit *m_addr;
	QLineEdit *m_sizeEdit;
	QComboBox *m_cmpBox;
	QTableWidget *m_table;
	QLabel *m_status;
	QTimer *m_freezeTimer;
};

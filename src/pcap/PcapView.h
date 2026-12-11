#pragma once

#include "editor/EditorTab.h"
#include "pcap/Pcap.h"

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTableView;
class QTreeWidget;
class QTreeWidgetItem;
class PacketModel;

// A .pcap / .pcapng file: the packet list with a display filter, the selected packet's layers and its
// bytes (the selected field's bytes highlighted), and Follow TCP Stream. Read-only.
class PcapView : public EditorTab
{
	Q_OBJECT

public:
	explicit PcapView(const QString &path, QWidget *parent = nullptr);

	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("globe"); }
	void reload() override;
	static bool handles(const QString &path);

private:
	void applyFilter();
	void showPacket(int row);
	void highlight(QTreeWidgetItem *item);
	void followStream();

	QString m_path;
	Pcap::Capture m_capture;
	PacketModel *m_model;
	QLineEdit *m_filter;
	QLabel *m_status;
	QTableView *m_table;
	QTreeWidget *m_tree;
	QPlainTextEdit *m_hex;
	int m_packet = -1; // index in the capture of the shown packet
};

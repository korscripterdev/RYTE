#pragma once

#include "editor/EditorTab.h"
#include "sbom/Sbom.h"

class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QPushButton;
class QTreeWidget;

// Dependencies of the open folder: every package its manifests name, with the license, the
// newest version and known vulnerabilities (from the package registries and osv.dev when
// asked), and a CycloneDX SBOM to export.
class SbomView : public EditorTab
{
	Q_OBJECT

public:
	explicit SbomView(const QString &root, QWidget *parent = nullptr);
	QString title() const override { return tr("Dependencies"); }
	QString iconName() const override { return QStringLiteral("shield"); }
	void reload() override { scan(); }

signals:
	void openLocation(const QString &path, int line);
	void openUrl(const QString &url);
	void runUpdate(const QString &command, const QString &folder);

private:
	void scan();
	void checkOnline();
	void fetchNext();
	void finishIfDone();
	void fill();
	void exportSbom();
	void updateSelected();

	QString m_root;
	QList<Sbom::Package> m_packages;
	QNetworkAccessManager *m_network;
	QTreeWidget *m_list;
	QLineEdit *m_filter;
	QPushButton *m_check;
	QLabel *m_status;
	QList<int> m_queue;
	int m_inFlight = 0;
	int m_pending = 0;
};

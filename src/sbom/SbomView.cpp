#include "sbom/SbomView.h"

#include "theme/ThemeManager.h"

#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QSaveFile>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

enum Column { NameColumn, VersionColumn, LatestColumn, LicenseColumn, VulnColumn, EcosystemColumn, ManifestColumn };
constexpr int IndexRole = Qt::UserRole;
constexpr int Parallel = 6;

QNetworkRequest request(const QString &url)
{
	QNetworkRequest r { QUrl(url) };
	r.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("RYTE-IDE dependency report")); // crates.io refuses requests without one
	r.setTransferTimeout(15000);
	return r;
}

} // namespace

SbomView::SbomView(const QString &root, QWidget *parent)
	: EditorTab(parent)
	, m_root(root)
	, m_network(new QNetworkAccessManager(this))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 4);
	auto *bar = new QHBoxLayout;
	auto *scanButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("refresh")), tr("Scan"), this);
	m_check = new QPushButton(RYTE_THEME.icon(QStringLiteral("globe")), tr("Check Online"), this);
	m_check->setToolTip(tr("Asks the package registries (npm, PyPI, crates.io, Go proxy) for licenses and newest versions, and osv.dev for known vulnerabilities. Only package names and versions are sent."));
	auto *exportButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("download")), tr("Export SBOM…"), this);
	exportButton->setToolTip(tr("Save a CycloneDX 1.5 JSON software bill of materials"));
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter"));
	m_filter->setClearButtonEnabled(true);
	bar->addWidget(scanButton);
	bar->addWidget(m_check);
	bar->addWidget(exportButton);
	bar->addWidget(m_filter, 1);
	layout->addLayout(bar);

	m_list = new QTreeWidget(this);
	m_list->setHeaderLabels({ tr("Package"), tr("Version"), tr("Newest"), tr("License"), tr("Vulnerabilities"), tr("Ecosystem"), tr("Manifest") });
	m_list->setRootIsDecorated(false);
	m_list->setUniformRowHeights(true);
	m_list->setSortingEnabled(true);
	m_list->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
	layout->addWidget(m_list, 1);
	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	layout->addWidget(m_status);

	connect(scanButton, &QPushButton::clicked, this, &SbomView::scan);
	connect(m_check, &QPushButton::clicked, this, &SbomView::checkOnline);
	connect(exportButton, &QPushButton::clicked, this, &SbomView::exportSbom);
	connect(m_filter, &QLineEdit::textChanged, this, &SbomView::fill);
	connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int column) {
		const Sbom::Package &p = m_packages.at(item->data(0, IndexRole).toInt());
		if (column == VulnColumn && !p.vulnerabilities.isEmpty()) {
			emit openUrl(QStringLiteral("https://osv.dev/vulnerability/") + p.vulnerabilities.first());
		} else {
			emit openLocation(QDir(m_root).filePath(p.manifest), 1);
		}
	});
	scan();
}

void SbomView::scan()
{
	if (m_root.isEmpty()) {
		m_status->setText(tr("Open a folder first."));
		return;
	}
	m_packages = Sbom::scan(m_root);
	fill();
	m_status->setText(m_packages.isEmpty() ? tr("No package.json, requirements.txt, pyproject.toml, Cargo.toml, go.mod, vcpkg.json or CMake FetchContent found.")
										   : tr("%n package(s). Check Online adds licenses, newest versions and vulnerabilities.", nullptr, int(m_packages.size())));
}

void SbomView::fill()
{
	const QString filter = m_filter->text().trimmed();
	const auto &t = RYTE_THEME.theme();
	m_list->setSortingEnabled(false);
	m_list->clear();
	for (int i = 0; i < m_packages.size(); ++i) {
		const Sbom::Package &p = m_packages.at(i);
		if (!filter.isEmpty() && !p.name.contains(filter, Qt::CaseInsensitive) && !p.license.contains(filter, Qt::CaseInsensitive)) {
			continue;
		}
		auto *item = new QTreeWidgetItem(m_list, { p.name, p.version, p.latest, p.license, p.vulnerabilities.join(QStringLiteral(", ")), p.ecosystem, p.manifest + (p.dev ? tr(" (dev)") : QString()) });
		item->setData(0, IndexRole, i);
		if (!p.vulnerabilities.isEmpty()) {
			item->setForeground(VulnColumn, t.color("error"));
			item->setIcon(NameColumn, RYTE_THEME.icon(QStringLiteral("warning"), t.color("error")));
			item->setToolTip(VulnColumn, tr("Double-click to read about it on osv.dev"));
		}
		if (Sbom::outdated(p)) {
			item->setForeground(LatestColumn, t.color("warning"));
		}
	}
	m_list->setSortingEnabled(true);
}

void SbomView::checkOnline()
{
	if (m_packages.isEmpty() || m_pending > 0) {
		return;
	}
	m_queue.clear();
	for (int i = 0; i < m_packages.size(); ++i) {
		if (!Sbom::registryUrl(m_packages.at(i)).isEmpty()) {
			m_queue << i;
		}
	}
	m_pending = m_queue.size() + 1; // + the OSV query
	m_check->setEnabled(false);
	m_status->setText(tr("Asking the registries…"));

	QList<int> indexes;
	const QByteArray query = Sbom::osvQuery(m_packages, &indexes);
	QNetworkRequest osv = request(QStringLiteral("https://api.osv.dev/v1/querybatch"));
	osv.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	QNetworkReply *reply = m_network->post(osv, query);
	connect(reply, &QNetworkReply::finished, this, [this, reply, indexes] {
		reply->deleteLater();
		if (reply->error() == QNetworkReply::NoError) {
			Sbom::readOsv(m_packages, indexes, reply->readAll());
		} else {
			m_status->setText(tr("osv.dev: %1").arg(reply->errorString()));
		}
		--m_pending;
		finishIfDone();
	});
	for (int k = 0; k < Parallel; ++k) {
		fetchNext();
	}
}

void SbomView::fetchNext()
{
	if (m_queue.isEmpty()) {
		return;
	}
	const int i = m_queue.takeFirst();
	++m_inFlight;
	QNetworkReply *reply = m_network->get(request(Sbom::registryUrl(m_packages.at(i))));
	connect(reply, &QNetworkReply::finished, this, [this, reply, i] {
		reply->deleteLater();
		--m_inFlight;
		--m_pending;
		if (reply->error() == QNetworkReply::NoError) {
			Sbom::readRegistry(m_packages[i], reply->readAll());
		}
		finishIfDone();
		fetchNext();
	});
}

void SbomView::finishIfDone()
{
	if (m_pending > 0) {
		m_status->setText(tr("Asking the registries… %n left", nullptr, m_pending));
		return;
	}
	fill();
	int vulnerable = 0, outdated = 0;
	for (const Sbom::Package &p : std::as_const(m_packages)) {
		vulnerable += !p.vulnerabilities.isEmpty();
		outdated += Sbom::outdated(p);
	}
	m_status->setText(tr("%n package(s)", nullptr, int(m_packages.size())) + QStringLiteral(" · ") + tr("%n with known vulnerabilities", nullptr, vulnerable)
		+ QStringLiteral(" · ") + tr("%n with a newer version", nullptr, outdated));
	m_check->setEnabled(true);
}

void SbomView::exportSbom()
{
	if (m_packages.isEmpty()) {
		return;
	}
	const QString path = QFileDialog::getSaveFileName(this, tr("Export SBOM…"), QDir(m_root).filePath(QStringLiteral("sbom.cdx.json")), tr("CycloneDX JSON (*.json)"));
	if (path.isEmpty()) {
		return;
	}
	QSaveFile f(path);
	const QByteArray bytes = Sbom::cycloneDx(m_packages, QDir(m_root).dirName());
	if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
		QMessageBox::warning(this, title(), f.errorString());
		return;
	}
	m_status->setText(tr("Saved %1").arg(QDir::toNativeSeparators(path)));
	emit openLocation(path, 1);
}

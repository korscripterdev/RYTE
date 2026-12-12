#include "sbom/SbomView.h"

#include "theme/ThemeManager.h"
#include "core/Env.h"
#include "ai/AiCli.h"
#include "project/ProjectTools.h"
#include "python/PythonEnv.h"
#include <QFile>
#include <QMessageBox>
#include <QUuid>
#include <QSaveFile>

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
	auto *update = new QPushButton(tr("Update and Test"), this);
	bar->addWidget(update);
	connect(update, &QPushButton::clicked, this, &SbomView::updateSelected);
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

void SbomView::updateSelected()
{
	const auto *item=m_list->currentItem();if(!item)return;
	const auto package=m_packages.at(item->data(0,IndexRole).toInt());auto arguments=Sbom::updateCommand(package);
	if(arguments.isEmpty()){m_status->setText(tr("Check Online first; this package needs a supported exact version."));return;}
	if (package.ecosystem == QLatin1String("NuGet")) arguments[2] = QFileInfo(package.manifest).fileName();
	const auto tool=arguments.takeFirst();
	const auto program=package.ecosystem == QLatin1String("PyPI") ? PythonEnv::interpreter(m_root) : Env::findTool(tool);
	if(program.isEmpty()){m_status->setText(tr("The package manager is not installed."));return;}
	const auto folder=QFileInfo(QDir(m_root).filePath(package.manifest)).absolutePath();
	QString command=AiCli::shellCommand(program,arguments,Env::isWindows());
	QString testFolder;const auto test=ProjectTools::commandFor(folder,ProjectTools::Action::Test,&testFolder);
	// Keep the check in its actual project directory (it may be a parent in a monorepo).
	if(!test.isEmpty()) command+=QStringLiteral(" && ")+(!testFolder.isEmpty()&&testFolder!=folder?QStringLiteral("cd ")+AiCli::shellCommand(testFolder,{},Env::isWindows())+QStringLiteral(" && "):QString())+test;
	if(QMessageBox::question(this,tr("Update and Test"),command+QLatin1Char('\n')+(test.isEmpty()?tr("No test command was found; compatibility will not be verified."):tr("Project tests run only if the update succeeds.")))!=QMessageBox::Yes)return;
	const auto backup=QDir(m_root).filePath(QStringLiteral(".ryte/dependency-backups/")+QUuid::createUuid().toString(QUuid::WithoutBraces));
	if(!QDir().mkpath(backup)){m_status->setText(tr("Could not create a dependency backup."));return;}
	for(const auto &file:QStringList{QFileInfo(package.manifest).fileName(),QStringLiteral("package-lock.json"),QStringLiteral("pnpm-lock.yaml"),QStringLiteral("yarn.lock"),QStringLiteral("Cargo.lock"),QStringLiteral("go.sum")}){
		const auto source=QDir(folder).filePath(file);if(QFileInfo::exists(source)&&!QFile::copy(source,QDir(backup).filePath(file))){m_status->setText(tr("Could not create a dependency backup."));return;}
	}
	if (package.ecosystem == QLatin1String("PyPI")) {
		const auto manifest=QDir(m_root).filePath(package.manifest);QFile source(manifest);
		if(!source.open(QIODevice::ReadOnly)){m_status->setText(source.errorString());return;}
		QString text=QString::fromUtf8(source.readAll());source.close();
		const QString escaped=QRegularExpression::escape(package.name);
		const bool requirements=QFileInfo(manifest).fileName().startsWith(QLatin1String("requirements"));
		const QRegularExpression expression(requirements?QStringLiteral("(^|\\n)([ \\t]*%1(?:\\[[^\\]\\n]*\\])?)[ \\t]*(?:[<>=!~][^;#\\n]*)?").arg(escaped):QStringLiteral("([\"'])%1(?:[<>=!~][^\"'\\n]*)?([\"'])").arg(escaped),QRegularExpression::CaseInsensitiveOption);
		const auto match=expression.match(text);
		if(!match.hasMatch()){m_status->setText(tr("This Python manifest needs a manual version edit; the backup was kept."));return;}
		const QString replacement=requirements?match.captured(1)+match.captured(2)+QStringLiteral("==")+package.latest:match.captured(1)+package.name+QStringLiteral("==")+package.latest+match.captured(2);
		text.replace(match.capturedStart(),match.capturedLength(),replacement);QSaveFile output(manifest);
		if(!output.open(QIODevice::WriteOnly)||output.write(text.toUtf8())<0||!output.commit()){m_status->setText(output.errorString());return;}
	}
	m_status->setText(tr("Backup: %1").arg(backup));emit runUpdate(command,folder);
}

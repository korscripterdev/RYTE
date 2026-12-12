// Environment profiles: which .env.<name> of the project the programs RYTE starts get.
#include "ui/MainWindow.h"
#include "ports/Ports.h"
#include "editor/CodeEditorTab.h"
#include "editor/CodeEditor.h"
#include <QFileDialog>
#include <QFile>
#include <QInputDialog>
#include <QTcpServer>
#include <QHostAddress>

#include "core/Env.h"
#include "core/EnvProfiles.h"
#include "theme/ThemeManager.h"
#include "ui/CommandPalette.h"
#include "ui/Toast.h"

#include <QMessageBox>
#include <QToolButton>

void MainWindow::applyEnvProfile()
{
	const QString profile = EnvProfiles::active(m_root);
	const QMap<QString, QString> vars = EnvProfiles::variables(m_root, profile);
	Env::setProfileVariables(vars);
	if (!m_envStatus) return;
	const bool any = !EnvProfiles::profiles(m_root).isEmpty();
	m_envStatus->setVisible(any);
	const bool risky = EnvProfiles::risky(profile);
	const QColor color = RYTE_THEME.theme().color(risky ? "error" : "statusBarText");
	m_envStatus->setIcon(RYTE_THEME.icon(QStringLiteral("settings"), color));
	m_envStatus->setText(profile.isEmpty() ? tr("env: none") : QStringLiteral("env: ") + profile);
	m_envStatus->setStyleSheet(risky ? QStringLiteral("color: %1; font-weight: 600;").arg(color.name()) : QString());
	m_envStatus->setToolTip(profile.isEmpty() ? tr("No environment profile: programs get no .env variables. Click to choose one.")
											  : tr("Terminals, builds, tests and debugging started from now on get %n variable(s) from .env and .env.%1. Click to switch.", nullptr, int(vars.size())).arg(profile));
}

void MainWindow::pickEnvProfile()
{
	const QStringList profiles = EnvProfiles::profiles(m_root);
	if (profiles.isEmpty()) {
		notify(tr("No profiles: add files such as .env.dev, .env.staging and .env.prod to the project folder."));
		return;
	}
	const QString current = EnvProfiles::active(m_root);
	const auto choose = [this](const QString &profile) {
		if (EnvProfiles::risky(profile)
			&& QMessageBox::warning(this, tr("Production Profile"),
				   tr("Switch to %1? Terminals, builds, tests and debugging you start next use its variables, such as production keys and servers.").arg(profile),
				   QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
				!= QMessageBox::Yes) {
			return;
		}
		EnvProfiles::setActive(m_root, profile);
		applyEnvProfile();
		notify(profile.isEmpty() ? tr("No environment profile. Terminals already open keep their variables.")
								 : tr("Environment profile: %1. Terminals already open keep their variables; new ones get it.").arg(profile),
			EnvProfiles::risky(profile) ? Toast::Warning : Toast::Success);
	};
	QList<PaletteItem> items;
	for (const QString &p : profiles) {
		const int n = int(EnvProfiles::variables(m_root, p).size());
		items << PaletteItem { p, (p == current ? tr("current") + QStringLiteral(" · ") : QString()) + tr("%n variable(s)", nullptr, n),
			EnvProfiles::risky(p) ? QStringLiteral("warning") : QStringLiteral("settings"), [choose, p] { choose(p); } };
	}
	items << PaletteItem { tr("None"), tr("Programs get no .env variables"), QStringLiteral("close"), [choose] { choose(QString()); } };
	m_palette->open(items, tr("Choose the environment profile"));
}

void MainWindow::changeProjectPort(int port)
{
	if(m_root.isEmpty()||port<1)return;bool ok=false;
	const int replacement=QInputDialog::getInt(this,tr("Change Project Port…"),tr("Port"),port==65535?65534:port+1,1,65535,1,&ok);if(!ok||replacement==port)return;
	QTcpServer probe;if(!probe.listen(QHostAddress::LocalHost,quint16(replacement))){notify(probe.errorString(),Toast::Warning);return;}probe.close();
	const auto path=QFileDialog::getOpenFileName(this,tr("Change Project Port…"),QDir(m_root).filePath(QStringLiteral(".env")),QStringLiteral("Environment files (.env*);;All files (*)"));if(path.isEmpty())return;
	openFile(path);auto *code=currentCodeTab();if(!code||code->filePath()!=path)return;
	const auto text=code->editor()->toPlainText(),updated=Ports::replaceEnvPort(text,port,replacement);
	if(text==updated){notify(tr("No matching PORT variable was found in this file."),Toast::Warning);return;}
	code->editor()->replaceAllText(updated);if(code->saveWithoutFormatting())notify(tr("Port setting updated. Restart the server to use it."));
}

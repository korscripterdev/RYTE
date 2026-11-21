// UI designer › export to HTML, QML and React.
#include "studio/ui/UiDesigner.h"

#include "studio/ui/UiDesignerParts.h"

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSaveFile>
#include <QSet>

using namespace UiParts;

bool UiDesigner::exportReact()
{
	if (m_path.isEmpty() && !save()) {
		return false;
	}
	const QFileInfo fi(m_path);
	QString base = fi.completeBaseName().isEmpty() ? QStringLiteral("Screen") : fi.completeBaseName();
	base[0] = base.at(0).toUpper();
	const QString path = QFileDialog::getSaveFileName(this, tr("Export React"), fi.absolutePath() + QLatin1Char('/') + base + QStringLiteral(".jsx"), tr("React component (*.jsx)"));
	if (path.isEmpty()) {
		return false;
	}
	QSaveFile f(path);
	const QByteArray jsx = UiDocument::toReact(m_doc, QFileInfo(path).completeBaseName()).toUtf8();
	if (!f.open(QIODevice::WriteOnly) || f.write(jsx) != jsx.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Export React"), tr("Could not save %1: %2").arg(QFileInfo(path).fileName(), f.errorString()));
		return false;
	}
	return true;
}

bool UiDesigner::exportQml()
{
	if (m_path.isEmpty() && !save()) {
		return false;
	}
	const QFileInfo fi(m_path);
	// QML file names start with a capital letter to be usable as a component.
	QString base = fi.completeBaseName();
	if (base.isEmpty()) {
		base = QStringLiteral("Screen");
	}
	base[0] = base.at(0).toUpper();
	const QString path = QFileDialog::getSaveFileName(this, tr("Export QML"), fi.absolutePath() + QLatin1Char('/') + base + QStringLiteral(".qml"), tr("QML file (*.qml)"));
	if (path.isEmpty()) {
		return false;
	}
	QSaveFile f(path);
	const QByteArray qml = UiDocument::toQml(m_doc).toUtf8();
	if (!f.open(QIODevice::WriteOnly) || f.write(qml) != qml.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Export QML"), tr("Could not save %1: %2").arg(QFileInfo(path).fileName(), f.errorString()));
		return false;
	}
	return true;
}

bool UiDesigner::exportHtml(QString *path)
{
	if (m_path.isEmpty() && !save()) {
		return false;
	}
	const QFileInfo fi(m_path);
	*path = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".html");
	// The screens this one links to, so clicking through works in the browser.
	QStringList pending;
	for (const UiDocument::Element &e : std::as_const(m_doc.elements)) {
		if (!e.link.isEmpty() && !pending.contains(e.link)) {
			pending << e.link;
		}
	}
	QSet<QString> done { fi.completeBaseName() };
	while (!pending.isEmpty()) {
		const QString name = pending.takeFirst();
		if (done.contains(name)) {
			continue;
		}
		done.insert(name);
		QFile in(fi.absoluteDir().filePath(name + QStringLiteral(".ryui")));
		UiDocument::Document other;
		QString error;
		if (!in.open(QIODevice::ReadOnly) || !UiDocument::fromJson(in.read(UiDocument::kMaxBytes + 1), &other, &error)) {
			continue; // a missing screen: its link simply leads nowhere
		}
		UiDocument::layoutContainers(other);
		QSaveFile out(fi.absoluteDir().filePath(name + QStringLiteral(".html")));
		const QByteArray html = UiDocument::toHtml(other).toUtf8();
		if (out.open(QIODevice::WriteOnly) && out.write(html) == html.size()) {
			out.commit();
		}
		for (const UiDocument::Element &e : std::as_const(other.elements)) {
			if (!e.link.isEmpty()) {
				pending << e.link;
			}
		}
	}
	QSaveFile f(*path);
	const QByteArray html = UiDocument::toHtml(m_doc).toUtf8();
	if (!f.open(QIODevice::WriteOnly) || f.write(html) != html.size() || !f.commit()) {
		QMessageBox::warning(this, tr("Export HTML"), tr("Could not save %1: %2").arg(QFileInfo(*path).fileName(), f.errorString()));
		return false;
	}
	return true;
}

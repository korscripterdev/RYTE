#include "office/viewers/ViewerKit.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QSaveFile>
#include <QToolButton>

namespace ViewerKit {

QToolButton *toolButton(QWidget *parent, QHBoxLayout *bar, const QString &text, const QString &tip)
{
	auto *b = new QToolButton(parent);
	b->setText(text);
	b->setToolTip(tip);
	b->setAutoRaise(true);
	bar->addWidget(b);
	return b;
}

bool saveText(QWidget *parent, const QString &path, const QByteArray &data)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		QMessageBox::warning(parent, QCoreApplication::translate("Viewers", "Export"),
			QCoreApplication::translate("Viewers", "Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return false;
	}
	return true;
}

QString suffixOf(const QString &path)
{
	return QFileInfo(path).suffix().toLower();
}

} // namespace ViewerKit

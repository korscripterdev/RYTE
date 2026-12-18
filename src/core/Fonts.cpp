#include "core/Fonts.h"

#include <QFontDatabase>
#include <QStringList>

namespace Fonts {

namespace {

QString &interfaceName()
{
	static QString name;
	return name;
}

QString &hangulName()
{
	static QString name;
	return name;
}

QString load(const QString &resource)
{
	const int id = QFontDatabase::addApplicationFont(resource);
	const QStringList families = id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList();
	return families.value(0);
}

} // namespace

void registerBundled()
{
	interfaceName() = load(QStringLiteral(":/fonts/suite-variable.ttf"));
}

QString interfaceFamily()
{
	return interfaceName();
}

QString hangulCodeFamily()
{
	if (hangulName().isEmpty()) {
		hangulName() = load(QStringLiteral(":/fonts/d2coding.ttf"));
	}
	return hangulName();
}

}

// UI designer › what the Dev Studio AI sees and the change sets it applies.
#include "studio/ui/UiDesigner.h"

#include "studio/ui/UiDesignerParts.h"

#include <QJsonDocument>

using namespace UiParts;

QString UiDesigner::aiContext() const
{
	QJsonObject o = QJsonDocument::fromJson(UiDocument::toJson(m_doc)).object();
	o.insert(QStringLiteral("selected"), m_selected);
	return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

bool UiDesigner::applyAiChanges(const QJsonObject &changes, bool dryRun, QStringList *summary, QString *error)
{
	UiDocument::Document next = m_doc;
	if (!UiDocument::applyChanges(next, changes, summary, error)) {
		return false;
	}
	if (!dryRun) {
		change([&](UiDocument::Document &d) { d = next; });
	}
	return true;
}

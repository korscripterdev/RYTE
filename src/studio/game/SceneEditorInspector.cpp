// Game scene editor › the hierarchy and the inspector (components, behaviours, events, script).
#include "studio/game/SceneEditor.h"
#include "studio/game/LogicCanvas.h"

#include "office/common/EditorKit.h"
#include "studio/game/GameRuntime.h"
#include "studio/game/SceneEditorParts.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <cmath>

using namespace SceneParts;

void SceneEditor::refreshTree()
{
	m_updating = true;
	m_tree->clear();
	for (const QJsonValue &v : m_scene.value(QStringLiteral("entities")).toArray()) {
		const QJsonObject e = v.toObject();
		auto *item = new QTreeWidgetItem(m_tree, { e.value(QStringLiteral("name")).toString(tr("Object")) });
		item->setData(0, Qt::UserRole, e.value(QStringLiteral("id")).toString());
		if (e.value(QStringLiteral("id")).toString() == m_selected) m_tree->setCurrentItem(item);
	}
	m_updating = false;
}

void SceneEditor::select(const QString &id)
{
	m_selected = id;
	m_updating = true;
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
		if (m_tree->topLevelItem(i)->data(0, Qt::UserRole).toString() == id) m_tree->setCurrentItem(m_tree->topLevelItem(i));
	}
	m_updating = false;
	refreshInspector();
	m_view->update();
}

void SceneEditor::refreshInspector()
{
	if (m_logic) m_logic->setGraph(entity(m_selected).value("components").toObject().value("logicGraph").toObject());
	m_updating = true;
	while (m_form->rowCount() > 0) m_form->removeRow(0);
	m_events->clear();
	refreshTiles();
	refreshAnimator();
	refreshTimeline();
	refreshAssets();
	const QJsonObject e = entity(m_selected);
	m_script->setPlainText(e.value(QStringLiteral("components")).toObject().value(QStringLiteral("script")).toString());
	m_script->setEnabled(!e.isEmpty());
	if (e.isEmpty()) {
		auto *hint = new QLabel(tr("Pick an object in the scene or the list.\nAdd puts new ones in; Play Game tries it."), m_inspector);
		hint->setObjectName(QStringLiteral("Muted"));
		hint->setWordWrap(true);
		m_form->addRow(hint);
		m_updating = false;
		return;
	}
	const QString id = m_selected;
	QStringList images = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("images")).toObject().keys();
	QStringList sounds = m_scene.value(QStringLiteral("assets")).toObject().value(QStringLiteral("sounds")).toObject().keys();
	const auto commitEntity = [this, id](const QString &key, const QJsonValue &v) {
		edit(tr("Property"), [this, id, key, v](QJsonObject &s) {
			QJsonObject en = entity(id);
			setPath(en, key, v);
			setEntity(s, en);
		}, true);
		if (key == QLatin1String("name")) refreshTree();
	};
	const QList<Field> transform { { QStringLiteral("name"), tr("Name"), Field::Text, tr("Object") }, { QStringLiteral("x"), tr("X"), Field::Number, 0 },
		{ QStringLiteral("y"), tr("Y"), Field::Number, 0 }, { QStringLiteral("rotation"), tr("Rotation"), Field::Number, 0 }, { QStringLiteral("scaleX"), tr("Scale X"), Field::Number, 1 },
		{ QStringLiteral("scaleY"), tr("Scale Y"), Field::Number, 1 }, { QStringLiteral("layer"), tr("Layer (draw order)"), Field::Number, 0 },
		{ QStringLiteral("parallax"), tr("Parallax (0 = fixed, 1 = world)"), Field::Number, 1 },
		{ QStringLiteral("visible"), tr("Visible"), Field::Bool, true }, { QStringLiteral("screen"), tr("Fixed on screen (HUD)"), Field::Bool, false } };
	addFields(m_form, m_inspector, transform, e, images, sounds, commitEntity);
	auto *tags = new QLineEdit(m_inspector);
	QStringList tagList;
	for (const QJsonValue &t : e.value(QStringLiteral("tags")).toArray()) tagList << t.toString();
	tags->setText(tagList.join(QStringLiteral(", ")));
	tags->setPlaceholderText(tr("player, enemy…"));
	connect(tags, &QLineEdit::editingFinished, this, [tags, commitEntity] {
		QJsonArray arr;
		for (const QString &t : tags->text().split(QLatin1Char(','), Qt::SkipEmptyParts)) arr.append(t.trimmed());
		commitEntity(QStringLiteral("tags"), arr);
	});
	m_form->addRow(tr("Tags"), tags);
	const QJsonObject comps = e.value(QStringLiteral("components")).toObject();
	for (const Kind &k : components()) {
		auto *head = new QCheckBox(k.label, m_inspector);
		QFont f = head->font();
		f.setBold(true);
		head->setFont(f);
		head->setChecked(comps.contains(k.id));
		m_form->addRow(head);
		const QString cid = k.id;
		const QList<Field> fields = k.fields;
		connect(head, &QCheckBox::toggled, this, [this, id, cid, fields](bool on) {
			edit(on ? tr("Add Component") : tr("Remove Component"), [this, id, cid, fields, on](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				if (on) {
					QJsonObject fresh;
					for (const Field &fl : fields) {
						if (fl.type != Field::Image && fl.type != Field::Sound && !(fl.type == Field::Color && fl.def.toString().isEmpty())) setPath(fresh, fl.key, QJsonValue::fromVariant(fl.def));
					}
					fresh.remove(QStringLiteral("frames")); // no animation until asked for
					c.insert(cid, fresh);
				} else {
					c.remove(cid);
				}
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			});
			QTimer::singleShot(0, this, [this] { refreshInspector(); });
		});
		if (!comps.contains(k.id)) continue;
		addFields(m_form, m_inspector, k.fields, comps.value(k.id).toObject(), images, sounds, [this, id, cid](const QString &key, const QJsonValue &v) {
			edit(tr("Property"), [this, id, cid, key, v](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				QJsonObject comp = c.value(cid).toObject();
				setPath(comp, key, v);
				c.insert(cid, comp);
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			}, true);
		});
	}
	// Behaviours: each with its fields and a remove button.
	const QJsonArray behaviors = comps.value(QStringLiteral("behaviors")).toArray();
	for (int i = 0; i < behaviors.size(); ++i) {
		const QJsonObject b = behaviors[i].toObject();
		const QString type = b.value(QStringLiteral("type")).toString();
		Kind kind;
		for (const Kind &k : allBehaviours()) {
			if (k.id == type) kind = k;
		}
		auto *row = new QWidget(m_inspector);
		auto *h = new QHBoxLayout(row);
		h->setContentsMargins(0, 6, 0, 0);
		auto *title = new QLabel(QStringLiteral("<b>%1</b>").arg((kind.label.isEmpty() ? type : kind.label).toHtmlEscaped()), row);
		auto *remove = new QToolButton(row);
		EditorKit::setThemeIcon(remove, QStringLiteral("close"));
		remove->setToolTip(tr("Remove"));
		remove->setAutoRaise(true);
		h->addWidget(title, 1);
		h->addWidget(remove);
		m_form->addRow(row);
		connect(remove, &QToolButton::clicked, this, [this, id, i] {
			edit(tr("Remove Behaviour"), [this, id, i](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				QJsonArray list = c.value(QStringLiteral("behaviors")).toArray();
				list.removeAt(i);
				c.insert(QStringLiteral("behaviors"), list);
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			});
			QTimer::singleShot(0, this, [this] { refreshInspector(); });
		});
		addFields(m_form, m_inspector, kind.fields, b, images, sounds, [this, id, i](const QString &key, const QJsonValue &v) {
			edit(tr("Behaviour"), [this, id, i, key, v](QJsonObject &s) {
				QJsonObject en = entity(id);
				QJsonObject c = en.value(QStringLiteral("components")).toObject();
				QJsonArray list = c.value(QStringLiteral("behaviors")).toArray();
				QJsonObject one = list[i].toObject();
				setPath(one, key, v);
				list[i] = one;
				c.insert(QStringLiteral("behaviors"), list);
				en.insert(QStringLiteral("components"), c);
				setEntity(s, en);
			}, true);
		});
	}
	// Events tree.
	for (const QJsonValue &v : comps.value(QStringLiteral("events")).toArray()) {
		const QJsonObject ev = v.toObject();
		auto *item = new QTreeWidgetItem(m_events, { (ev.value(QStringLiteral("breakpoint")).toBool() ? QStringLiteral("● ") : QString()) + triggerText(ev.value(QStringLiteral("when")).toString()),
														 ev.value(QStringLiteral("if")).toString().isEmpty() ? QString() : tr("if %1").arg(ev.value(QStringLiteral("if")).toString()) });
		for (const QJsonValue &a : ev.value(QStringLiteral("do")).toArray()) {
			const QJsonObject act = a.toObject();
			QString label = act.value(QStringLiteral("action")).toString();
			for (const Kind &k : actionKinds()) {
				if (k.id == label) label = k.label;
			}
			QStringList details;
			for (auto it = act.begin(); it != act.end(); ++it) {
				if (it.key() != QLatin1String("action")) details << QStringLiteral("%1 = %2").arg(it.key(), it.value().isString() ? it.value().toString() : QString::number(it.value().toDouble()));
			}
			new QTreeWidgetItem(item, { QStringLiteral("→ ") + label, details.join(QStringLiteral(", ")) });
		}
		item->setExpanded(true);
	}
	m_updating = false;
}

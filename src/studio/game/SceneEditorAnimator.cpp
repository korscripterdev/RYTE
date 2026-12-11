// Game scene editor › the Animator tab: which sprite clip plays when (a state machine).
#include "studio/game/SceneEditor.h"

#include "studio/game/GameRuntime.h"
#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

// The states (clips) on a ring with an arrow per transition; the playing one is filled.
class AnimatorDiagram : public QWidget
{
public:
	using QWidget::QWidget;
	QStringList states;
	QJsonArray transitions;
	QString current;

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QColor text = palette().color(QPalette::Text), accent = RYTE_THEME.theme().color("accent");
		if (states.isEmpty()) return;
		bool any = false;
		for (const QJsonValue &v : transitions) any = any || v.toObject().value(QStringLiteral("from")).toString() == QLatin1String("*");
		QStringList nodes = states;
		if (any) nodes.prepend(QStringLiteral("*"));
		const QPointF c = QRectF(rect()).center();
		const double rx = qMax(10.0, width() / 2.0 - 52), ry = qMax(10.0, height() / 2.0 - 20);
		QHash<QString, QPointF> at;
		for (int i = 0; i < nodes.size(); ++i) {
			const double a = -M_PI / 2 + 2 * M_PI * i / nodes.size();
			at.insert(nodes[i], nodes.size() == 1 ? c : c + QPointF(rx * std::cos(a), ry * std::sin(a)));
		}
		const QSizeF box(84, 24);
		QFont small = font();
		if (small.pointSizeF() > 0) small.setPointSizeF(small.pointSizeF() * 0.85);
		else small.setPixelSize(qMax(8, int(small.pixelSize() * 0.85)));
		for (const QJsonValue &v : transitions) {
			const QJsonObject t = v.toObject();
			QString from = t.value(QStringLiteral("from")).toString(QStringLiteral("*"));
			if (from.isEmpty()) from = QStringLiteral("*");
			const QString to = t.value(QStringLiteral("to")).toString();
			if (!at.contains(from) || !at.contains(to) || from == to) continue;
			QPointF a = at.value(from), b = at.value(to);
			const QPointF d = b - a;
			const double len = std::hypot(d.x(), d.y());
			if (len < 1) continue;
			const QPointF u = d / len, n(-u.y(), u.x());
			a += n * 5;
			b += n * 5; // a pair of opposite arrows sits side by side
			// Stop at the edges of the boxes.
			const double cut = qMin(box.width() / 2 / qMax(0.01, std::fabs(u.x())), box.height() / 2 / qMax(0.01, std::fabs(u.y())));
			a += u * cut;
			b -= u * (cut + 2);
			p.setPen(QPen(text, 1.2));
			p.drawLine(a, b);
			QPainterPath head;
			head.moveTo(b);
			head.lineTo(b - u * 8 + n * 4);
			head.lineTo(b - u * 8 - n * 4);
			head.closeSubpath();
			p.fillPath(head, text);
			const QString cond = t.value(QStringLiteral("if")).toString();
			p.setFont(small);
			p.setPen(palette().color(QPalette::PlaceholderText));
			const QString label = QFontMetrics(small).elidedText(cond.isEmpty() ? SceneEditor::tr("ends") : cond, Qt::ElideRight, 110);
			p.drawText(QRectF((a + b) / 2 + n * 9 - QPointF(60, 8), QSizeF(120, 16)), Qt::AlignCenter, label);
		}
		p.setFont(font());
		for (const QString &s : nodes) {
			const QRectF r(at.value(s) - QPointF(box.width() / 2, box.height() / 2), box);
			const bool on = s == current;
			p.setPen(QPen(on ? accent : text, on ? 2 : 1));
			p.setBrush(on ? accent.darker(160) : palette().color(QPalette::Base));
			p.drawRoundedRect(r, 6, 6);
			p.setPen(text);
			p.drawText(r, Qt::AlignCenter, QFontMetrics(font()).elidedText(s == QLatin1String("*") ? SceneEditor::tr("Any") : s, Qt::ElideRight, int(box.width()) - 8));
		}
	}
};

namespace {
QStringList clipNames(const QJsonObject &e)
{
	QStringList out;
	const QString clips = e.value(QStringLiteral("components")).toObject().value(QStringLiteral("sprite")).toObject().value(QStringLiteral("frames")).toObject().value(QStringLiteral("clips")).toString();
	for (const QString &part : clips.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
		const QString name = part.trimmed().section(QLatin1Char(' '), 0, 0);
		if (!name.isEmpty() && !out.contains(name)) out << name;
	}
	return out;
}
} // namespace

void SceneEditor::buildAnimatorTab(QTabWidget *tabs)
{
	auto *tab = new QWidget(tabs);
	auto *l = new QVBoxLayout(tab);
	m_animDiagram = new AnimatorDiagram(tab);
	m_animDiagram->setMinimumHeight(110);
	l->addWidget(m_animDiagram, 3);
	m_animHint = new QLabel(tab);
	m_animHint->setObjectName(QStringLiteral("Muted"));
	m_animHint->setWordWrap(true);
	l->addWidget(m_animHint);
	m_transitions = new QTableWidget(0, 3, tab);
	m_transitions->setHorizontalHeaderLabels({ tr("From"), tr("To"), tr("When") });
	m_transitions->horizontalHeader()->setStretchLastSection(true);
	m_transitions->verticalHeader()->hide();
	m_transitions->setColumnWidth(0, 76);
	m_transitions->setColumnWidth(1, 76);
	m_transitions->setSelectionBehavior(QAbstractItemView::SelectRows);
	l->addWidget(m_transitions, 1);
	auto *row = new QHBoxLayout;
	const auto button = [tab, row](const QString &text, const QString &tip) {
		auto *b = new QToolButton(tab);
		b->setText(text);
		b->setToolTip(tip);
		b->setAutoRaise(true);
		row->addWidget(b);
		return b;
	};
	QToolButton *add = button(tr("+ Transition"), tr("Switch from one animation to another when a condition is true"));
	QToolButton *del = button(tr("Delete"), QString());
	row->addStretch(1);
	l->addLayout(row);
	tabs->addTab(tab, tr("Animator"));

	connect(add, &QToolButton::clicked, this, [this] {
		const QStringList clips = clipNames(entity(m_selected));
		if (clips.size() < 2) {
			m_status->setText(tr("Give the object a sprite with at least two Animations first (like idle 0-3, run 4-9)"));
			return;
		}
		QJsonArray list = transitions();
		list.append(QJsonObject { { "from", clips.value(0) }, { "to", clips.value(1) }, { "if", "speed > 10" } });
		setTransitions(list);
	});
	connect(del, &QToolButton::clicked, this, [this] {
		const int r = m_transitions->currentRow();
		QJsonArray list = transitions();
		if (r < 0 || r >= list.size()) return;
		list.removeAt(r);
		setTransitions(list);
	});
}

QJsonArray SceneEditor::transitions() const
{
	return entity(m_selected).value(QStringLiteral("components")).toObject().value(QStringLiteral("animator")).toObject().value(QStringLiteral("transitions")).toArray();
}

void SceneEditor::setTransitions(const QJsonArray &list)
{
	QJsonObject e = entity(m_selected);
	if (e.isEmpty()) return;
	QJsonObject comps = e.value(QStringLiteral("components")).toObject();
	if (list.isEmpty()) {
		comps.remove(QStringLiteral("animator"));
	} else {
		QJsonObject anim = comps.value(QStringLiteral("animator")).toObject();
		anim.insert(QStringLiteral("transitions"), list);
		comps.insert(QStringLiteral("animator"), anim);
	}
	e.insert(QStringLiteral("components"), comps);
	edit(tr("Animator"), [this, e](QJsonObject &s) { setEntity(s, e); });
	QTimer::singleShot(0, this, [this] { refreshAnimator(); }); // not from inside the editor that sent the change
}

void SceneEditor::refreshAnimator()
{
	const QJsonObject e = entity(m_selected);
	const QStringList clips = clipNames(e);
	const QJsonArray list = transitions();
	m_animDiagram->states = clips;
	m_animDiagram->transitions = list;
	m_animDiagram->current = e.value(QStringLiteral("components")).toObject().value(QStringLiteral("sprite")).toObject().value(QStringLiteral("frames")).toObject().value(QStringLiteral("play")).toString();
	m_animDiagram->update();
	m_animHint->setText(clips.isEmpty() ? tr("Give the object a sprite with Animations (like idle 0-3, run 4-9, jump 10-12 once) to switch between them here.")
										: tr("The first matching row switches the animation."));
	const QString help = tr("Checked top to bottom while the game runs; the first that matches switches. Conditions can use vx, vy, speed, grounded, "
							"finished, state and the game's variables; an empty one waits for an animation played once to end.");
	m_animHint->setToolTip(clips.isEmpty() ? QString() : help);
	m_transitions->setToolTip(clips.isEmpty() ? QString() : help);
	m_transitions->setRowCount(0);
	m_transitions->setEnabled(!clips.isEmpty());
	for (int r = 0; r < list.size(); ++r) {
		const QJsonObject t = list[r].toObject();
		m_transitions->insertRow(r);
		for (int col = 0; col < 2; ++col) {
			auto *combo = new QComboBox(m_transitions);
			if (col == 0) combo->addItem(tr("Any"), QStringLiteral("*"));
			for (const QString &c : clips) combo->addItem(c, c);
			const QString value = t.value(col == 0 ? QStringLiteral("from") : QStringLiteral("to")).toString(col == 0 ? QStringLiteral("*") : QString());
			if (combo->findData(value) < 0) combo->addItem(value, value); // a clip that no longer exists stays visible
			combo->setCurrentIndex(combo->findData(value));
			connect(combo, &QComboBox::activated, this, [this, r, col, combo] {
				QJsonArray l = transitions();
				QJsonObject t = l.at(r).toObject();
				t.insert(col == 0 ? QStringLiteral("from") : QStringLiteral("to"), combo->currentData().toString());
				l[r] = t;
				setTransitions(l);
			});
			m_transitions->setCellWidget(r, col, combo);
		}
		auto *cond = new QLineEdit(t.value(QStringLiteral("if")).toString(), m_transitions);
		cond->setPlaceholderText(tr("when it ends"));
		connect(cond, &QLineEdit::editingFinished, this, [this, r, cond] {
			QJsonArray l = transitions();
			QJsonObject t = l.at(r).toObject();
			if (t.value(QStringLiteral("if")).toString() == cond->text()) return;
			t.insert(QStringLiteral("if"), cond->text());
			l[r] = t;
			setTransitions(l);
		});
		m_transitions->setCellWidget(r, 2, cond);
	}
}

void SceneEditor::showAnimState(const QString &state)
{
	if (m_animDiagram->current == state) return;
	m_animDiagram->current = state;
	m_animDiagram->update();
}

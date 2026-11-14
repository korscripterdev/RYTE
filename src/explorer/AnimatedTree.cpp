#include "explorer/AnimatedTree.h"

#include "core/Hangul.h"

#include <QDateTime>

#include "core/Settings.h"
#include "theme/ThemeManager.h"

#include <QPainter>
#include <QVariantAnimation>

AnimatedTree::AnimatedTree(QWidget *parent)
	: QTreeView(parent)
{
	connect(this, &QTreeView::expanded, this, [this](const QModelIndex &index) { animate(index, 90.0); });
	connect(this, &QTreeView::collapsed, this, [this](const QModelIndex &index) { animate(index, 0.0); });
}

void AnimatedTree::animate(const QModelIndex &index, qreal to)
{
	const QPersistentModelIndex key(index);
	const qreal from = m_angles.value(key, to > 0 ? 0.0 : 90.0);
	if (auto *running = m_animations.take(key)) {
		running->stop();
		running->deleteLater();
	}
	const int ms = Settings::boolValue("workbench.tree.animateArrows") ? RYTE_THEME.duration(160) : 0;
	if (ms <= 0 || m_animations.size() > 24) { // many at once is Expand All: no time to watch arrows turn
		m_angles.insert(key, to);
		viewport()->update();
		return;
	}
	auto *anim = new QVariantAnimation(this);
	anim->setStartValue(from);
	anim->setEndValue(to);
	anim->setDuration(ms);
	anim->setEasingCurve(QEasingCurve::OutCubic);
	connect(anim, &QVariantAnimation::valueChanged, this, [this, key](const QVariant &v) {
		m_angles.insert(key, v.toReal());
		viewport()->update();
	});
	connect(anim, &QVariantAnimation::finished, this, [this, key, anim, to] {
		m_angles.insert(key, to);
		if (m_animations.value(key) == anim) {
			m_animations.remove(key);
		}
		anim->deleteLater();
	});
	m_animations.insert(key, anim);
	anim->start();
}

void AnimatedTree::drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const
{
	// Indentation guides and the default arrows are replaced by a single chevron.
	if (!model() || !model()->hasChildren(index)) {
		return;
	}
	const QPersistentModelIndex key(index);
	const qreal angle = m_angles.contains(key) ? m_angles.value(key) : (isExpanded(index) ? 90.0 : 0.0);
	const int size = 12;
	const QPointF center(rect.right() - indentation() / 2.0 + 1, rect.center().y() + 0.5);
	const QPixmap chevron = RYTE_THEME.pixmap(QStringLiteral("chevron-right"), size, RYTE_THEME.theme().color("icon"));
	painter->save();
	painter->setRenderHint(QPainter::SmoothPixmapTransform);
	painter->setRenderHint(QPainter::Antialiasing);
	painter->translate(center);
	painter->rotate(angle);
	painter->drawPixmap(QRectF(-size / 2.0, -size / 2.0, size, size), chevron, QRectF(chevron.rect()));
	painter->restore();
}

void AnimatedTree::keyboardSearch(const QString &search)
{
	if (search.isEmpty()) {
		return;
	}
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	const bool continuing = now - m_typedAt < 900;
	m_typed = continuing ? m_typed + search : search;
	m_typedAt = now;
	const QString pattern = Hangul::normalizePattern(m_typed);
	const auto matches = [&](const QModelIndex &index) {
		// macOS file names may be decomposed (NFD); compare whole syllables.
		const QString name = index.data(Qt::DisplayRole).toString().normalized(QString::NormalizationForm_C);
		if (name.size() < pattern.size()) {
			return false;
		}
		for (int i = 0; i < pattern.size(); ++i) {
			if (!Hangul::matches(pattern[i], name[i])) {
				return false;
			}
		}
		return true;
	};
	// From the current row (so typing more letters stays on it), then down and around.
	QModelIndex start = currentIndex().isValid() ? currentIndex() : model()->index(0, 0, rootIndex());
	if (!continuing) {
		start = indexBelow(start).isValid() ? indexBelow(start) : model()->index(0, 0, rootIndex());
	}
	QModelIndex at = start;
	for (int guard = 0; at.isValid() && guard < 20000; ++guard) {
		if (matches(at)) {
			setCurrentIndex(at);
			scrollTo(at);
			return;
		}
		at = indexBelow(at);
		if (!at.isValid()) {
			at = model()->index(0, 0, rootIndex());
		}
		if (at == start) {
			break;
		}
	}
}

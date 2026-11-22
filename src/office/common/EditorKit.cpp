#include "office/common/EditorKit.h"

#include "theme/ThemeManager.h"

#include <QAction>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace EditorKit {

QToolBar *toolBar(QWidget *parent)
{
	auto *bar = new QToolBar(parent);
	bar->setObjectName(QStringLiteral("StudioToolBar"));
	bar->setIconSize(QSize(16, 16));
	bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
	bar->setMovable(false);
	bar->setFloatable(false);
	return bar;
}

QToolButton *button(QToolBar *bar, const QString &text, const QString &tip, std::function<void()> fn, bool checkable)
{
	auto *b = new QToolButton(bar);
	b->setText(text);
	b->setToolTip(tip);
	b->setAutoRaise(true);
	b->setCheckable(checkable);
	QObject::connect(b, &QToolButton::clicked, b, [fn = std::move(fn)] {
		if (fn) {
			fn();
		}
	});
	bar->addWidget(b);
	return b;
}

QMenu *menuButton(QToolBar *bar, const QString &text, const QString &tip, QToolButton **out)
{
	auto *b = new QToolButton(bar);
	b->setText(text);
	b->setToolTip(tip);
	b->setAutoRaise(true);
	b->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(b);
	b->setMenu(menu);
	bar->addWidget(b);
	if (out) {
		*out = b;
	}
	return menu;
}

QAction *add(QMenu *menu, const QString &text, std::function<void()> fn, const QKeySequence &shortcut, QWidget *owner)
{
	QAction *a = menu->addAction(text);
	if (!shortcut.isEmpty()) {
		a->setShortcut(shortcut);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		if (owner) {
			owner->addAction(a);
		}
	}
	QObject::connect(a, &QAction::triggered, a, [fn = std::move(fn)] {
		if (fn) {
			fn();
		}
	});
	return a;
}

QColor pickColor(QWidget *parent, const QColor &initial, const QString &title, bool alpha)
{
	return QColorDialog::getColor(initial.isValid() ? initial : Qt::black, parent, title, alpha ? QColorDialog::ShowAlphaChannel : QColorDialog::ColorDialogOptions());
}

void setThemeIcon(QToolButton *button, const QString &icon, const QString &text)
{
	button->setText(text);
	button->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
	button->setIcon(RYTE_THEME.icon(icon));
	QObject::connect(&RYTE_THEME, &ThemeManager::themeChanged, button, [button, icon] { button->setIcon(RYTE_THEME.icon(icon)); });
}

QToolButton *iconButton(QToolBar *bar, const QString &icon, const QString &tip, std::function<void()> fn, bool checkable)
{
	QToolButton *b = button(bar, QString(), tip, std::move(fn), checkable);
	setThemeIcon(b, icon);
	b->setAccessibleName(tip);
	return b;
}

void setSwatch(QToolButton *button, const QColor &color)
{
	QPixmap pm(14, 14);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setPen(QColor(0, 0, 0, 90));
	p.setBrush(color.isValid() ? color : QColor(Qt::transparent));
	p.drawRoundedRect(QRectF(0.5, 0.5, 13, 13), 3, 3);
	p.end();
	button->setIcon(QIcon(pm));
	button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
}

QString saveFileName(QWidget *parent, const QString &title, const QString &suggested, const QString &filters, QString *selectedFilter)
{
	QString filter;
	QString path = QFileDialog::getSaveFileName(parent, title, suggested, filters, &filter);
	if (path.isEmpty()) {
		return QString();
	}
	if (QFileInfo(path).suffix().isEmpty()) {
		static const QRegularExpression ext(QStringLiteral("\\*\\.([A-Za-z0-9]+)"));
		const auto m = ext.match(filter);
		if (m.hasMatch()) {
			path += QLatin1Char('.') + m.captured(1);
		}
	}
	if (selectedFilter) {
		*selectedFilter = filter;
	}
	return path;
}

bool writeFile(QWidget *parent, const QString &path, const QByteArray &data)
{
	QSaveFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) {
		showError(parent, QCoreApplication::translate("EditorKit", "Save"),
			QCoreApplication::translate("EditorKit", "Could not save %1: %2").arg(QDir::toNativeSeparators(path), f.errorString()));
		return false;
	}
	return true;
}

void showError(QWidget *parent, const QString &title, const QString &message)
{
	QMessageBox::warning(parent, title, message);
}

bool askNumbers(QWidget *parent, const QString &title, QList<Field> &fields)
{
	QDialog d(parent);
	d.setWindowTitle(title);
	auto *form = new QFormLayout(&d);
	QList<QDoubleSpinBox *> boxes;
	for (const Field &f : fields) {
		auto *box = new QDoubleSpinBox(&d);
		box->setRange(f.min, f.max);
		box->setDecimals(f.decimals);
		box->setValue(f.value);
		box->setSuffix(f.suffix);
		box->setSingleStep(f.decimals > 0 ? 0.1 : 1);
		form->addRow(f.label, box);
		boxes << box;
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) {
		return false;
	}
	for (int i = 0; i < fields.size(); ++i) {
		fields[i].value = boxes[i]->value();
	}
	return true;
}

int askChoice(QWidget *parent, const QString &title, const QString &label, const QStringList &items, int current)
{
	QDialog d(parent);
	d.setWindowTitle(title);
	auto *form = new QFormLayout(&d);
	auto *combo = new QComboBox(&d);
	combo->addItems(items);
	combo->setCurrentIndex(qBound(0, current, int(items.size()) - 1));
	form->addRow(label, combo);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	return d.exec() == QDialog::Accepted ? combo->currentIndex() : -1;
}

} // namespace EditorKit

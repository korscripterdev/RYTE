#include "theme/ThemeEditor.h"
#include "ui/FlowLayout.h"
#include "theme/LanguagePackEditor.h"
#include <QColorDialog>
#include "editor/Languages.h"

#include "editor/CodeEditor.h"
#include "theme/ThemeManager.h"
#include "ui/Animations.h"

#include <QCheckBox>
#include <QCoreApplication>
#include "ui/ColorPicker.h"
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

const char *kPreviewCode = R"(// RYTE Theme Studio preview
#include <vector>
#include "ryte.h"

namespace ryte {

/* Every color here comes from your theme. */
template <typename T>
class Buffer final : public Base {
public:
    explicit Buffer(std::size_t size) : m_data(size) {}

    [[nodiscard]] int count() const noexcept {
        constexpr double ratio = 0.75;
        return static_cast<int>(m_data.size() * ratio);
    }

private:
    std::vector<T> m_data;
    bool m_dirty = false; // TODO: track edits
};

} // namespace ryte

@Deprecated
fun greet(name: String) = println("Hello, $name! ${0x1F}")
)";

QString colorText(const QColor &c)
{
	QString s = QStringLiteral("#%1%2%3").arg(c.red(), 2, 16, QLatin1Char('0')).arg(c.green(), 2, 16, QLatin1Char('0')).arg(c.blue(), 2, 16, QLatin1Char('0'));
	if (c.alpha() != 255) {
		s += QStringLiteral("%1").arg(c.alpha(), 2, 16, QLatin1Char('0'));
	}
	return s.toUpper();
}

QColor parseColor(const QString &text)
{
	QString v = text.trimmed();
	if (!v.startsWith(QLatin1Char('#'))) {
		v.prepend(QLatin1Char('#'));
	}
	if (v.size() == 9) {
		bool ok = false;
		const uint rgba = v.mid(1).toUInt(&ok, 16);
		if (ok) {
			return QColor((rgba >> 24) & 0xff, (rgba >> 16) & 0xff, (rgba >> 8) & 0xff, rgba & 0xff);
		}
		return {};
	}
	return QColor::fromString(v);
}

QIcon swatchIcon(const QColor &c)
{
	QPixmap pm(40, 22);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	QPainterPath path;
	path.addRoundedRect(QRectF(0.5, 0.5, 39, 21), 6, 6);
	p.setClipPath(path);
	for (int y = 0; y < 22; y += 5) {
		for (int x = 0; x < 40; x += 5) {
			p.fillRect(x, y, 5, 5, ((x + y) / 5) % 2 ? QColor(90, 90, 90) : QColor(170, 170, 170));
		}
	}
	p.fillRect(pm.rect(), c);
	p.setClipping(false);
	p.setPen(QPen(QColor(255, 255, 255, 60), 1));
	p.drawPath(path);
	return QIcon(pm);
}

QString slug(const QString &name)
{
	QString s = name.toLower();
	s.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
	s.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
	return s.isEmpty() ? QStringLiteral("custom-theme") : s;
}

} // namespace

ThemeEditor::ThemeEditor(QWidget *parent)
	: EditorTab(parent)
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(18, 14, 18, 10);
	root->setSpacing(10);

	auto *title = new QLabel(tr("Theme Studio"), this);
	title->setObjectName(QStringLiteral("Heading"));
	auto *subtitle = new QLabel(tr("Every change is previewed live across RYTE. Save to keep it, or export it to share."), this);
	subtitle->setObjectName(QStringLiteral("Muted"));
	root->addWidget(title);
	root->addWidget(subtitle);

	auto *bar = new FlowLayout(nullptr, 6, 6); // wraps instead of cutting the labels short in a narrow window
	m_themes = new QComboBox(this);
	m_themes->setMinimumWidth(220);
	auto *newButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("plus")), tr("New"), this);
	auto *saveButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("check"), RYTE_THEME.theme().color("accentText")), tr("Save"), this);
	saveButton->setObjectName(QStringLiteral("Primary"));
	auto *revertButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("undo")), tr("Revert"), this);
	auto *importButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("download")), tr("Import…"), this);
	auto *exportButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("upload")), tr("Export…"), this);
	auto *deleteButton = new QPushButton(RYTE_THEME.icon(QStringLiteral("trash")), tr("Delete"), this);
	bar->addWidget(m_themes);
	bar->addWidget(newButton);
	bar->addWidget(saveButton);
	bar->addWidget(revertButton);
	bar->addWidget(importButton);
	bar->addWidget(exportButton);
	bar->addWidget(deleteButton);
	root->addLayout(bar);

	auto *split = new QSplitter(Qt::Horizontal, this);
	m_scroll = new QScrollArea(split);
	m_scroll->setWidgetResizable(true);
	m_scroll->setFrameShape(QFrame::NoFrame);
	auto *previewBox = new QFrame(split);
	previewBox->setObjectName(QStringLiteral("Card"));
	auto *previewLayout = new QVBoxLayout(previewBox);
	previewLayout->setContentsMargins(8, 8, 8, 8);
	auto *previewTitle = new QLabel(tr("LIVE PREVIEW"), previewBox);
	previewTitle->setObjectName(QStringLiteral("PanelTitle"));
	m_preview = new CodeEditor(previewBox);
	m_preview->setLanguage(Languages::byId(QStringLiteral("cpp")));
	m_preview->setPlainText(QString::fromUtf8(kPreviewCode));
	previewLayout->addWidget(previewTitle);
	previewLayout->addWidget(m_preview, 1);
	split->addWidget(m_scroll);
	split->addWidget(previewBox);
	split->setStretchFactor(0, 3);
	split->setStretchFactor(1, 2);
	root->addWidget(split, 1);

	// At most one preview per frame while a slider or the color picker is dragged; the
	// application style sheet catches up when the edits pause (see ThemeManager::setTheme).
	m_applyTimer.setSingleShot(true);
	m_applyTimer.setInterval(16);
	connect(&m_applyTimer, &QTimer::timeout, this, [this] { RYTE_THEME.setTheme(m_working, false, true); });

	connect(m_themes, &QComboBox::activated, this, [this](int index) {
		const QString id = m_themes->itemData(index).toString();
		if (m_dirty && QMessageBox::question(this, tr("Discard changes"), tr("Discard unsaved changes to “%1”?").arg(m_working.name)) != QMessageBox::Yes) {
			reloadThemeList(m_working.id);
			return;
		}
		for (const Theme &t : RYTE_THEME.availableThemes()) {
			if (t.id == id) {
				loadTheme(t);
				RYTE_THEME.setTheme(t, true);
				return;
			}
		}
	});
	connect(newButton, &QPushButton::clicked, this, &ThemeEditor::newTheme);
	connect(saveButton, &QPushButton::clicked, this, &ThemeEditor::save);
	connect(revertButton, &QPushButton::clicked, this, &ThemeEditor::revert);
	connect(importButton, &QPushButton::clicked, this, &ThemeEditor::importTheme);
	connect(exportButton, &QPushButton::clicked, this, &ThemeEditor::exportTheme);
	connect(deleteButton, &QPushButton::clicked, this, &ThemeEditor::deleteTheme);

	loadTheme(RYTE_THEME.baseTheme());
}

void ThemeEditor::reloadThemeList(const QString &selectId)
{
	m_themes->blockSignals(true);
	m_themes->clear();
	for (const Theme &t : RYTE_THEME.availableThemes()) {
		m_themes->addItem(t.builtIn ? t.name : t.name + tr("  (custom)"), t.id);
	}
	const int idx = m_themes->findData(selectId);
	if (idx >= 0) {
		m_themes->setCurrentIndex(idx);
	}
	m_themes->blockSignals(false);
}

void ThemeEditor::loadTheme(const Theme &theme)
{
	m_working = theme;
	m_original = theme;
	setDirty(false);
	reloadThemeList(theme.id);
	rebuildForm();
}

void ThemeEditor::setDirty(bool dirty)
{
	if (m_dirty != dirty) {
		m_dirty = dirty;
		emit modificationChanged(dirty);
		emit titleChanged();
	}
}

void ThemeEditor::changed()
{
	setDirty(true);
	if (!m_applyTimer.isActive()) {
		m_applyTimer.start();
	}
}

QWidget *ThemeEditor::section(QVBoxLayout *parent, const QString &title, const QString &subtitle)
{
	auto *card = new QFrame;
	card->setObjectName(QStringLiteral("Card"));
	auto *layout = new QVBoxLayout(card);
	layout->setContentsMargins(16, 12, 16, 14);
	layout->setSpacing(8);
	auto *heading = new QLabel(title, card);
	QFont f = heading->font();
	f.setBold(true);
	f.setPixelSize(f.pixelSize() > 0 ? f.pixelSize() + 2 : 15);
	heading->setFont(f);
	layout->addWidget(heading);
	if (!subtitle.isEmpty()) {
		auto *sub = new QLabel(subtitle, card);
		sub->setObjectName(QStringLiteral("Muted"));
		sub->setWordWrap(true);
		layout->addWidget(sub);
	}
	parent->addWidget(card);
	return card;
}

QWidget *ThemeEditor::colorRow(const QString &key, const QString &label)
{
	auto *row = new QWidget;
	auto *layout = new QHBoxLayout(row);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *name = new QLabel(label, row);
	auto *swatch = new QToolButton(row);
	swatch->setIconSize(QSize(40, 22));
	swatch->setIcon(swatchIcon(m_working.color(key)));
	swatch->setToolTip(key);
	auto *hex = new QLineEdit(colorText(m_working.color(key)), row);
	hex->setFixedWidth(96);
	layout->addWidget(name, 1);
	layout->addWidget(hex);
	layout->addWidget(swatch);

	auto apply = [this, key, swatch, hex](const QColor &c, bool updateText) {
		if (!c.isValid()) {
			return;
		}
		m_working.colors[key] = c;
		swatch->setIcon(swatchIcon(c));
		if (updateText) {
			hex->setText(colorText(c));
		}
		changed();
	};
	connect(swatch, &QToolButton::clicked, row, [this, key, apply] {
		const QColor before = m_working.color(key);
		const QColor chosen = ColorPicker::getColor(before, this, QString(), [apply](const QColor &c) { apply(c, true); });
		apply(chosen.isValid() ? chosen : before, true);
	});
	connect(hex, &QLineEdit::editingFinished, row, [hex, apply] { apply(parseColor(hex->text()), true); });
	return row;
}

QWidget *ThemeEditor::sliderRow(const QString &label, int min, int max, int value, const QString &suffix, std::function<void(int)> apply)
{
	auto *row = new QWidget;
	auto *layout = new QHBoxLayout(row);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *name = new QLabel(label, row);
	name->setMinimumWidth(170);
	auto *slider = new QSlider(Qt::Horizontal, row);
	slider->setRange(min, max);
	slider->setValue(value);
	auto *spin = new QSpinBox(row);
	spin->setRange(min, max);
	spin->setValue(value);
	spin->setSuffix(suffix);
	spin->setFixedWidth(84);
	layout->addWidget(name);
	layout->addWidget(slider, 1);
	layout->addWidget(spin);
	connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
	connect(spin, &QSpinBox::valueChanged, slider, &QSlider::setValue);
	connect(spin, &QSpinBox::valueChanged, row, [this, apply](int v) {
		apply(v);
		changed();
	});
	return row;
}

void ThemeEditor::rebuildForm()
{
	auto *content = new QWidget;
	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(0, 0, 10, 20);
	layout->setSpacing(12);

	// Identity
	{
		auto *card = section(layout, tr("Identity"));
		auto *form = new QFormLayout;
		auto *name = new QLineEdit(m_working.name, card);
		auto *author = new QLineEdit(m_working.author, card);
		auto *dark = new QCheckBox(tr("Dark theme (affects native title bars and dialogs)"), card);
		dark->setChecked(m_working.dark);
		form->addRow(tr("Name"), name);
		form->addRow(tr("Author"), author);
		form->addRow(QString(), dark);
		static_cast<QVBoxLayout *>(card->layout())->addLayout(form);
		connect(name, &QLineEdit::textEdited, this, [this](const QString &v) { m_working.name = v; setDirty(true); });
		connect(author, &QLineEdit::textEdited, this, [this](const QString &v) { m_working.author = v; setDirty(true); });
		connect(dark, &QCheckBox::toggled, this, [this](bool v) { m_working.dark = v; changed(); });
	}

	// Colors, grouped.
	QMap<QString, QList<ThemeColorKey>> groups;
	QStringList order;
	for (const ThemeColorKey &k : Theme::colorKeys()) {
		if (!order.contains(k.group)) {
			order << k.group;
		}
		groups[k.group] << k;
	}
	for (const QString &group : order) {
		auto *card = section(layout, tr("%1 colors").arg(QCoreApplication::translate("ThemeColors", group.toUtf8().constData())), group == QLatin1String("Workbench")
				? tr("Tip: add an alpha channel (#RRGGBBAA) to make surfaces see-through.")
				: QString());
		auto *grid = new QGridLayout;
		grid->setHorizontalSpacing(24);
		grid->setVerticalSpacing(4);
		const QList<ThemeColorKey> keys = groups.value(group);
		for (int i = 0; i < keys.size(); ++i) {
			grid->addWidget(colorRow(keys.at(i).key, QCoreApplication::translate("ThemeColors", keys.at(i).label.toUtf8().constData())), i / 2, i % 2);
		}
		static_cast<QVBoxLayout *>(card->layout())->addLayout(grid);
	}

	// Syntax colors for one language
	{
		auto *card = section(layout, tr("Syntax colors per language"),
			tr("Give one language its own colors; the colors above stay for every other language."));
		auto *l = static_cast<QVBoxLayout *>(card->layout());
		auto *pick = new QComboBox(card);
		for (const LanguageDef *lang : Languages::all()) {
			pick->addItem(lang->name + (m_working.languageColors.contains(lang->id) ? QStringLiteral("  •") : QString()), lang->id);
		}
		const int remembered = pick->findData(m_languageForColors);
		pick->setCurrentIndex(remembered >= 0 ? remembered : qMax(0, pick->findData(QStringLiteral("python"))));
		l->addWidget(pick);
		auto *grid = new QGridLayout;
		grid->setHorizontalSpacing(24);
		grid->setVerticalSpacing(4);
		l->addLayout(grid);
		QList<ThemeColorKey> syntaxKeys;
		for (const ThemeColorKey &k : Theme::colorKeys()) {
			if (k.key.startsWith(QLatin1String("syntax"))) {
				syntaxKeys << k;
			}
		}
		const auto swatch = [](const QColor &c) {
			QPixmap pm(18, 18);
			pm.fill(Qt::transparent);
			QPainter p(&pm);
			p.setRenderHint(QPainter::Antialiasing);
			p.setPen(QColor(128, 128, 128, 140));
			p.setBrush(c);
			p.drawRoundedRect(QRectF(0.5, 0.5, 17, 17), 4, 4);
			return QIcon(pm);
		};
		auto fill = std::make_shared<std::function<void()>>();
		*fill = [this, pick, grid, syntaxKeys, swatch, fill] {
			while (QLayoutItem *item = grid->takeAt(0)) {
				delete item->widget();
				delete item;
			}
			const QString id = pick->currentData().toString();
			m_languageForColors = id;
			for (int i = 0; i < syntaxKeys.size(); ++i) {
				const QString key = syntaxKeys.at(i).key;
				const bool own = m_working.languageColors.value(id).contains(key);
				auto *row = new QWidget;
				auto *h = new QHBoxLayout(row);
				h->setContentsMargins(0, 0, 0, 0);
				auto *button = new QToolButton(row);
				button->setIcon(swatch(m_working.syntaxColor(key, id)));
				button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
				button->setText(QCoreApplication::translate("ThemeColors", syntaxKeys.at(i).label.toUtf8().constData()));
				button->setToolTip(own ? tr("Only for this language") : tr("The general color; click to give this language its own"));
				button->setAutoRaise(true);
				auto *reset = new QToolButton(row);
				reset->setIcon(RYTE_THEME.icon(QStringLiteral("undo")));
				reset->setToolTip(tr("Use the general color again"));
				reset->setAutoRaise(true);
				reset->setVisible(own);
				h->addWidget(button);
				h->addWidget(reset);
				h->addStretch(1);
				grid->addWidget(row, i / 2, i % 2);
				connect(button, &QToolButton::clicked, this, [this, id, key, fill] {
					const QColor c = QColorDialog::getColor(m_working.syntaxColor(key, id), this, tr("Color"), QColorDialog::ShowAlphaChannel);
					if (c.isValid()) {
						m_working.languageColors[id][key] = c;
						changed();
						QTimer::singleShot(0, this, [fill] { (*fill)(); });
					}
				});
				connect(reset, &QToolButton::clicked, this, [this, id, key, fill] {
					m_working.languageColors[id].remove(key);
					if (m_working.languageColors.value(id).isEmpty()) {
						m_working.languageColors.remove(id);
					}
					changed();
					QTimer::singleShot(0, this, [fill] { (*fill)(); });
				});
			}
		};
		connect(pick, &QComboBox::currentIndexChanged, this, [fill] { (*fill)(); });
		(*fill)();
	}

	// Language pack
	{
		auto *card = section(layout, tr("Language pack"), tr("Change any text of RYTE's interface in your language. Your wording is kept apart from RYTE's translation, so updates never overwrite it."));
		auto *edit = new QPushButton(tr("Edit Texts…"), card);
		edit->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
		static_cast<QVBoxLayout *>(card->layout())->addWidget(edit);
		connect(edit, &QPushButton::clicked, this, [this] {
			LanguagePackEditor dialog(this);
			dialog.exec();
		});
	}

	// Shape
	{
		auto *card = section(layout, tr("Shape"), tr("Corner roundness of every control, panel and popup."));
		auto *l = static_cast<QVBoxLayout *>(card->layout());
		l->addWidget(sliderRow(tr("Small radius (buttons, inputs)"), 0, 24, m_working.radiusSmall, QStringLiteral(" px"), [this](int v) { m_working.radiusSmall = v; }));
		l->addWidget(sliderRow(tr("Medium radius (tabs, cards)"), 0, 32, m_working.radiusMedium, QStringLiteral(" px"), [this](int v) { m_working.radiusMedium = v; }));
		l->addWidget(sliderRow(tr("Large radius (panels, popups)"), 0, 40, m_working.radiusLarge, QStringLiteral(" px"), [this](int v) { m_working.radiusLarge = v; }));
		l->addWidget(sliderRow(tr("Border width"), 0, 4, m_working.borderWidth, QStringLiteral(" px"), [this](int v) { m_working.borderWidth = v; }));
		l->addWidget(sliderRow(tr("Gap between panels"), 0, 20, m_working.panelGap, QStringLiteral(" px"), [this](int v) { m_working.panelGap = v; }));
	}

	// Transparency
	{
		auto *card = section(layout, tr("Transparency"), tr("Window opacity makes the whole window see-through; panel opacity lets the background image shine through."));
		auto *l = static_cast<QVBoxLayout *>(card->layout());
		l->addWidget(sliderRow(tr("Window opacity"), 20, 100, qRound(m_working.windowOpacity * 100), QStringLiteral(" %"), [this](int v) { m_working.windowOpacity = v / 100.0; }));
		l->addWidget(sliderRow(tr("Panel opacity"), 0, 100, qRound(m_working.panelOpacity * 100), QStringLiteral(" %"), [this](int v) { m_working.panelOpacity = v / 100.0; }));
	}

	// Background
	{
		auto *card = section(layout, tr("Background image"), tr("Shown behind all panels. Lower the panel opacity to reveal it."));
		auto *l = static_cast<QVBoxLayout *>(card->layout());
		auto *row = new QHBoxLayout;
		auto *path = new QLineEdit(m_working.backgroundImage, card);
		path->setPlaceholderText(tr("No image"));
		auto *browse = new QPushButton(RYTE_THEME.icon(QStringLiteral("image")), tr("Choose…"), card);
		auto *clear = new QPushButton(tr("Clear"), card);
		row->addWidget(path, 1);
		row->addWidget(browse);
		row->addWidget(clear);
		l->addLayout(row);
		l->addWidget(sliderRow(tr("Image opacity"), 0, 100, qRound(m_working.backgroundOpacity * 100), QStringLiteral(" %"), [this](int v) { m_working.backgroundOpacity = v / 100.0; }));
		auto *modeRow = new QHBoxLayout;
		auto *modeLabel = new QLabel(tr("Fit"), card);
		modeLabel->setMinimumWidth(170);
		auto *mode = new QComboBox(card);
		for (const QString &m : { QStringLiteral("cover"), QStringLiteral("contain"), QStringLiteral("stretch"), QStringLiteral("center"), QStringLiteral("tile") }) {
			mode->addItem(m, m);
		}
		mode->setCurrentIndex(qMax(0, mode->findData(m_working.backgroundMode)));
		modeRow->addWidget(modeLabel);
		modeRow->addWidget(mode, 1);
		l->addLayout(modeRow);
		connect(browse, &QPushButton::clicked, this, [this, path] {
			const QString file = QFileDialog::getOpenFileName(this, tr("Background image"), QString(), tr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"));
			if (!file.isEmpty()) {
				path->setText(file);
				m_working.backgroundImage = file;
				changed();
			}
		});
		connect(clear, &QPushButton::clicked, this, [this, path] {
			path->clear();
			m_working.backgroundImage.clear();
			changed();
		});
		connect(path, &QLineEdit::editingFinished, this, [this, path] { m_working.backgroundImage = path->text(); changed(); });
		connect(mode, &QComboBox::currentIndexChanged, this, [this, mode] { m_working.backgroundMode = mode->currentData().toString(); changed(); });
	}

	// Icons
	{
		auto *card = section(layout, tr("Icons"), tr("Recolor icons with the Workbench colors above, or replace any icon with your own SVG/PNG."));
		auto *l = static_cast<QVBoxLayout *>(card->layout());
		l->addWidget(sliderRow(tr("Activity bar icon size"), 14, 36, m_working.iconSize, QStringLiteral(" px"), [this](int v) { m_working.iconSize = v; }));
		auto *grid = new QGridLayout;
		grid->setSpacing(6);
		int i = 0;
		for (const QString &name : ThemeManager::iconNames()) {
			auto *cell = new QFrame(card);
			auto *cellLayout = new QHBoxLayout(cell);
			cellLayout->setContentsMargins(4, 2, 4, 2);
			auto *preview = new QLabel(cell);
			preview->setPixmap(RYTE_THEME.pixmap(name, 20));
			auto *label = new QLabel(name, cell);
			label->setMinimumWidth(90);
			auto *replace = new QToolButton(cell);
			replace->setText(tr("Replace"));
			auto *reset = new QToolButton(cell);
			reset->setIcon(RYTE_THEME.icon(QStringLiteral("undo")));
			reset->setToolTip(tr("Use the built-in icon"));
			reset->setVisible(m_working.iconOverrides.contains(name));
			cellLayout->addWidget(preview);
			cellLayout->addWidget(label, 1);
			cellLayout->addWidget(replace);
			cellLayout->addWidget(reset);
			grid->addWidget(cell, i / 2, i % 2);
			++i;
			connect(replace, &QToolButton::clicked, this, [this, name, preview, reset] {
				const QString file = QFileDialog::getOpenFileName(this, tr("Icon for “%1”").arg(name), QString(), tr("Icons (*.svg *.png)"));
				if (file.isEmpty()) {
					return;
				}
				m_working.iconOverrides[name] = file;
				reset->show();
				changed();
				QTimer::singleShot(80, preview, [preview, name] { preview->setPixmap(RYTE_THEME.pixmap(name, 20)); });
			});
			connect(reset, &QToolButton::clicked, this, [this, name, preview, reset] {
				m_working.iconOverrides.remove(name);
				reset->hide();
				changed();
				QTimer::singleShot(80, preview, [preview, name] { preview->setPixmap(RYTE_THEME.pixmap(name, 20)); });
			});
		}
		l->addLayout(grid);
	}

	// Fonts
	{
		auto *card = section(layout, tr("Fonts"));
		auto *form = new QFormLayout;
		auto *ui = new QFontComboBox(card);
		if (!m_working.uiFontFamily.isEmpty()) {
			ui->setCurrentFont(QFont(m_working.uiFontFamily));
		}
		auto *uiSize = new QSpinBox(card);
		uiSize->setRange(9, 24);
		uiSize->setValue(m_working.uiFontSize);
		uiSize->setSuffix(QStringLiteral(" px"));
		auto *editor = new QFontComboBox(card);
		editor->setFontFilters(QFontComboBox::MonospacedFonts);
		editor->setCurrentFont(RYTE_THEME.editorFont());
		auto *editorSize = new QSpinBox(card);
		editorSize->setRange(8, 40);
		editorSize->setValue(m_working.editorFontSize);
		editorSize->setSuffix(QStringLiteral(" px"));
		auto *resetUi = new QPushButton(tr("Use system UI font"), card);
		form->addRow(tr("Interface font"), ui);
		form->addRow(tr("Interface size"), uiSize);
		form->addRow(QString(), resetUi);
		form->addRow(tr("Editor font"), editor);
		form->addRow(tr("Editor size"), editorSize);
		static_cast<QVBoxLayout *>(card->layout())->addLayout(form);
		connect(ui, &QFontComboBox::currentFontChanged, this, [this](const QFont &f) { m_working.uiFontFamily = f.family(); changed(); });
		connect(resetUi, &QPushButton::clicked, this, [this] { m_working.uiFontFamily.clear(); changed(); });
		connect(uiSize, &QSpinBox::valueChanged, this, [this](int v) { m_working.uiFontSize = v; changed(); });
		connect(editor, &QFontComboBox::currentFontChanged, this, [this](const QFont &f) { m_working.editorFontFamily = f.family(); changed(); });
		connect(editorSize, &QSpinBox::valueChanged, this, [this](int v) { m_working.editorFontSize = v; changed(); });
	}

	// Motion
	{
		auto *card = section(layout, tr("Motion"), tr("Animations for panels, tabs, popups, notifications, the caret and scrolling."));
		auto *l = static_cast<QVBoxLayout *>(card->layout());
		auto *enabled = new QCheckBox(tr("Enable animations"), card);
		enabled->setChecked(m_working.animations);
		l->addWidget(enabled);
		l->addWidget(sliderRow(tr("Duration"), 60, 800, m_working.animationMs, QStringLiteral(" ms"), [this](int v) { m_working.animationMs = v; }));
		auto *easingRow = new QHBoxLayout;
		auto *easingLabel = new QLabel(tr("Easing"), card);
		easingLabel->setMinimumWidth(170);
		auto *easing = new QComboBox(card);
		easing->addItems(Theme::easingNames());
		easing->setCurrentText(m_working.easing);
		easingRow->addWidget(easingLabel);
		easingRow->addWidget(easing, 1);
		l->addLayout(easingRow);
		auto *caret = new QCheckBox(tr("Smooth caret movement"), card);
		caret->setChecked(m_working.smoothCaret);
		auto *fade = new QCheckBox(tr("Fading caret blink"), card);
		fade->setChecked(m_working.caretFade);
		auto *scroll = new QCheckBox(tr("Smooth scrolling"), card);
		scroll->setChecked(m_working.smoothScroll);
		l->addWidget(caret);
		l->addWidget(fade);
		l->addWidget(scroll);
		auto *demo = new QPushButton(tr("Preview animation"), card);
		l->addWidget(demo);
		connect(enabled, &QCheckBox::toggled, this, [this](bool v) { m_working.animations = v; changed(); });
		connect(easing, &QComboBox::currentTextChanged, this, [this](const QString &v) { m_working.easing = v; changed(); });
		connect(caret, &QCheckBox::toggled, this, [this](bool v) { m_working.smoothCaret = v; changed(); });
		connect(fade, &QCheckBox::toggled, this, [this](bool v) { m_working.caretFade = v; changed(); });
		connect(scroll, &QCheckBox::toggled, this, [this](bool v) { m_working.smoothScroll = v; changed(); });
		connect(demo, &QPushButton::clicked, this, [this] {
			QWidget *preview = m_preview->parentWidget();
			Anim::popIn(preview, 24, 360);
		});
	}

	layout->addStretch();
	QWidget *old = m_scroll->takeWidget();
	m_scroll->setWidget(content);
	if (old) {
		old->deleteLater();
	}
}

bool ThemeEditor::save()
{
	if (m_working.builtIn) {
		bool ok = false;
		const QString name = QInputDialog::getText(this, tr("Save as new theme"),
			tr("Built-in themes can't be overwritten. Name for your copy:"), QLineEdit::Normal, m_working.name + tr(" Custom"), &ok).trimmed();
		if (!ok || name.isEmpty()) {
			return false;
		}
		m_working.name = name;
		m_working.id = slug(name);
		m_working.builtIn = false;
	}
	QString error;
	if (!RYTE_THEME.saveUserTheme(m_working, &error)) {
		QMessageBox::warning(this, tr("Save theme"), tr("Could not save the theme: %1").arg(error));
		return false;
	}
	RYTE_THEME.setTheme(m_working, true);
	m_original = m_working;
	setDirty(false);
	reloadThemeList(m_working.id);
	return true;
}

void ThemeEditor::revert()
{
	m_working = m_original;
	RYTE_THEME.setTheme(m_original, false);
	setDirty(false);
	rebuildForm();
}

void ThemeEditor::newTheme()
{
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("New theme"), tr("Theme name (starts as a copy of the current one):"),
		QLineEdit::Normal, tr("My Theme"), &ok).trimmed();
	if (!ok || name.isEmpty()) {
		return;
	}
	Theme t = m_working;
	t.name = name;
	t.id = slug(name);
	t.author = QStringLiteral("korscripterdev");
	t.builtIn = false;
	RYTE_THEME.saveUserTheme(t);
	RYTE_THEME.setTheme(t, true);
	loadTheme(t);
}

void ThemeEditor::importTheme()
{
	const QString file = QFileDialog::getOpenFileName(this, tr("Import theme"), QString(), tr("RYTE themes (*.json)"));
	if (file.isEmpty()) {
		return;
	}
	Theme t;
	QString error;
	if (!RYTE_THEME.importTheme(file, &t, &error)) {
		QMessageBox::warning(this, tr("Import theme"), tr("Not a valid theme file: %1").arg(error));
		return;
	}
	t.builtIn = false;
	RYTE_THEME.saveUserTheme(t);
	RYTE_THEME.setTheme(t, true);
	loadTheme(t);
}

void ThemeEditor::exportTheme()
{
	const QString file = QFileDialog::getSaveFileName(this, tr("Export theme"), m_working.id + QStringLiteral(".json"), tr("RYTE themes (*.json)"));
	if (file.isEmpty()) {
		return;
	}
	QString error;
	if (!RYTE_THEME.exportTheme(m_working, file, &error)) {
		QMessageBox::warning(this, tr("Export theme"), error);
	}
}

void ThemeEditor::deleteTheme()
{
	if (m_working.builtIn) {
		QMessageBox::information(this, tr("Delete theme"), tr("Built-in themes can't be deleted."));
		return;
	}
	if (QMessageBox::question(this, tr("Delete theme"), tr("Delete “%1”?").arg(m_working.name)) != QMessageBox::Yes) {
		return;
	}
	RYTE_THEME.deleteUserTheme(m_working.id);
	Theme fallback = Theme::oledDefaults();
	fallback.builtIn = true;
	RYTE_THEME.setTheme(fallback, true);
	loadTheme(fallback);
}

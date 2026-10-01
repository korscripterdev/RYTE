#pragma once

#include <QColor>
#include <QDialog>
#include <functional>

class QLineEdit;
class QSpinBox;
class QGridLayout;

namespace ColorPickerParts {
class SatValPlane;
class Strip;
class Swatch;
}

// RYTE's color picker: saturation/value plane, hue and alpha strips, hex and
// RGBA fields, theme and recent swatches, and a screen eyedropper.
class ColorPicker : public QDialog
{
	Q_OBJECT

public:
	explicit ColorPicker(const QColor &initial, QWidget *parent = nullptr);

	QColor color() const { return m_color; }
	void setColor(const QColor &color);

	// Returns the chosen color, or an invalid color when cancelled. `live` is
	// called while the user drags so callers can preview the change.
	static QColor getColor(const QColor &initial, QWidget *parent, const QString &title = QString(),
		std::function<void(const QColor &)> live = {});

signals:
	void colorChanged(const QColor &color);

protected:
	void keyPressEvent(QKeyEvent *event) override;

private:
	void sync(QObject *source);
	void pickFromScreen();
	void rememberRecent();
	void buildRecent();

	QColor m_initial;
	QColor m_color;
	qreal m_hue = 0; // kept separately so it survives grey colors
	bool m_syncing = false;
	ColorPickerParts::SatValPlane *m_plane;
	ColorPickerParts::Strip *m_hueStrip;
	ColorPickerParts::Strip *m_alphaStrip;
	ColorPickerParts::Swatch *m_preview;
	QLineEdit *m_hex;
	QSpinBox *m_r;
	QSpinBox *m_g;
	QSpinBox *m_b;
	QSpinBox *m_a;
	QGridLayout *m_recentGrid;
};

#pragma once

#include "editor/EditorTab.h"
#include "office/Audio.h"
#include "office/Dxf.h"
#include "office/Mesh.h"
#include "office/OfficeDoc.h"

class QLabel;
class QListWidget;
class QStackedWidget;
class QTabWidget;
class QTextBrowser;

// Designer Studio viewers for the formats of Phase 10. Each reads with the modules in office/ and
// shows plainly what it could not read.

// .docx .hwpx .hwp .xlsx .pptx: text, tables, sheets and slides; export to Markdown, HTML or CSV.
class OfficeViewer : public EditorTab
{
	Q_OBJECT
public:
	explicit OfficeViewer(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("file"); }
	void reload() override;
	static bool handles(const QString &path);

private:
	void exportAs();
	QString m_path;
	Office::TextDocument m_doc;
	QList<Office::Sheet> m_sheets;
	QList<Office::Slide> m_slides;
	QLabel *m_info;
	QStackedWidget *m_stack;
	QTextBrowser *m_text;
	QTabWidget *m_sheetTabs;
	QListWidget *m_slideList;
	QTextBrowser *m_slideView;
};

// .obj .stl .ply: drag to turn, wheel to zoom.
class ModelViewer : public EditorTab
{
	Q_OBJECT
public:
	explicit ModelViewer(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("image"); }
	void reload() override;
	static bool handles(const QString &path);

private:
	QString m_path;
	Mesh::Model m_model;
	QWidget *m_canvas;
	QLabel *m_info;
};

// .dxf: drag to pan, wheel to zoom, layers on and off; export SVG or PNG.
class DrawingViewer : public EditorTab
{
	Q_OBJECT
public:
	explicit DrawingViewer(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("image"); }
	void reload() override;

private:
	void exportAs();
	QString m_path;
	Dxf::Drawing m_drawing;
	QWidget *m_canvas;
	QListWidget *m_layers;
	QLabel *m_info;
};

// A sound's waveform: drag to choose a part, then play nothing but cut it out (WAV by RYTE itself,
// other formats with ffmpeg).
class WaveformView : public EditorTab
{
	Q_OBJECT
public:
	explicit WaveformView(const QString &path, QWidget *parent = nullptr);
	QString filePath() const override { return m_path; }
	QString title() const override;
	QString iconName() const override { return QStringLiteral("music"); }
	void reload() override;

private:
	void setPeaks(const QList<float> &peaks, double seconds);
	QString m_path;
	QWidget *m_canvas;
	QLabel *m_info;
};

namespace MediaTools {
// Asks for the part and the output file, then cuts it: WAV in RYTE, everything else with ffmpeg.
void trimDialog(QWidget *parent, const QString &path, double from = 0, double to = -1);
}

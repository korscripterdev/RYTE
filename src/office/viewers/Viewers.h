#pragma once

#include "editor/EditorTab.h"
#include "office/cad/Dxf.h"
#include "office/model3d/Mesh.h"
#include "office/viewers/OfficeDoc.h"

class QLabel;
class QListWidget;
class QStackedWidget;
class QTabWidget;
class QTextBrowser;

// Designer Studio's read-only viewers (when *Settings › Office, 3D & CAD › Edit…* is off). Each
// reads with the modules in office/ and shows plainly what it could not read. One file each:
// OfficeViewer.cpp, ModelViewer.cpp, DrawingViewer.cpp.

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

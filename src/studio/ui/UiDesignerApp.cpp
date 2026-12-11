// UI Designer › running the design as an app: window settings, scripts, Run App.
#include "studio/ui/UiDesigner.h"

#include "office/common/EditorKit.h"
#include "studio/ui/AppRunner.h"

#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

void UiDesigner::runApp()
{
	QString error;
	if (!AppRunner::run(m_doc, QFileInfo(m_path).absolutePath(), &error)) {
		EditorKit::showError(this, tr("Run App"), error);
	}
}

void UiDesigner::windowSettings()
{
	QDialog d(this);
	d.setWindowTitle(tr("App Window"));
	auto *form = new QFormLayout(&d);
	const QJsonObject w = m_doc.window;
	auto *frameless = new QCheckBox(tr("Frameless (the app draws its own window)"), &d);
	frameless->setChecked(w.value(QStringLiteral("frameless")).toBool());
	auto *titleBar = new QCheckBox(tr("Own title bar with close and minimise (frameless)"), &d);
	titleBar->setChecked(w.value(QStringLiteral("titleBar")).toBool(true));
	auto *resizable = new QCheckBox(tr("Resizable"), &d);
	resizable->setChecked(w.value(QStringLiteral("resizable")).toBool(true));
	auto *onTop = new QCheckBox(tr("Always on top"), &d);
	onTop->setChecked(w.value(QStringLiteral("alwaysOnTop")).toBool());
	auto *border = new QDoubleSpinBox(&d);
	border->setRange(0, 40);
	border->setValue(w.value(QStringLiteral("borderWidth")).toDouble(0));
	border->setSuffix(tr(" px"));
	auto *radius = new QDoubleSpinBox(&d);
	radius->setRange(0, 200);
	radius->setValue(w.value(QStringLiteral("radius")).toDouble(0));
	radius->setSuffix(tr(" px"));
	auto *opacity = new QDoubleSpinBox(&d);
	opacity->setRange(0.2, 1);
	opacity->setSingleStep(0.05);
	opacity->setValue(w.value(QStringLiteral("opacity")).toDouble(1));
	QJsonObject colors { { "borderColor", w.value(QStringLiteral("borderColor")).toString(QStringLiteral("#3a3f4b")) },
		{ "titleBackground", w.value(QStringLiteral("titleBackground")).toString(QStringLiteral("#2b2f3a")) },
		{ "titleColor", w.value(QStringLiteral("titleColor")).toString(QStringLiteral("#ffffff")) } };
	form->addRow(frameless);
	form->addRow(titleBar);
	form->addRow(resizable);
	form->addRow(onTop);
	form->addRow(tr("Border width"), border);
	form->addRow(tr("Corner radius"), radius);
	form->addRow(tr("Window opacity"), opacity);
	const QList<QPair<QString, QString>> colorRows { { QStringLiteral("borderColor"), tr("Border colour") }, { QStringLiteral("titleBackground"), tr("Title bar colour") },
		{ QStringLiteral("titleColor"), tr("Title text colour") } };
	for (const auto &row : colorRows) {
		auto *b = new QToolButton(&d);
		b->setText(colors.value(row.first).toString());
		EditorKit::setSwatch(b, QColor(b->text()));
		const QString key = row.first;
		connect(b, &QToolButton::clicked, &d, [&colors, b, key, &d] {
			const QColor c = EditorKit::pickColor(&d, QColor(b->text()), key);
			if (!c.isValid()) return;
			b->setText(c.name());
			EditorKit::setSwatch(b, c);
			colors.insert(key, c.name());
		});
		form->addRow(row.second, b);
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) {
		return;
	}
	QJsonObject out = colors;
	out.insert(QStringLiteral("frameless"), frameless->isChecked());
	out.insert(QStringLiteral("titleBar"), titleBar->isChecked());
	out.insert(QStringLiteral("resizable"), resizable->isChecked());
	out.insert(QStringLiteral("alwaysOnTop"), onTop->isChecked());
	out.insert(QStringLiteral("borderWidth"), border->value());
	out.insert(QStringLiteral("radius"), radius->value());
	out.insert(QStringLiteral("opacity"), opacity->value());
	change([out](UiDocument::Document &doc) { doc.window = out; });
}

namespace {

// A code box; false when cancelled.
bool editCode(QWidget *parent, const QString &title, const QString &hint, QString *code)
{
	QDialog d(parent);
	d.setWindowTitle(title);
	auto *l = new QVBoxLayout(&d);
	auto *label = new QLabel(hint, &d);
	label->setWordWrap(true);
	label->setObjectName(QStringLiteral("Muted"));
	auto *edit = new QPlainTextEdit(*code, &d);
	edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	edit->setMinimumSize(560, 300);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &d);
	l->addWidget(label);
	l->addWidget(edit, 1);
	l->addWidget(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted) return false;
	*code = edit->toPlainText();
	return true;
}

} // namespace

void UiDesigner::editAppScript()
{
	QString code = m_doc.script;
	if (!editCode(this, tr("App Script"),
			tr("JavaScript run when the app starts. app.text(\"name\"), app.setText(\"name\", \"…\"), app.value(\"input\"), app.show/hide(\"name\"), "
			   "app.setColor/setBackground(\"name\", \"#hex\"), app.navigate(\"screen\"), app.message(\"…\"), app.setTitle(\"…\"), app.close(), app.vars."),
			&code)) {
		return;
	}
	change([code](UiDocument::Document &doc) { doc.script = code; });
}

void UiDesigner::editClickScript()
{
	const int i = indexOf(m_selected);
	if (i < 0) {
		EditorKit::showError(this, tr("Click Script"), tr("Select an element first"));
		return;
	}
	QString code = m_doc.elements[i].onClick;
	if (!editCode(this, tr("Click Script: %1").arg(m_doc.elements[i].name),
			tr("JavaScript run when this element is clicked in the running app; `self` is its name. Example: app.setText(\"result\", app.value(\"name\") + \"!\")"), &code)) {
		return;
	}
	const QString id = m_selected;
	change([id, code](UiDocument::Document &doc) {
		for (UiDocument::Element &e : doc.elements) {
			if (e.id == id) e.onClick = code;
		}
	});
}

QJsonObject UiDesigner::scriptState(const QJsonObject &) const
{
	QJsonObject state = QJsonDocument::fromJson(UiDocument::toJson(m_doc)).object();
	state.insert(QStringLiteral("selected"), m_selected);
	state.insert(QStringLiteral("path"), m_path);
	return state;
}

bool UiDesigner::scriptApply(const QJsonObject &operations, QJsonObject *result, QString *error)
{
	UiDocument::Document next = m_doc;
	QStringList summary;
	for (const QJsonValue &v : operations.value(QStringLiteral("operations")).toArray()) {
		QJsonObject o = v.toObject();
		if (o.contains(QStringLiteral("window"))) {
			next.window = o.take(QStringLiteral("window")).toObject();
			summary << QStringLiteral("window");
		}
		if (o.contains(QStringLiteral("script"))) {
			next.script = o.take(QStringLiteral("script")).toString();
			summary << QStringLiteral("script");
		}
		o.remove(QStringLiteral("op"));
		if (!o.isEmpty() && !UiDocument::applyChanges(next, o, &summary, error)) {
			return false;
		}
	}
	if (summary.isEmpty()) {
		if (error) *error = QStringLiteral("no changes");
		return false;
	}
	change([&](UiDocument::Document &d) { d = next; });
	if (result) *result = QJsonObject { { "summary", QJsonArray::fromStringList(summary) } };
	return true;
}

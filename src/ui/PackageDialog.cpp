#include "ui/PackageDialog.h"

#include "core/Packager.h"
#include "theme/ThemeManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace PackageDialog {

namespace {

QString tr(const char *text)
{
	return QCoreApplication::translate("PackageDialog", text);
}

// Programs inside a folder: files that can run (or .exe), nearest first.
QStringList programsIn(const QString &dir)
{
	QStringList out;
	QDirIterator it(dir, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
	for (int seen = 0; it.hasNext() && seen < 5000 && out.size() < 200; ++seen) {
		const QFileInfo fi(it.next());
		const QString rel = QDir(dir).relativeFilePath(fi.filePath());
		if (rel.contains(QLatin1String(".app/")) || rel.contains(QLatin1String("/.git/"))) {
			continue;
		}
		const QString suffix = fi.suffix().toLower();
		if (suffix == QLatin1String("exe") || (fi.isExecutable() && suffix != QLatin1String("dylib") && suffix != QLatin1String("so") && suffix != QLatin1String("dll"))) {
			out << rel;
		}
	}
	std::sort(out.begin(), out.end(), [](const QString &a, const QString &b) { return a.count(QLatin1Char('/')) != b.count(QLatin1Char('/')) ? a.count(QLatin1Char('/')) < b.count(QLatin1Char('/')) : a < b; });
	return out;
}

QWidget *withBrowse(QLineEdit *edit, const QList<QToolButton *> &buttons)
{
	auto *row = new QWidget;
	auto *h = new QHBoxLayout(row);
	h->setContentsMargins(0, 0, 0, 0);
	h->addWidget(edit, 1);
	for (QToolButton *b : buttons) {
		h->addWidget(b);
	}
	return row;
}

QToolButton *browseButton(const QString &icon, const QString &tip)
{
	auto *b = new QToolButton;
	b->setIcon(RYTE_THEME.icon(icon));
	b->setToolTip(tip);
	b->setAccessibleName(tip);
	return b;
}

} // namespace

void open(QWidget *parent, const QString &input)
{
	QDialog dialog(parent);
	dialog.setWindowTitle(tr("Package Program"));
	dialog.setMinimumWidth(560);
	auto *layout = new QVBoxLayout(&dialog);
	auto *intro = new QLabel(tr("Choose the built program (one file, or the folder with everything it needs) and what to make from it."), &dialog);
	intro->setWordWrap(true);
	intro->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(intro);
	auto *form = new QFormLayout;
	layout->addLayout(form);

	auto *program = new QLineEdit(input, &dialog);
	auto *pickFile = browseButton(QStringLiteral("file"), tr("Choose a File…"));
	auto *pickFolder = browseButton(QStringLiteral("folder"), tr("Choose a Folder…"));
	form->addRow(tr("Program:"), withBrowse(program, { pickFile, pickFolder }));
	auto *start = new QComboBox(&dialog);
	start->setEditable(true);
	form->addRow(tr("Start:"), start);
	auto *name = new QLineEdit(&dialog);
	form->addRow(tr("Name:"), name);
	auto *version = new QLineEdit(QStringLiteral("1.0.0"), &dialog);
	form->addRow(tr("Version:"), version);
	auto *id = new QLineEdit(&dialog);
	id->setPlaceholderText(QStringLiteral("com.example.app"));
	form->addRow(tr("Identifier:"), id);
	auto *description = new QLineEdit(&dialog);
	form->addRow(tr("Description:"), description);
	auto *maintainer = new QLineEdit(&dialog);
	maintainer->setPlaceholderText(tr("Name <mail@example.com>"));
	form->addRow(tr("Maintainer:"), maintainer);
	auto *icon = new QLineEdit(&dialog);
	icon->setPlaceholderText(tr("None"));
	auto *pickIcon = browseButton(QStringLiteral("image"), tr("Choose an Icon…"));
	form->addRow(tr("Icon (PNG):"), withBrowse(icon, { pickIcon }));
	auto *outDir = new QLineEdit(&dialog);
	auto *pickOut = browseButton(QStringLiteral("folder"), tr("Choose a Folder…"));
	form->addRow(tr("Save in:"), withBrowse(outDir, { pickOut }));

	QList<std::pair<Packager::Kind, QCheckBox *>> boxes;
	auto *formats = new QVBoxLayout;
	for (Packager::Kind k : Packager::kinds()) {
		auto *box = new QCheckBox(Packager::label(k), &dialog);
		const QString missing = Packager::missingTool(k);
		if (!missing.isEmpty()) {
			box->setEnabled(false);
			box->setToolTip(missing);
			box->setText(Packager::label(k) + QStringLiteral(" — ") + missing);
		}
#ifdef Q_OS_MACOS
		box->setChecked(missing.isEmpty() && (k == Packager::Kind::MacApp || k == Packager::Kind::Dmg));
#elif defined(Q_OS_WIN)
		box->setChecked(missing.isEmpty() && k == Packager::Kind::WindowsInstaller);
#else
		box->setChecked(missing.isEmpty() && k == Packager::Kind::Deb);
#endif
		formats->addWidget(box);
		boxes.append({ k, box });
	}
	form->addRow(tr("Make:"), formats);
	auto *note = new QLabel(tr("A program built for one system only runs there: package a Windows build as .exe, a Linux build as .deb or .pkg.tar.zst, a macOS build as .app or .dmg."), &dialog);
	note->setWordWrap(true);
	note->setObjectName(QStringLiteral("Muted"));
	layout->addWidget(note);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Package"));
	layout->addWidget(buttons);

	const auto inputChanged = [&] {
		const QFileInfo fi(program->text().trimmed());
		const bool folder = fi.isDir() && fi.suffix().compare(QLatin1String("app"), Qt::CaseInsensitive) != 0;
		start->clear();
		if (folder) {
			start->addItems(programsIn(fi.absoluteFilePath()));
		}
		start->setEnabled(folder);
		if (fi.exists()) {
			if (name->text().isEmpty() || name->isModified() == false) {
				name->setText(fi.completeBaseName());
			}
			if (outDir->text().isEmpty()) {
				outDir->setText(QDir(fi.absolutePath()).filePath(QStringLiteral("packages")));
			}
		}
	};
	const auto update = [&] {
		bool any = false;
		for (const auto &[k, box] : boxes) {
			any = any || box->isChecked();
		}
		const QFileInfo fi(program->text().trimmed());
		buttons->button(QDialogButtonBox::Ok)->setEnabled(any && fi.exists() && !name->text().trimmed().isEmpty() && !outDir->text().trimmed().isEmpty()
			&& (!start->isEnabled() || !start->currentText().trimmed().isEmpty()));
	};
	QObject::connect(program, &QLineEdit::textChanged, &dialog, [&] {
		inputChanged();
		update();
	});
	for (QLineEdit *e : { name, outDir }) {
		QObject::connect(e, &QLineEdit::textChanged, &dialog, update);
	}
	QObject::connect(start, &QComboBox::currentTextChanged, &dialog, update);
	for (const auto &[k, box] : boxes) {
		QObject::connect(box, &QCheckBox::toggled, &dialog, update);
	}
	QObject::connect(pickFile, &QToolButton::clicked, &dialog, [&] {
		const QString f = QFileDialog::getOpenFileName(&dialog, tr("Choose a File…"), QFileInfo(program->text()).absolutePath());
		if (!f.isEmpty()) {
			program->setText(f);
		}
	});
	QObject::connect(pickFolder, &QToolButton::clicked, &dialog, [&] {
		const QString f = QFileDialog::getExistingDirectory(&dialog, tr("Choose a Folder…"), program->text());
		if (!f.isEmpty()) {
			program->setText(f);
		}
	});
	QObject::connect(pickIcon, &QToolButton::clicked, &dialog, [&] {
		const QString f = QFileDialog::getOpenFileName(&dialog, tr("Choose an Icon…"), QString(), tr("PNG images (*.png)"));
		if (!f.isEmpty()) {
			icon->setText(f);
		}
	});
	QObject::connect(pickOut, &QToolButton::clicked, &dialog, [&] {
		const QString f = QFileDialog::getExistingDirectory(&dialog, tr("Choose a Folder…"), outDir->text());
		if (!f.isEmpty()) {
			outDir->setText(f);
		}
	});
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	inputChanged();
	update();
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}

	Packager::Spec spec;
	spec.input = QFileInfo(program->text().trimmed()).absoluteFilePath();
	spec.executable = start->isEnabled() ? start->currentText().trimmed() : QString();
	spec.name = name->text().trimmed();
	spec.version = version->text().trimmed();
	spec.id = id->text().trimmed();
	spec.description = description->text().trimmed();
	spec.maintainer = maintainer->text().trimmed();
	spec.icon = icon->text().trimmed();
	const QString out = outDir->text().trimmed();
	QList<Packager::Kind> chosen;
	for (const auto &[k, box] : boxes) {
		if (box->isChecked()) {
			chosen << k;
		}
	}

	QProgressDialog progress(tr("Packaging %1…").arg(spec.name), QString(), 0, 0, parent);
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(300);
	progress.setCancelButton(nullptr);
	using Results = QList<std::pair<bool, QString>>;
	QFutureWatcher<Results> watcher;
	QEventLoop loop;
	QObject::connect(&watcher, &QFutureWatcher<Results>::finished, &loop, &QEventLoop::quit);
	watcher.setFuture(QtConcurrent::run([spec, chosen, out] {
		Results results;
		for (Packager::Kind k : chosen) {
			QString path, error;
			const bool ok = Packager::build(spec, k, out, &path, &error);
			results.append({ ok, ok ? tr("Made %1").arg(QFileInfo(path).fileName()) : tr("Not made: %1 (%2)").arg(Packager::label(k), error) });
		}
		return results;
	}));
	if (!watcher.isFinished()) {
		loop.exec();
	}
	progress.close();
	QStringList lines;
	bool failed = false;
	for (const auto &[ok, line] : watcher.result()) {
		failed = failed || !ok;
		lines << line;
	}
	QMessageBox box(failed ? QMessageBox::Warning : QMessageBox::Information, tr("Package Program"), failed ? tr("Some packages could not be made.") : tr("Packages are ready."),
		QMessageBox::Ok, parent);
	box.setInformativeText(lines.join(QLatin1Char('\n')));
	QPushButton *show = box.addButton(tr("Open Folder"), QMessageBox::ActionRole);
	box.exec();
	if (box.clickedButton() == show) {
		QDesktopServices::openUrl(QUrl::fromLocalFile(out));
	}
}

} // namespace PackageDialog

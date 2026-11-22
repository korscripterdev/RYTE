#include "ui/ArchiveViewer.h"

#include "theme/ThemeManager.h"

#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QStandardPaths>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace {

// Runs `work` on another thread behind a busy dialog, so a large archive doesn't freeze the window.
template<typename T>
T busy(QWidget *parent, const QString &label, std::function<T()> work)
{
	QProgressDialog progress(label, QString(), 0, 0, parent);
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(400);
	progress.setCancelButton(nullptr);
	QFutureWatcher<T> watcher;
	QEventLoop loop;
	QObject::connect(&watcher, &QFutureWatcher<T>::finished, &loop, &QEventLoop::quit);
	watcher.setFuture(QtConcurrent::run(work));
	if (!watcher.isFinished()) {
		loop.exec();
	}
	return watcher.result();
}

QString sizeText(qint64 bytes)
{
	return bytes < 0 ? QString() : QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

} // namespace

ArchiveViewer::ArchiveViewer(const QString &path, QWidget *parent)
	: EditorTab(parent)
	, m_path(path)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 10, 12, 10);
	auto *bar = new QHBoxLayout;
	const auto button = [&](const QString &icon, const QString &text, const QString &tip) {
		auto *b = new QToolButton(this);
		b->setIcon(RYTE_THEME.icon(icon));
		b->setText(text);
		b->setToolTip(tip);
		b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		b->setAutoRaise(true);
		bar->addWidget(b);
		connect(&RYTE_THEME, &ThemeManager::themeChanged, b, [b, icon] { b->setIcon(RYTE_THEME.icon(icon)); });
		return b;
	};
	connect(button(QStringLiteral("download"), tr("Extract All…"), tr("Extract everything into a folder")), &QToolButton::clicked, this, &ArchiveViewer::extractAll);
	connect(button(QStringLiteral("download"), tr("Extract Selected…"), tr("Extract the selected files and folders")), &QToolButton::clicked, this,
		&ArchiveViewer::extractSelected);
	connect(button(QStringLiteral("external"), tr("Open"), tr("Open the selected file in RYTE (double-click does the same)")), &QToolButton::clicked, this,
		&ArchiveViewer::openEntry);
	connect(button(QStringLiteral("refresh"), tr("Refresh"), tr("Read the archive again")), &QToolButton::clicked, this, &ArchiveViewer::reload);
	bar->addStretch(1);
	layout->addLayout(bar);
	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("Muted"));
	m_summary->setWordWrap(true);
	layout->addWidget(m_summary);
	m_tree = new QTreeWidget(this);
	m_tree->setHeaderLabels({ tr("Name"), tr("Size"), tr("Modified") });
	m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_tree->setSortingEnabled(true);
	m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_tree->header()->setStretchLastSection(false);
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		if (!item->data(0, Qt::UserRole).toString().endsWith(QLatin1Char('/'))) {
			openEntry();
		}
	});
	layout->addWidget(m_tree, 1);
	reload();
}

QString ArchiveViewer::title() const
{
	return QFileInfo(m_path).fileName();
}

void ArchiveViewer::reload()
{
	m_tree->clear();
	QList<Archives::Entry> entries;
	QString error;
	const QString path = m_path;
	const bool ok = busy<bool>(this, tr("Reading %1…").arg(QFileInfo(path).fileName()), [path, &entries, &error] { return Archives::list(path, &entries, &error); });
	if (!ok) {
		m_summary->setText(tr("Could not read the archive: %1").arg(error));
		return;
	}
	// Folders as tree items, made on the way when the archive lists only files.
	QHash<QString, QTreeWidgetItem *> folders;
	const QIcon folderIcon = RYTE_THEME.icon(QStringLiteral("folder"));
	const QIcon fileIcon = RYTE_THEME.icon(QStringLiteral("file"));
	std::function<QTreeWidgetItem *(const QString &)> folderItem = [&](const QString &folder) -> QTreeWidgetItem * {
		if (folder.isEmpty()) {
			return nullptr;
		}
		if (QTreeWidgetItem *f = folders.value(folder)) {
			return f;
		}
		const QString parent = folder.section(QLatin1Char('/'), 0, -2);
		QTreeWidgetItem *up = folderItem(parent);
		auto *item = up ? new QTreeWidgetItem(up) : new QTreeWidgetItem(m_tree);
		item->setText(0, folder.section(QLatin1Char('/'), -1));
		item->setIcon(0, folderIcon);
		item->setData(0, Qt::UserRole, folder + QLatin1Char('/'));
		folders.insert(folder, item);
		return item;
	};
	qint64 total = 0;
	int files = 0;
	bool encrypted = false;
	for (const Archives::Entry &e : std::as_const(entries)) {
		QString p = e.path;
		if (p.endsWith(QLatin1Char('/'))) {
			p.chop(1);
			QTreeWidgetItem *f = folderItem(p);
			if (e.modified.isValid()) {
				f->setText(2, QLocale().toString(e.modified, QLocale::ShortFormat));
			}
			continue;
		}
		QTreeWidgetItem *parent = folderItem(p.section(QLatin1Char('/'), 0, -2));
		auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
		item->setText(0, p.section(QLatin1Char('/'), -1));
		item->setIcon(0, e.encrypted ? RYTE_THEME.icon(QStringLiteral("lock")) : fileIcon);
		item->setText(1, sizeText(e.size));
		item->setData(1, Qt::UserRole, e.size);
		item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
		if (e.modified.isValid()) {
			item->setText(2, QLocale().toString(e.modified, QLocale::ShortFormat));
		}
		item->setData(0, Qt::UserRole, e.path);
		total += qMax<qint64>(0, e.size);
		++files;
		encrypted = encrypted || e.encrypted;
	}
	m_tree->sortItems(0, Qt::AscendingOrder);
	m_tree->expandToDepth(0);
	m_tree->resizeColumnToContents(1);
	m_tree->resizeColumnToContents(2);
	QString summary = tr("%n file(s), %1 unpacked, %2 on disk", nullptr, files).arg(sizeText(total), sizeText(QFileInfo(m_path).size()));
	if (encrypted) {
		summary += QStringLiteral(" · ") + tr("protected by a password");
	}
	m_summary->setText(summary);
}

QStringList ArchiveViewer::selectedEntries() const
{
	QStringList out;
	for (QTreeWidgetItem *item : m_tree->selectedItems()) {
		out << item->data(0, Qt::UserRole).toString();
	}
	return out;
}

bool ArchiveViewer::extractWithPrompt(QWidget *parent, const QString &archive, const QString &folder, const QStringList &only, QString *error)
{
	QString password = parent ? parent->property("ryteArchivePassword").toString() : QString();
	for (int attempt = 0; attempt < 5; ++attempt) {
		const Archives::ExtractResult r = busy<Archives::ExtractResult>(parent, tr("Extracting %1…").arg(QFileInfo(archive).fileName()),
			[=] { return Archives::extract(archive, folder, only, password); });
		if (r.ok) {
			if (parent && !password.isEmpty()) {
				parent->setProperty("ryteArchivePassword", password);
			}
			return true;
		}
		if (!r.needsPassword) {
			*error = r.error;
			return false;
		}
		bool ok = false;
		password = QInputDialog::getText(parent, tr("Password"),
			(attempt == 0 && password.isEmpty() ? tr("%1 is protected by a password:") : tr("Wrong password for %1. Try again:")).arg(QFileInfo(archive).fileName()),
			QLineEdit::Password, QString(), &ok);
		if (!ok) {
			return false;
		}
	}
	*error = tr("Too many wrong passwords");
	return false;
}

void ArchiveViewer::extractAll()
{
	const QString suggested = QFileInfo(m_path).absolutePath();
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Extract All"), suggested);
	if (folder.isEmpty()) {
		return;
	}
	const QString target = QDir(folder).filePath(Archives::baseName(m_path));
	QString error;
	if (extractWithPrompt(this, m_path, target, {}, &error)) {
		QMessageBox::information(this, tr("Extract All"), tr("Extracted into %1").arg(QDir::toNativeSeparators(target)));
	} else if (!error.isEmpty()) {
		QMessageBox::warning(this, tr("Extract All"), error);
	}
}

void ArchiveViewer::extractSelected()
{
	const QStringList selected = selectedEntries();
	if (selected.isEmpty()) {
		QMessageBox::information(this, tr("Extract Selected"), tr("Select files or folders in the list first."));
		return;
	}
	const QString folder = QFileDialog::getExistingDirectory(this, tr("Extract Selected"), QFileInfo(m_path).absolutePath());
	if (folder.isEmpty()) {
		return;
	}
	QString error;
	if (!extractWithPrompt(this, m_path, folder, selected, &error) && !error.isEmpty()) {
		QMessageBox::warning(this, tr("Extract Selected"), error);
	}
}

void ArchiveViewer::openEntry()
{
	const QStringList selected = selectedEntries();
	if (selected.size() != 1 || selected.first().endsWith(QLatin1Char('/'))) {
		return;
	}
	// A private copy under the temporary folder, one per archive.
	const QByteArray id = QCryptographicHash::hash(m_path.toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
	const QString folder = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("RYTE archives/") + QString::fromLatin1(id));
	QString error;
	if (!extractWithPrompt(this, m_path, folder, selected, &error)) {
		if (!error.isEmpty()) {
			QMessageBox::warning(this, tr("Open"), error);
		}
		return;
	}
	const QString file = QDir(folder).filePath(Archives::safeRelative(selected.first()));
	if (QFileInfo::exists(file)) {
		emit openFileRequested(file);
	}
}

void ArchiveViewer::compressDialog(QWidget *parent, const QStringList &inputs)
{
	if (inputs.isEmpty()) {
		return;
	}
	QDialog dialog(parent);
	dialog.setWindowTitle(tr("Compress"));
	auto *form = new QFormLayout(&dialog);
	auto *name = new QLineEdit(inputs.size() == 1 ? QFileInfo(inputs.first()).completeBaseName() : tr("Archive"), &dialog);
	auto *format = new QComboBox(&dialog);
	const QList<std::pair<Archives::Format, QString>> formats {
		{ Archives::Format::Zip, tr("ZIP (opens everywhere)") },
		{ Archives::Format::SevenZip, tr("7z (smaller)") },
		{ Archives::Format::TarGz, tr("tar.gz") },
		{ Archives::Format::TarXz, tr("tar.xz (smaller)") },
		{ Archives::Format::TarBz2, tr("tar.bz2") },
		{ Archives::Format::Tar, tr("tar (not compressed)") },
		{ Archives::Format::Iso, tr("ISO disk image") },
	};
	for (const auto &[f, label] : formats) {
		format->addItem(label, int(f));
	}
	auto *password = new QLineEdit(&dialog);
	password->setEchoMode(QLineEdit::Password);
	password->setPlaceholderText(tr("None"));
	auto *again = new QLineEdit(&dialog);
	again->setEchoMode(QLineEdit::Password);
	auto *encryption = new QComboBox(&dialog);
	encryption->addItem(tr("AES-256 (strong; 7-Zip, WinZip, Keka, RYTE)"), int(Zip::Encryption::Aes256));
	encryption->addItem(tr("ZipCrypto (weak; opens in every unzip tool)"), int(Zip::Encryption::ZipCrypto));
	form->addRow(tr("Name:"), name);
	form->addRow(tr("Format:"), format);
	form->addRow(tr("Password:"), password);
	form->addRow(tr("Again:"), again);
	form->addRow(tr("Encryption:"), encryption);
	auto *note = new QLabel(tr("Passwords work with ZIP. A forgotten password cannot be recovered."), &dialog);
	note->setObjectName(QStringLiteral("Muted"));
	note->setWordWrap(true);
	form->addRow(note);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Compress"));
	form->addRow(buttons);
	const auto update = [&] {
		const bool zip = format->currentData().toInt() == int(Archives::Format::Zip);
		password->setEnabled(zip);
		again->setEnabled(zip);
		encryption->setEnabled(zip && !password->text().isEmpty());
		buttons->button(QDialogButtonBox::Ok)->setEnabled(!name->text().trimmed().isEmpty() && (!zip || password->text() == again->text()));
	};
	QObject::connect(format, &QComboBox::currentIndexChanged, &dialog, update);
	QObject::connect(password, &QLineEdit::textChanged, &dialog, update);
	QObject::connect(again, &QLineEdit::textChanged, &dialog, update);
	QObject::connect(name, &QLineEdit::textChanged, &dialog, update);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	update();
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const auto f = Archives::Format(format->currentData().toInt());
	const QString target = QDir(QFileInfo(inputs.first()).absolutePath()).filePath(name->text().trimmed() + Archives::extensionOf(f));
	if (QFileInfo::exists(target)
		&& QMessageBox::question(parent, tr("Compress"), tr("%1 exists. Replace it?").arg(QFileInfo(target).fileName())) != QMessageBox::Yes) {
		return;
	}
	if (QFileInfo::exists(target)) {
		QFile::remove(target);
	}
	const QString pw = f == Archives::Format::Zip ? password->text() : QString();
	const auto enc = Zip::Encryption(encryption->currentData().toInt());
	QString error;
	const bool ok = busy<bool>(parent, tr("Compressing…"), [&] { return Archives::create(inputs, target, f, pw, enc, &error); });
	if (!ok) {
		QMessageBox::warning(parent, tr("Compress"), error);
	}
}

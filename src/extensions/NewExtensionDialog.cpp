#include "extensions/NewExtensionDialog.h"

#include "extensions/ExtensionManager.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QString slugify(const QString &text)
{
	QString s = text.toLower();
	s.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
	while (s.startsWith(QLatin1Char('-'))) {
		s.remove(0, 1);
	}
	while (s.endsWith(QLatin1Char('-'))) {
		s.chop(1);
	}
	return s;
}

QString gitUserName()
{
	QProcess git;
	git.start(QStringLiteral("git"), { QStringLiteral("config"), QStringLiteral("--get"), QStringLiteral("user.name") });
	if (!git.waitForFinished(2000)) {
		git.kill();
		return QString();
	}
	return QString::fromUtf8(git.readAllStandardOutput()).trimmed();
}

} // namespace

NewExtensionDialog::NewExtensionDialog(QWidget *parent)
	: QDialog(parent)
{
	setWindowTitle(tr("New Extension"));
	resize(640, 520);
	auto *outer = new QVBoxLayout(this);
	auto *intro = new QLabel(tr("Pick a template. RYTE creates a ready-to-run extension, adds it as a development folder (it reloads whenever you save) and opens it."), this);
	intro->setWordWrap(true);
	outer->addWidget(intro);

	m_templates = new QListWidget(this);
	for (const ExtensionManager::Template &t : ExtensionManager::templates()) {
		auto *item = new QListWidgetItem(QStringLiteral("%1\n%2").arg(t.name, t.description), m_templates);
		item->setData(Qt::UserRole, t.id);
		item->setSizeHint(QSize(0, 48));
	}
	m_templates->setCurrentRow(0);
	outer->addWidget(m_templates, 1);

	QSettings s;
	auto *form = new QFormLayout;
	m_displayName = new QLineEdit(this);
	m_displayName->setPlaceholderText(tr("My Extension"));
	m_name = new QLineEdit(this);
	m_name->setPlaceholderText(QStringLiteral("my-extension"));
	m_publisher = new QLineEdit(this);
	QString lastPublisher = s.value(QStringLiteral("extensions/lastPublisher")).toString();
	if (lastPublisher.isEmpty()) {
		lastPublisher = slugify(gitUserName());
	}
	m_publisher->setText(lastPublisher.isEmpty() ? QStringLiteral("me") : lastPublisher);
	m_folder = new QLineEdit(this);
	QString lastFolder = s.value(QStringLiteral("extensions/lastFolder")).toString();
	if (lastFolder.isEmpty()) {
		lastFolder = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(QStringLiteral("RYTE Extensions"));
	}
	m_folder->setText(QDir::toNativeSeparators(lastFolder));
	auto *browse = new QToolButton(this);
	browse->setText(QStringLiteral("…"));
	auto *folderRow = new QHBoxLayout;
	folderRow->addWidget(m_folder, 1);
	folderRow->addWidget(browse);
	m_open = new QComboBox(this);
	m_open->addItem(tr("Add to this window's workspace"), false);
	m_open->addItem(tr("Open in a new window"), true);
	m_open->setCurrentIndex(s.value(QStringLiteral("extensions/openInNewWindow"), false).toBool() ? 1 : 0);
	form->addRow(tr("Display name"), m_displayName);
	form->addRow(tr("Name (ID)"), m_name);
	form->addRow(tr("Publisher"), m_publisher);
	form->addRow(tr("Location"), folderRow);
	form->addRow(tr("Open"), m_open);
	outer->addLayout(form);
	m_preview = new QLabel(this);
	m_preview->setObjectName(QStringLiteral("Muted"));
	m_preview->setWordWrap(true);
	outer->addWidget(m_preview);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	m_create = buttons->button(QDialogButtonBox::Ok);
	m_create->setText(tr("Create"));
	outer->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, [this] {
		QSettings s;
		s.setValue(QStringLiteral("extensions/lastPublisher"), publisher());
		s.setValue(QStringLiteral("extensions/lastFolder"), parentFolder());
		s.setValue(QStringLiteral("extensions/openInNewWindow"), openInNewWindow());
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(browse, &QToolButton::clicked, this, [this] {
		const QString dir = QFileDialog::getExistingDirectory(this, tr("Location"), m_folder->text());
		if (!dir.isEmpty()) {
			m_folder->setText(QDir::toNativeSeparators(dir));
		}
	});
	connect(m_displayName, &QLineEdit::textChanged, this, [this](const QString &text) {
		if (!m_nameEdited) {
			const QSignalBlocker block(m_name);
			m_name->setText(slugify(text));
		}
		validate();
	});
	connect(m_name, &QLineEdit::textEdited, this, [this] {
		m_nameEdited = true;
		validate();
	});
	connect(m_publisher, &QLineEdit::textChanged, this, &NewExtensionDialog::validate);
	connect(m_folder, &QLineEdit::textChanged, this, &NewExtensionDialog::validate);
	connect(m_templates, &QListWidget::itemDoubleClicked, this, [this] {
		if (m_create->isEnabled()) {
			m_create->click();
		}
	});
	m_displayName->setFocus();
	validate();
}

void NewExtensionDialog::validate()
{
	const bool nameOk = QRegularExpression(QStringLiteral("^[a-z0-9][a-z0-9-]*$")).match(name()).hasMatch();
	const bool publisherOk = QRegularExpression(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9-]*$")).match(publisher()).hasMatch();
	const bool ok = nameOk && publisherOk && !parentFolder().isEmpty() && m_templates->currentItem();
	m_create->setEnabled(ok);
	if (!nameOk && !name().isEmpty()) {
		m_preview->setText(tr("The name may only use lower-case letters, digits and dashes."));
	} else if (!publisherOk) {
		m_preview->setText(tr("The publisher may only use letters, digits and dashes."));
	} else if (ok) {
		m_preview->setText(tr("Creates %1 (ID %2).").arg(QDir::toNativeSeparators(QDir(parentFolder()).filePath(name())), (publisher() + QLatin1Char('.') + name()).toLower()));
	} else {
		m_preview->clear();
	}
}

QString NewExtensionDialog::templateId() const
{
	return m_templates->currentItem() ? m_templates->currentItem()->data(Qt::UserRole).toString() : QString();
}

QString NewExtensionDialog::name() const
{
	return m_name->text().trimmed();
}

QString NewExtensionDialog::displayName() const
{
	const QString text = m_displayName->text().trimmed();
	return text.isEmpty() ? name() : text;
}

QString NewExtensionDialog::publisher() const
{
	return m_publisher->text().trimmed();
}

QString NewExtensionDialog::parentFolder() const
{
	return QDir::fromNativeSeparators(m_folder->text().trimmed());
}

bool NewExtensionDialog::openInNewWindow() const
{
	return m_open->currentData().toBool();
}

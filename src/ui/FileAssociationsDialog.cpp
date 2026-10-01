#include "ui/FileAssociationsDialog.h"

#include "core/FileAssociations.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>

FileAssociationsDialog::FileAssociationsDialog(QWidget *parent)
	: QDialog(parent)
{
	setWindowTitle(tr("File Associations"));
	resize(520, 620);
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(18, 16, 18, 16);
	root->setSpacing(10);

	auto *intro = new QLabel(tr("Choose the file types that RYTE can open from File Explorer. RYTE is added to \"Open with\"; "
								"the first time you open a type, Windows asks which app to use — pick RYTE and \"Always\"."), this);
	intro->setWordWrap(true);
	root->addWidget(intro);

	auto *row = new QHBoxLayout;
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter extensions (e.g. py)"));
	m_filter->setClearButtonEnabled(true);
	auto *common = new QPushButton(tr("Common"), this);
	auto *all = new QPushButton(tr("All"), this);
	auto *none = new QPushButton(tr("None"), this);
	row->addWidget(m_filter, 1);
	row->addWidget(common);
	row->addWidget(all);
	row->addWidget(none);
	root->addLayout(row);

	m_list = new QListWidget(this);
	m_list->setFlow(QListView::LeftToRight);
	m_list->setWrapping(true);
	m_list->setResizeMode(QListView::Adjust);
	m_list->setGridSize(QSize(96, 28));
	m_list->setUniformItemSizes(true);
	for (const QString &ext : FileAssociations::knownExtensions()) {
		auto *item = new QListWidgetItem(QStringLiteral(".") + ext, m_list);
		item->setData(Qt::UserRole, ext);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(Qt::Unchecked);
	}
	root->addWidget(m_list, 1);

	m_count = new QLabel(this);
	m_count->setObjectName(QStringLiteral("Muted"));
	root->addWidget(m_count);
	m_contextMenu = new QCheckBox(tr("Add \"Open with RYTE\" to the File Explorer context menu for files and folders"), this);
	m_contextMenu->setChecked(FileAssociations::contextMenuRegistered() || FileAssociations::registeredExtensions().isEmpty());
	root->addWidget(m_contextMenu);

	auto *buttons = new QHBoxLayout;
	auto *remove = new QPushButton(tr("Remove All"), this);
	buttons->addWidget(remove);
	buttons->addStretch();
	auto *cancel = new QPushButton(tr("Cancel"), this);
	auto *apply = new QPushButton(tr("Apply"), this);
	apply->setObjectName(QStringLiteral("Primary"));
	apply->setDefault(true);
	buttons->addWidget(cancel);
	buttons->addWidget(apply);
	root->addLayout(buttons);

	const QStringList current = FileAssociations::registeredExtensions();
	setChecked(current.isEmpty() ? FileAssociations::commonExtensions() : current);

	connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &text) {
		const QString q = text.trimmed().remove(QLatin1Char('.')).toLower();
		for (int i = 0; i < m_list->count(); ++i) {
			m_list->item(i)->setHidden(!q.isEmpty() && !m_list->item(i)->data(Qt::UserRole).toString().contains(q));
		}
	});
	connect(m_list, &QListWidget::itemChanged, this, &FileAssociationsDialog::updateCount);
	connect(common, &QPushButton::clicked, this, [this] { setChecked(FileAssociations::commonExtensions()); });
	connect(all, &QPushButton::clicked, this, [this] { setChecked(FileAssociations::knownExtensions()); });
	connect(none, &QPushButton::clicked, this, [this] { setChecked({}); });
	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(remove, &QPushButton::clicked, this, [this] {
		FileAssociations::unregisterAll();
		QMessageBox::information(this, windowTitle(), tr("RYTE no longer opens any file types."));
		accept();
	});
	connect(apply, &QPushButton::clicked, this, [this] {
		QString error;
		if (!FileAssociations::apply(checkedExtensions(), m_contextMenu->isChecked(), &error)) {
			QMessageBox::warning(this, windowTitle(), error);
			return;
		}
		QMessageBox::information(this, windowTitle(), tr("RYTE can now open %n file type(s).", nullptr, int(checkedExtensions().size())));
		accept();
	});
	updateCount();
}

void FileAssociationsDialog::setChecked(const QStringList &extensions)
{
	const QSet<QString> set(extensions.begin(), extensions.end());
	const QSignalBlocker blocker(m_list);
	for (int i = 0; i < m_list->count(); ++i) {
		m_list->item(i)->setCheckState(set.contains(m_list->item(i)->data(Qt::UserRole).toString()) ? Qt::Checked : Qt::Unchecked);
	}
	updateCount();
}

QStringList FileAssociationsDialog::checkedExtensions() const
{
	QStringList out;
	for (int i = 0; i < m_list->count(); ++i) {
		if (m_list->item(i)->checkState() == Qt::Checked) {
			out << m_list->item(i)->data(Qt::UserRole).toString();
		}
	}
	return out;
}

void FileAssociationsDialog::updateCount()
{
	m_count->setText(tr("%n file type(s) selected", nullptr, int(checkedExtensions().size())));
}

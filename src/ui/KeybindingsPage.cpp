#include "ui/KeybindingsPage.h"

#include "core/Hangul.h"
#include "core/InputSource.h"
#include "ui/ImeText.h"

#include "core/Keybindings.h"
#include "theme/ThemeManager.h"
#include "ui/MenuGrouping.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QShortcut>
#include <QSettings>
#include <QFrame>
#include <QVBoxLayout>

namespace {

QString keysText(const QList<QKeySequence> &keys)
{
	QStringList parts;
	for (const QKeySequence &k : keys) {
		parts << Keybindings::displayText(k);
	}
	return parts.join(QStringLiteral("   ·   "));
}

QString plainText(const QAction *action)
{
	return MenuGrouping::title(action).section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
}

// 한/영, 한자 and the Japanese input method keys switch the input method: never shortcuts.
bool isInputMethodKey(int key)
{
	return (key >= Qt::Key_Kanji && key <= Qt::Key_Eisu_toggle) || (key >= Qt::Key_Hangul && key <= Qt::Key_Hangul_Special) || key == Qt::Key_Codeinput
		|| key == Qt::Key_SingleCandidate || key == Qt::Key_MultipleCandidate || key == Qt::Key_PreviousCandidate || key == Qt::Key_Mode_switch;
}

// Turns a key press into one chord; modifier-only presses give an empty one.
QKeyCombination chordOf(const QKeyEvent *event)
{
	const int key = event->key();
	if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt || key == Qt::Key_Meta || key == Qt::Key_unknown || isInputMethodKey(key)) {
		return QKeyCombination(Qt::Key_unknown);
	}
	return QKeyCombination(event->modifiers() & ~Qt::KeypadModifier, Qt::Key(key == Qt::Key_Backtab ? Qt::Key_Tab : key));
}

} // namespace

QKeySequence captureKeys(QWidget *parent, const QString &command, const QList<QAction *> &commands, const QAction *self)
{
	QDialog dialog(parent);
	dialog.setWindowTitle(QCoreApplication::translate("KeybindingsPage", "Keyboard Shortcut"));
	dialog.setMinimumWidth(460);
	auto *layout = new QVBoxLayout(&dialog);
	layout->setContentsMargins(22, 20, 22, 18);
	layout->setSpacing(10);
	auto *heading = new QLabel(command, &dialog);
	heading->setObjectName(QStringLiteral("Heading"));
	auto *hint = new QLabel(QCoreApplication::translate("KeybindingsPage", "Press the keys (up to two chords, like Ctrl+K Ctrl+X), then Enter. Escape cancels."), &dialog);
	hint->setObjectName(QStringLiteral("Muted"));
	hint->setWordWrap(true);
	auto *field = new QLineEdit(&dialog);
	field->setReadOnly(true);
	field->setAlignment(Qt::AlignCenter);
	field->setMinimumHeight(40);
	auto *conflict = new QLabel(&dialog);
	conflict->setWordWrap(true);
	conflict->setStyleSheet(QStringLiteral("color: %1;").arg(RYTE_THEME.theme().color("warning").name()));
	layout->addWidget(heading);
	layout->addWidget(hint);
	layout->addWidget(field);
	layout->addWidget(conflict);

	QList<QKeyCombination> chords;
	QKeySequence result;
	const auto update = [&] {
		result = chords.size() == 2 ? QKeySequence(chords[0], chords[1]) : chords.size() == 1 ? QKeySequence(chords[0]) : QKeySequence();
		field->setText(Keybindings::displayText(result));
		QStringList users;
		for (const QAction *a : commands) {
			if (a != self && !result.isEmpty() && Keybindings::effectiveKeys(a).contains(result)) {
				users << plainText(a);
			}
		}
		conflict->setText(users.isEmpty() ? QString() : QCoreApplication::translate("KeybindingsPage", "Also used by: %1").arg(users.join(QStringLiteral(", "))));
	};

	struct Filter : QObject
	{
		std::function<bool(QKeyEvent *)> onKey;
		bool eventFilter(QObject *, QEvent *event) override
		{
			if (event->type() == QEvent::ShortcutOverride) {
				event->accept(); // every key goes to the recorder, even application shortcuts
				return true;
			}
			if (event->type() == QEvent::KeyPress) {
				return onKey(static_cast<QKeyEvent *>(event));
			}
			return false;
		}
	} filter;
	filter.onKey = [&](QKeyEvent *key) {
		if (key->modifiers() == Qt::NoModifier && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)) {
			if (!result.isEmpty()) {
				dialog.accept();
			}
			return true;
		}
		if (key->modifiers() == Qt::NoModifier && key->key() == Qt::Key_Escape) {
			dialog.reject();
			return true;
		}
		const QKeyCombination chord = chordOf(key);
		if (isInputMethodKey(key->key())) {
			conflict->setText(QCoreApplication::translate("KeybindingsPage", "The 한/영 and 한자 keys switch the input method, so they can't be used in shortcuts."));
			return true;
		}
		if (chord.key() == Qt::Key_unknown) {
			return true;
		}
		if (chords.size() >= 2) {
			chords.clear();
		}
		chords << chord;
		update();
		return true;
	};
	field->installEventFilter(&filter);
	// Letters typed with a Korean input method would arrive as Hangul, not as key A, B …
	InputSource::englishWhileFocused(field, [] { return InputSource::wantedFor("shortcuts"); });
	field->setFocus();
	update();
	return dialog.exec() == QDialog::Accepted ? result : QKeySequence();
}

KeybindingsPage::KeybindingsPage(const QList<QAction *> &commands, QWidget *parent)
	: EditorTab(parent)
	, m_commands(commands)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(24, 18, 24, 12);
	outer->setSpacing(10);

	auto *header = new QHBoxLayout;
	auto *title = new QLabel(tr("Keyboard Shortcuts"), this);
	title->setObjectName(QStringLiteral("Heading"));
	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Type to search in commands and keys"));
	m_search->setClearButtonEnabled(true);
	m_record = new QToolButton(this);
	m_record->setText(tr("Record Keys"));
	m_record->setToolTip(tr("Search by pressing a key combination (Alt+K)"));
	m_record->setCheckable(true);
	auto *recordKey = new QShortcut(QKeySequence(QStringLiteral("Alt+K")), this);
	recordKey->setContext(Qt::WidgetWithChildrenShortcut);
	connect(recordKey, &QShortcut::activated, m_record, &QToolButton::toggle);
	auto *openJson = new QPushButton(tr("Open keybindings.json"), this);
	header->addWidget(title);
	header->addSpacing(12);
	header->addWidget(m_search, 1);
	header->addWidget(m_record);
	header->addWidget(openJson);
	outer->addLayout(header);

	// "What does this key do?" is the usual question here: point at the recorder.
	if (!QSettings().value(QStringLiteral("keybindings/recordHintClosed")).toBool()) {
		auto *hint = new QFrame(this);
		hint->setObjectName(QStringLiteral("SettingRow"));
		auto *hintLayout = new QHBoxLayout(hint);
		hintLayout->setContentsMargins(10, 6, 6, 6);
		auto *text = new QLabel(tr("Tip: press Record Keys (Alt+K) and then the keys, to see which command they run and whether they are free."), hint);
		text->setWordWrap(true);
		auto *start = new QPushButton(tr("Record Keys"), hint);
		start->setObjectName(QStringLiteral("Primary"));
		auto *close = new QToolButton(hint);
		close->setIcon(RYTE_THEME.icon(QStringLiteral("close")));
		close->setAutoRaise(true);
		hintLayout->addWidget(text, 1);
		hintLayout->addWidget(start);
		hintLayout->addWidget(close);
		outer->addWidget(hint);
		connect(start, &QPushButton::clicked, this, [this] { m_record->setChecked(true); });
		connect(close, &QToolButton::clicked, hint, [hint] {
			QSettings().setValue(QStringLiteral("keybindings/recordHintClosed"), true);
			hint->hide();
		});
	}

	m_count = new QLabel(this);
	m_count->setObjectName(QStringLiteral("Muted"));
	outer->addWidget(m_count);

	m_tree = new QTreeWidget(this);
	m_tree->setColumnCount(3);
	m_tree->setHeaderLabels({ tr("Command"), tr("Keybinding"), tr("Source") });
	m_tree->setRootIsDecorated(false);
	m_tree->setUniformRowHeights(true);
	m_tree->setAlternatingRowColors(false);
	m_tree->setFrameShape(QFrame::NoFrame);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tree->header()->setStretchLastSection(false);
	m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_tree->header()->setSectionResizeMode(1, QHeaderView::Interactive);
	m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	m_tree->setColumnWidth(1, 260);
	m_tree->setSortingEnabled(true);
	m_tree->sortByColumn(0, Qt::AscendingOrder);
	outer->addWidget(m_tree, 1);

	connect(m_search, &QLineEdit::textChanged, this, [this] {
		if (!m_record->isChecked()) {
			filter();
		}
	});
	connect(m_record, &QToolButton::toggled, this, [this](bool on) {
		// The search field keeps the focus, so switch the input method here too.
		if (on && InputSource::wantedFor("shortcuts")) {
			InputSource::selectEnglish(m_search);
		} else if (!on) {
			InputSource::restore(m_search);
		}
		m_recorded = QKeySequence();
		m_search->clear();
		m_search->setPlaceholderText(on ? tr("Press a key combination") : tr("Type to search in commands and keys"));
		m_search->setFocus();
		filter();
	});
	m_search->installEventFilter(this);
	InputSource::englishWhileFocused(m_search, [this] { return m_record->isChecked() && InputSource::wantedFor("shortcuts"); });
	connect(openJson, &QPushButton::clicked, this, [this] { emit openFileRequested(Keybindings::filePath()); });
	connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		if (QAction *a = actionOf(item)) {
			editKeys(a, false);
		}
	});
	connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &KeybindingsPage::showMenu);
	connect(Keybindings::notifier(), &Keybindings::Notifier::changed, this, &KeybindingsPage::rebuild);
	rebuild();
}

QString KeybindingsPage::title() const
{
	return tr("Keyboard Shortcuts");
}

QAction *KeybindingsPage::actionOf(QTreeWidgetItem *item) const
{
	return item ? item->data(0, Qt::UserRole).value<QAction *>() : nullptr;
}

void KeybindingsPage::rebuild()
{
	const QString current = actionOf(m_tree->currentItem()) ? actionOf(m_tree->currentItem())->property("commandId").toString() : QString();
	m_tree->setSortingEnabled(false);
	m_tree->clear();
	const QColor muted = RYTE_THEME.theme().color("textMuted");
	for (QAction *a : m_commands) {
		auto *item = new QTreeWidgetItem(m_tree);
		const QList<QKeySequence> keys = Keybindings::effectiveKeys(a);
		item->setText(0, plainText(a));
		item->setToolTip(0, a->property("commandId").toString());
		item->setText(1, keysText(keys));
		const bool custom = Keybindings::isCustomized(a);
		item->setText(2, custom ? tr("User") : keys.isEmpty() ? QString() : tr("Default"));
		item->setForeground(2, muted);
		item->setIcon(0, a->data().toString().isEmpty() ? QIcon() : RYTE_THEME.icon(a->data().toString()));
		item->setData(0, Qt::UserRole, QVariant::fromValue(a));
		if (a->property("commandId").toString() == current) {
			m_tree->setCurrentItem(item);
		}
	}
	m_tree->setSortingEnabled(true);
	filter();
}

void KeybindingsPage::filter()
{
	const QString text = ImeText::liveText(m_search).trimmed();
	int shown = 0;
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
		QTreeWidgetItem *item = m_tree->topLevelItem(i);
		QAction *a = actionOf(item);
		bool match = true;
		if (m_record->isChecked()) {
			// Recorded keys: commands bound to exactly that combination (or starting with it).
			if (!m_recorded.isEmpty()) {
				match = false;
				for (const QKeySequence &k : Keybindings::effectiveKeys(a)) {
					if (k == m_recorded || k.matches(m_recorded) == QKeySequence::PartialMatch) {
						match = true;
					}
				}
			}
		} else if (!text.isEmpty()) {
			match = Hangul::contains(item->text(0), text) || item->text(1).contains(text, Qt::CaseInsensitive)
				|| a->property("commandId").toString().contains(text, Qt::CaseInsensitive);
		}
		item->setHidden(!match);
		shown += match ? 1 : 0;
	}
	m_count->setText(tr("%n command(s)", nullptr, shown));
}

bool KeybindingsPage::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_search && m_record->isChecked()) {
		if (event->type() == QEvent::ShortcutOverride) {
			event->accept();
			return true;
		}
		if (event->type() == QEvent::KeyPress) {
			auto *key = static_cast<QKeyEvent *>(event);
			if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier) {
				m_record->setChecked(false);
				return true;
			}
			const QKeyCombination chord = chordOf(key);
			if (chord.key() != Qt::Key_unknown) {
				// A second key soon after the first makes a two-chord sequence (Ctrl+K Ctrl+S).
				const qint64 now = QDateTime::currentMSecsSinceEpoch();
				const bool second = m_recorded.count() == 1 && now - m_lastKeyTime < 1500;
				m_recorded = second ? QKeySequence(m_recorded[0], chord) : QKeySequence(chord);
				m_lastKeyTime = now;
				m_search->setText(m_recorded.toString(QKeySequence::NativeText));
				filter();
			}
			return true;
		}
	}
	return EditorTab::eventFilter(watched, event);
}

void KeybindingsPage::editKeys(QAction *action, bool add)
{
	const QKeySequence keys = captureKeys(this, plainText(action), m_commands, action);
	if (keys.isEmpty()) {
		return;
	}
	QList<QKeySequence> list = add ? Keybindings::effectiveKeys(action) : QList<QKeySequence>();
	if (!list.contains(keys)) {
		list << keys;
	}
	Keybindings::setKeys(action->property("commandId").toString(), list);
}

void KeybindingsPage::showMenu(const QPoint &pos)
{
	QAction *action = actionOf(m_tree->itemAt(pos));
	if (!action) {
		return;
	}
	const QString id = action->property("commandId").toString();
	QMenu menu(this);
	menu.addAction(tr("Change Keybinding…"), this, [this, action] { editKeys(action, false); });
	menu.addAction(tr("Add Keybinding…"), this, [this, action] { editKeys(action, true); });
	QAction *remove = menu.addAction(tr("Remove Keybinding"), this, [id] { Keybindings::setKeys(id, {}); });
	remove->setEnabled(!Keybindings::effectiveKeys(action).isEmpty());
	QAction *reset = menu.addAction(tr("Reset Keybinding"), this, [id] { Keybindings::reset(id); });
	reset->setEnabled(Keybindings::isCustomized(action));
	menu.addSeparator();
	menu.addAction(RYTE_THEME.icon(QStringLiteral("copy")), tr("Copy Command ID"), this, [id] { QApplication::clipboard()->setText(id); });
	menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

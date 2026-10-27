#pragma once

#include <QFrame>
#include <functional>

class QLineEdit;
class QListWidget;

struct PaletteItem {
	QString label;
	QString detail;
	QString icon;
	std::function<void()> run;
	QString alias; // also searched: the English name of a command in a translated UI
	QString group; // with grouping on, ":" in front of the query lists items by group
};

class CommandPalette : public QFrame
{
	Q_OBJECT

public:
	explicit CommandPalette(QWidget *parent);

	void open(const QList<PaletteItem> &items, const QString &placeholder, const QString &initialText = QString());
	// Items come from a query (e.g. a language server's workspace symbols) as the user types.
	using Provider = std::function<void(const QString &query, std::function<void(QList<PaletteItem>)> done)>;
	void openDynamic(const QString &placeholder, Provider provider, const QString &initialText = QString());
	// Called for text that starts with ':' (go to line) etc. Return true if handled.
	void setTextHandler(std::function<bool(const QString &)> handler) { m_textHandler = std::move(handler); }
	void dismiss();
	// The next open() switches the input method to English until the palette closes.
	void setEnglishInput(bool on) { m_englishNext = on; }
	// For the next open(): "name:12:3" and "name@symbol" match on "name"; locationSuffix() then
	// returns ":12:3" / "@symbol" for the chosen item (Quick Open).
	void setLocationSuffixes(bool on) { m_suffixNext = on; }
	QString locationSuffix() const { return m_suffix; }
	// For the next open(): ":" groups the items by PaletteItem::group instead of going to a line.
	void setGroupWithColon(bool on) { m_groupNext = on; }
	// Called once when the palette closes without a choice (set after open()).
	void setCancelHandler(std::function<void()> handler) { m_cancel = std::move(handler); }

	static int fuzzyScore(const QString &pattern, const QString &text);

	// Text starting with one of the prefixes ("set ", "설정 ", "=") is answered by its provider
	// instead of the list, while the prefixes are on (setPrefixesNext before open()).
	using PrefixProvider = std::function<QList<PaletteItem>(const QString &rest)>;
	void addPrefixProvider(const QStringList &prefixes, PrefixProvider provider)
	{
		m_prefixProviders << qMakePair(prefixes, std::move(provider));
	}
	void setPrefixesNext(bool on) { m_prefixesNext = on; }
	// What "?" lists for the next open(): the prefixes this palette understands.
	void setHelpNext(const QList<PaletteItem> &items) { m_helpNext = items; }

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void hideEvent(QHideEvent *event) override;

private:
	void filter(const QString &text);
	void accept();
	void reposition();

	QLineEdit *m_input;
	QListWidget *m_list;
	QList<PaletteItem> m_items;
	std::function<bool(const QString &)> m_textHandler;
	std::function<void()> m_cancel;
	Provider m_provider;
	int m_providerGeneration = 0;
	class QTimer *m_providerTimer = nullptr;
	bool m_englishNext = false;
	bool m_suffixNext = false;
	bool m_suffixes = false;
	bool m_groupNext = false;
	bool m_group = false;
	QString m_suffix;
	QString splitSuffix(const QString &text, QString *suffix) const;
	bool m_english = false;
	QList<PaletteItem> m_baseItems; // what open() was given (m_items may be prefix or help results)
	QList<QPair<QStringList, PrefixProvider>> m_prefixProviders;
	bool m_prefixesNext = false;
	bool m_prefixesOn = false;
	QList<PaletteItem> m_helpNext;
	QList<PaletteItem> m_help;
};

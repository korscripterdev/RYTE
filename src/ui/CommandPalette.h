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
	// Called once when the palette closes without a choice (set after open()).
	void setCancelHandler(std::function<void()> handler) { m_cancel = std::move(handler); }

	static int fuzzyScore(const QString &pattern, const QString &text);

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
};

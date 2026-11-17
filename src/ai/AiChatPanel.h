#pragma once

#include "ai/AiClient.h"
#include "ai/AiSkills.h"

#include <QWidget>
#include <QTimer>

#include <functional>

class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QToolButton;
class ReadableBrowser;

// The AI chat in the side bar: any provider and model, streaming answers, tools (files, skills,
// MCP), slash commands and skills in Claude Code's layout, and a saved history.
class AiChatPanel : public QWidget
{
	Q_OBJECT

public:
	struct Context {
		QStringList folders;
		QString file;
		QString language;
		QString selection;
	};

	explicit AiChatPanel(QWidget *parent = nullptr);
	void setContextProvider(std::function<Context()> provider) { m_context = std::move(provider); }
	void focusInput();
	void newChat();
	void ask(const QString &text); // sends text as if typed (e.g. "Explain this" with a selection)
	void applySettings();

signals:
	void openSettingsRequested(const QString &key);
	void setApiKeyRequested(const QString &providerId);
	void message(const QString &text, bool error);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	struct SlashItem {
		QString name;
		QString description;
	};

	void send();
	bool runSlash(const QString &text);
	void startRequest();
	void onFinished(const QList<Ai::ToolCall> &calls, const QString &stopReason);
	void runTools(QList<Ai::ToolCall> calls);
	void runTool(const Ai::ToolCall &call, std::function<void(QString, bool)> done);
	QList<Ai::Tool> tools() const;
	QString systemPrompt() const;
	QString resolvePath(const QString &path, bool *inside) const;
	void render();
	void scheduleRender();
	void setBusy(bool busy);
	void note(const QString &text);
	void save();
	void showHistory();
	void openChat(const QString &path);
	void refreshProviders();
	void providerChanged();
	void fetchModels();
	void updateSlashPopup();
	QList<SlashItem> slashItems() const;
	void reloadSkills();
	QString chatsDir() const;

	std::function<Context()> m_context;
	Ai::Client m_client;
	QList<Ai::Message> m_messages; // role "note": shown, never sent
	QString m_stream;
	QString m_chatId;
	int m_toolRounds = 0;
	QList<AiSkills::Skill> m_skills;
	QList<AiSkills::Command> m_commands;
	QTimer m_renderTimer;

	QComboBox *m_provider;
	QComboBox *m_model;
	QStackedWidget *m_stack;
	ReadableBrowser *m_view;
	QListWidget *m_history;
	QListWidget *m_slash;
	QPlainTextEdit *m_input;
	QToolButton *m_includeFile;
	QPushButton *m_send;
	QLabel *m_status;
	QWidget *m_off;
	QWidget *m_main;
};

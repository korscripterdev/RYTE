#pragma once

#include <QCoreApplication>

class QWidget;

// AI: Choose Inline Suggestion Model… — turns autocomplete and ghost text on or off and picks the
// provider and model AI inline suggestions use, separately from the AI chat's model. Every
// provider of the AI chat can be chosen, and its model list is loaded from the provider.
class AiSuggestModel
{
	Q_DECLARE_TR_FUNCTIONS(AiSuggestModel)

public:
	static void choose(QWidget *parent);
};

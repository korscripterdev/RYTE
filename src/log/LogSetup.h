#pragma once

#include "log/LogEngine.h"

// Starts and stops the Log Center for the application: reads the logging.* settings (and follows
// their changes without a restart), installs the crash handler and the Qt message bridge, and
// reports sessions that ended without quitting.
namespace Log::Setup {

void start(); // after Settings::load()
void shutdown(bool cleanExit = true);
EngineConfig configFromSettings();

// The private log needs the user's consent: true once they gave it (or turned it on in settings.json).
bool privateConsented();
void setPrivateConsent(bool given);
// The window that asks for that consent when logging.privateLog is turned on without it (from the
// Settings editor); returns whether the user agreed. Without one, the private log stays off.
void setConsentPrompt(const std::function<bool()> &prompt);

} // namespace Log::Setup

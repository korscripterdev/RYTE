#pragma once

#include <QString>

// Fonts bundled with RYTE (resources/fonts): registered once at start-up.
namespace Fonts {

void registerBundled();
QString interfaceFamily();   // Pretendard
QString hangulCodeFamily();  // D2Coding

}

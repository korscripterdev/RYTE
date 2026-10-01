#pragma once

#include <QWidget>
#include <functional>

// Small motion helpers. All of them respect the theme's motion settings and
// complete instantly when animations are turned off.
namespace Anim {

// Returns baseMs when the animation switch (e.g. "animation.panel") is on, else 0.
int ms(const char *settingKey, int baseMs);

void fadeIn(QWidget *widget, int baseMs = 200);
void fadeOut(QWidget *widget, int baseMs = 160, std::function<void()> done = {});
void popIn(QWidget *widget, int offsetY = -10, int baseMs = 220);
void slideIn(QWidget *widget, QPoint from, int baseMs = 260);
void expandHeight(QWidget *widget, int to, int baseMs = 200, std::function<void()> done = {});
void animateWidth(QWidget *widget, int from, int to, int baseMs = 220, std::function<void()> done = {});
void animateHeight(QWidget *widget, int from, int to, int baseMs = 220, std::function<void()> done = {});

}

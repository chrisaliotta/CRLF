#pragma once

#include <QColor>
#include <QString>

class Theme;

// The window's own colors, taken from the editor theme so the title bar,
// menus, tabs, panels, and status bar follow a dark or light switch.
QColor chromeColor(const Theme &theme);
QColor chromeBorder(const Theme &theme);
// The application style sheet for that chrome.
QString chromeStyleSheet(const Theme &theme);

#ifndef TDS_SETTINGS_H
#define TDS_SETTINGS_H

#include <windows.h>

typedef struct {
    DWORD drives;
    COLORREF freeColor;
    COLORREF allocatedColor;
    DWORD interval;
    DWORD automaticStart;
    DWORD drawDriveLetter;
} Settings;

BOOL SettingsPath(WCHAR path[MAX_PATH]);
BOOL ReadWindowPosition(const WCHAR *name, POINT *point);
BOOL WriteWindowPosition(const WCHAR *name, POINT point);
void LoadSettings(Settings *settings);
BOOL SaveSettings(const Settings *settings, const Settings *previous);
BOOL UpdateAutomaticStart(BOOL enabled);
BOOL ParseInterval(const WCHAR *text, DWORD *interval);

#endif

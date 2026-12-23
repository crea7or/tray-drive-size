#ifndef TDS_SETTINGS_H
#define TDS_SETTINGS_H

#include <windows.h>
#include "drive.h"

/* Permitted polling interval in seconds. */
#define MIN_INTERVAL 1
#define MAX_INTERVAL 60

typedef struct {
    DWORD drives;
    COLORREF freeColor;
    COLORREF usedColor;
    DWORD interval;
    DWORD automaticStart;
    DWORD drawDriveLetter;
} Settings;

BOOL SettingsPath(WCHAR path[MAX_PATH]);
void FormatOptionColor(WCHAR text[8], COLORREF color);
BOOL ReadWindowPosition(const WCHAR *name, POINT *point);
BOOL WriteWindowPosition(const WCHAR *name, POINT point);
void LoadSettings(Settings *settings);
BOOL SaveSettings(const Settings *settings, const Settings *previous);
BOOL UpdateAutomaticStart(BOOL enabled);
BOOL ParseInterval(const WCHAR *text, DWORD *interval);

#endif

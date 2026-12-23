#include "settings.h"
#include <stdlib.h>

static const WCHAR runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR applicationName[] = L"Tray Drive Size";
static const WCHAR section[] = L"Options";
static const WCHAR legacyUsedColorKey[] = L"AllocatedColor";
static const WCHAR *const keys[] = {
    L"Drives", L"FreeColor", L"UsedColor", L"PollingInterval",
    L"AutomaticStart", L"DrawDriveLetter"
};

static BOOL ExecutableDirectory(WCHAR path[MAX_PATH])
{
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return FALSE;
    while (length && path[length - 1] != L'\\')
        --length;
    if (!length)
        return FALSE;
    path[length] = L'\0';
    return TRUE;
}

BOOL SettingsPath(WCHAR path[MAX_PATH])
{
    static const WCHAR name[] = L"TrayDriveSize.ini";
    if (!ExecutableDirectory(path) || (size_t)lstrlenW(path) + ARRAYSIZE(name) > MAX_PATH)
        return FALSE;
    lstrcatW(path, name);
    return TRUE;
}

static DWORD ReadValue(const WCHAR *path, LPCWSTR key, DWORD fallback, DWORD low, DWORD high)
{
    WCHAR text[24];
    DWORD value = 0;
    DWORD length = GetPrivateProfileStringW(section, key, L"", text, ARRAYSIZE(text), path);
    DWORD index;
    if (!length || length >= ARRAYSIZE(text) - 1)
        return fallback;
    for (index = 0; index < length; ++index) {
        WCHAR digit = text[index];
        if (digit < L'0' || digit > L'9' || value > high / 10)
            return fallback;
        value = value * 10 + (digit - L'0');
        if (value > high)
            return fallback;
    }
    return value >= low ? value : fallback;
}

static DWORD ReadDrives(const WCHAR *path)
{
    WCHAR value[256];
    LPCWSTR next = value;
    DWORD mask = 0;
    DWORD length = GetPrivateProfileStringW(section, keys[0], L"", value, ARRAYSIZE(value), path);
    if (!length || length >= ARRAYSIZE(value) - 1)
        return 0;
    /* Accept old decimal masks until the next save writes the letter list. */
    if (value[0] >= L'0' && value[0] <= L'9')
        return ReadValue(path, keys[0], 0, 0, 0x03ffffff);
    do {
        WCHAR letter;
        while (*next == L' ' || *next == L'\t')
            ++next;
        letter = *next;
        if (letter >= L'a' && letter <= L'z')
            letter -= L'a' - L'A';
        if (letter < L'A' || letter > L'Z')
            return 0;
        ++next;
        mask |= 1u << (letter - L'A');
        while (*next == L' ' || *next == L'\t')
            ++next;
        if (!*next)
            return mask;
    } while (*next++ == L',');
    return 0;
}

void FormatOptionColor(WCHAR text[8], COLORREF color)
{
    wsprintfW(text, L"#%02X%02X%02X", GetRValue(color), GetGValue(color), GetBValue(color));
}

static COLORREF ReadColor(LPCWSTR path, LPCWSTR key, COLORREF fallback)
{
    WCHAR text[16];
    DWORD i, rgb = 0;
    if (GetPrivateProfileStringW(section, key, L"", text, ARRAYSIZE(text), path) == 7 &&
        text[0] == L'#') {
        for (i = 1; i < 7; ++i) {
            WCHAR c = text[i];
            if (c >= L'a' && c <= L'f')
                c -= L'a' - L'A';
            if (c >= L'0' && c <= L'9')
                rgb = rgb * 16 + (c - L'0');
            else if (c >= L'A' && c <= L'F')
                rgb = rgb * 16 + (c - L'A' + 10);
            else
                return fallback;
        }
        return RGB(rgb >> 16, rgb >> 8, rgb);
    }
    return ReadValue(path, key, fallback, 0, 0xffffff);
}

BOOL ReadWindowPosition(const WCHAR *name, POINT *point)
{
    WCHAR path[MAX_PATH], text[40], *end, *second;
    LONG x, y;
    if (!SettingsPath(path) ||
        !GetPrivateProfileStringW(L"WindowPositions", name, L"", text, ARRAYSIZE(text), path))
        return FALSE;
    x = wcstol(text, &end, 10);
    if (end == text || *end != L',')
        return FALSE;
    second = end + 1;
    y = wcstol(second, &end, 10);
    if (end == second || *end)
        return FALSE;
    point->x = x;
    point->y = y;
    return TRUE;
}

BOOL WriteWindowPosition(const WCHAR *name, POINT point)
{
    WCHAR path[MAX_PATH], text[40];
    if (!SettingsPath(path))
        return FALSE;
    wsprintfW(text, L"%ld,%ld", point.x, point.y);
    return WritePrivateProfileStringW(L"WindowPositions", name, text, path);
}

BOOL ParseInterval(const WCHAR *text, DWORD *interval)
{
    DWORD value = 0;
    if (!*text)
        return FALSE;
    for (; *text; ++text) {
        if (*text < L'0' || *text > L'9')
            return FALSE;
        value = value * 10 + (*text - L'0');
        if (value > 60)
            return FALSE;
    }
    if (!value)
        return FALSE;
    *interval = value;
    return TRUE;
}

void LoadSettings(Settings *settings)
{
    static const Settings defaults = {0, RGB(0, 255, 0), RGB(255, 0, 0), 1, TRUE, TRUE};
    WCHAR path[MAX_PATH];

    *settings = defaults;
    if (!SettingsPath(path))
        return;
    settings->drives = ReadDrives(path);
    settings->freeColor = ReadColor(path, keys[1], defaults.freeColor);
    settings->usedColor = ReadColor(path, keys[2],
        ReadColor(path, legacyUsedColorKey, defaults.usedColor));
    settings->interval = ReadValue(path, keys[3], defaults.interval, 1, 60);
    settings->automaticStart = ReadValue(path, keys[4], defaults.automaticStart, 0, 1);
    settings->drawDriveLetter = ReadValue(path, keys[5], defaults.drawDriveLetter, 0, 1);
}

BOOL UpdateAutomaticStart(BOOL enabled)
{
    WCHAR command[260];
    WCHAR existing[260];
    HKEY key;
    LSTATUS result;
    DWORD count;
    DWORD bytes = sizeof(existing);
    command[0] = L'"';
    count = GetModuleFileNameW(NULL, command + 1, ARRAYSIZE(command) - 2);
    if (!count || count >= ARRAYSIZE(command) - 2)
        return FALSE;
    command[count + 1] = L'"';
    command[count + 2] = L'\0';
    result = RegGetValueW(HKEY_CURRENT_USER, runKey, applicationName, RRF_RT_REG_SZ,
                          NULL, existing, &bytes);
    if (result == ERROR_SUCCESS) {
        if (lstrcmpiW(existing, command))
            return TRUE;
        if (!enabled)
            return RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, applicationName) == ERROR_SUCCESS;
        return TRUE;
    }
    if (result != ERROR_FILE_NOT_FOUND)
        return FALSE;
    if (!enabled)
        return TRUE;
    result = RegCreateKeyExW(HKEY_CURRENT_USER, runKey, 0, NULL, 0, KEY_SET_VALUE,
                            NULL, &key, NULL);
    if (result != ERROR_SUCCESS)
        return FALSE;
    result = RegSetValueExW(key, applicationName, 0, REG_SZ, (const BYTE *)command,
                           (count + 3) * sizeof(WCHAR));
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

BOOL SaveSettings(const Settings *settings, const Settings *previous)
{
    WCHAR directory[MAX_PATH];
    WCHAR target[MAX_PATH];
    WCHAR temporary[MAX_PATH];
    WCHAR letters[52];
    const DWORD values[] = {settings->drives, settings->freeColor, settings->usedColor,
        settings->interval, settings->automaticStart, settings->drawDriveLetter};
    unsigned i;
    unsigned length = 0;
    BOOL success = FALSE;

    if (!SettingsPath(target) || !ExecutableDirectory(directory) ||
        !GetTempFileNameW(directory, L"TDS", 0, temporary))
        return FALSE;
    if (!CopyFileW(target, temporary, FALSE) && GetLastError() != ERROR_FILE_NOT_FOUND)
        goto done;
    for (i = 0; i < 26; ++i) {
        if (settings->drives & (1u << i)) {
            if (length)
                letters[length++] = L',';
            letters[length++] = (WCHAR)(L'A' + i);
        }
    }
    letters[length] = L'\0';
    if (!WritePrivateProfileStringW(section, keys[0], letters, temporary))
        goto done;
    for (i = 1; i < ARRAYSIZE(keys); ++i) {
        WCHAR text[16];
        if (i <= 2)
            FormatOptionColor(text, values[i]);
        else
            wsprintfW(text, L"%u", values[i]);
        if (!WritePrivateProfileStringW(section, keys[i], text, temporary))
            goto done;
    }
    if (!WritePrivateProfileStringW(section, legacyUsedColorKey, NULL, temporary))
        goto done;
    WritePrivateProfileStringW(NULL, NULL, NULL, temporary);
    if (!UpdateAutomaticStart(settings->automaticStart != 0))
        goto done;
    success = MoveFileExW(temporary, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!success)
        UpdateAutomaticStart(previous->automaticStart != 0);
done:
    if (!success)
        DeleteFileW(temporary);
    return success;
}

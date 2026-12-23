#include "settings.h"
#include <stdlib.h>

static const WCHAR runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR applicationName[] = L"Tray Drive Size";
static const WCHAR section[] = L"Options";
static const WCHAR legacyUsedColorKey[] = L"AllocatedColor";

/* Key order matches the Settings fields that SaveSettings writes. */
enum { KEY_DRIVES, KEY_FREE_COLOR, KEY_USED_COLOR, KEY_INTERVAL, KEY_AUTOMATIC_START,
       KEY_DRAW_LETTER, KEY_COUNT };
static const WCHAR *const keys[KEY_COUNT] = {
    L"Drives", L"FreeColor", L"UsedColor", L"PollingInterval",
    L"AutomaticStart", L"DrawDriveLetter"
};

/* Accepts only a nonempty run of decimal digits whose value is from low to high. */
static BOOL ParseDecimal(const WCHAR *text, DWORD low, DWORD high, DWORD *result)
{
    DWORD value = 0;
    if (!*text)
        return FALSE;
    for (; *text; ++text) {
        if (*text < L'0' || *text > L'9' || value > high / 10)
            return FALSE;
        value = value * 10 + (DWORD)(*text - L'0');
        if (value > high)
            return FALSE;
    }
    if (value < low)
        return FALSE;
    *result = value;
    return TRUE;
}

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
    DWORD value;
    DWORD length = GetPrivateProfileStringW(section, key, L"", text, ARRAYSIZE(text), path);
    /* A value that fills the buffer may have been cut short. */
    if (length >= ARRAYSIZE(text) - 1 || !ParseDecimal(text, low, high, &value))
        return fallback;
    return value;
}

static DWORD ReadDrives(const WCHAR *path)
{
    WCHAR value[256];
    LPCWSTR next = value;
    DWORD mask = 0;
    DWORD length = GetPrivateProfileStringW(section, keys[KEY_DRIVES], L"", value,
                                            ARRAYSIZE(value), path);
    if (!length || length >= ARRAYSIZE(value) - 1)
        return 0;
    /* Accept old decimal masks until the next save writes the letter list. */
    if (value[0] >= L'0' && value[0] <= L'9')
        return ParseDecimal(value, 0, 0x03ffffff, &mask) ? mask : 0;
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
        mask |= DriveBit((unsigned)(letter - L'A'));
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
    return ParseDecimal(text, MIN_INTERVAL, MAX_INTERVAL, interval);
}

void LoadSettings(Settings *settings)
{
    static const Settings defaults = {0, RGB(0, 255, 0), RGB(255, 0, 0), 1, TRUE, TRUE};
    WCHAR path[MAX_PATH];

    *settings = defaults;
    if (!SettingsPath(path))
        return;
    settings->drives = ReadDrives(path);
    settings->freeColor = ReadColor(path, keys[KEY_FREE_COLOR], defaults.freeColor);
    settings->usedColor = ReadColor(path, keys[KEY_USED_COLOR],
        ReadColor(path, legacyUsedColorKey, defaults.usedColor));
    settings->interval = ReadValue(path, keys[KEY_INTERVAL], defaults.interval,
                                   MIN_INTERVAL, MAX_INTERVAL);
    settings->automaticStart = ReadValue(path, keys[KEY_AUTOMATIC_START],
                                         defaults.automaticStart, 0, 1);
    settings->drawDriveLetter = ReadValue(path, keys[KEY_DRAW_LETTER],
                                          defaults.drawDriveLetter, 0, 1);
}

/* A Run entry is stale if the executable it names no longer exists. Other
   failures, such as an unplugged removable drive, keep the other copy's entry. */
static BOOL RunEntryIsStale(LPWSTR entry)
{
    LPWSTR path = entry;
    DWORD attributes;
    if (*path == L'"') {
        LPWSTR end = ++path;
        while (*end && *end != L'"')
            ++end;
        if (!*end)
            return FALSE;
        *end = L'\0';
    }
    if (!*path)
        return TRUE;
    attributes = GetFileAttributesW(path);
    if (attributes != INVALID_FILE_ATTRIBUTES)
        return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    attributes = GetLastError();
    return attributes == ERROR_FILE_NOT_FOUND || attributes == ERROR_PATH_NOT_FOUND;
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
        BOOL own = !lstrcmpiW(existing, command);
        if (!own && !RunEntryIsStale(existing))
            return TRUE;
        if (!enabled)
            return RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, applicationName) == ERROR_SUCCESS;
        if (own)
            return TRUE;
    } else if (result != ERROR_FILE_NOT_FOUND) {
        return FALSE;
    } else if (!enabled) {
        return TRUE;
    }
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
    const DWORD values[KEY_COUNT] = {settings->drives, settings->freeColor, settings->usedColor,
        settings->interval, settings->automaticStart, settings->drawDriveLetter};
    unsigned i;
    unsigned length = 0;
    BOOL success = FALSE;

    if (!SettingsPath(target) || !ExecutableDirectory(directory) ||
        !GetTempFileNameW(directory, L"TDS", 0, temporary))
        return FALSE;
    if (!CopyFileW(target, temporary, FALSE) && GetLastError() != ERROR_FILE_NOT_FOUND)
        goto done;
    for (i = 0; i < DRIVE_COUNT; ++i) {
        if (settings->drives & DriveBit(i)) {
            if (length)
                letters[length++] = L',';
            letters[length++] = (WCHAR)(L'A' + i);
        }
    }
    letters[length] = L'\0';
    if (!WritePrivateProfileStringW(section, keys[KEY_DRIVES], letters, temporary))
        goto done;
    for (i = KEY_DRIVES + 1; i < KEY_COUNT; ++i) {
        WCHAR text[16];
        if (i == KEY_FREE_COLOR || i == KEY_USED_COLOR)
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

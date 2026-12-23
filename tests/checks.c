#include <stdio.h>
#include <math.h>
#include "drive.h"
#include "icons.h"
#include "settings.h"
#include "resource.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, WCHAR *, int);

#define CHECK(condition) do { if (!(condition)) { puts(#condition); return FALSE; } } while (0)

static BOOL CheckSpace(void)
{
    SpaceReading value;
    unsigned level;
    for (level = 0; level <= 14; ++level) {
        CHECK(MeasureSpace(2800, 2800 - 200 * level, &value) && value.level == level);
        if (level < 14) {
            unsigned threshold = 100 + 200 * level;
            CHECK(MeasureSpace(2800, 2801 - threshold, &value) && value.level == level);
            CHECK(MeasureSpace(2800, 2800 - threshold, &value) && value.level == level + 1);
            CHECK(MeasureSpace(2800, 2799 - threshold, &value) && value.level == level + 1);
        }
    }
    CHECK(!MeasureSpace(0, 0, &value));
    CHECK(!MeasureSpace(1, 2, &value));
    CHECK(MeasureSpace(8ull << 40, 2ull << 40, &value));
    CHECK(value.percent == 75);
    CHECK(MeasureSpace(MAXULONGLONG, MAXULONGLONG - 1, &value) && value.level == 0);
    CHECK(MeasureSpace(MAXULONGLONG, 1, &value) && value.level == 14);
    CHECK(MeasureSpace(MAXULONGLONG, MAXULONGLONG / 2, &value) && value.level == 7);
    return TRUE;
}

static BOOL CheckIntervals(void)
{
    static const WCHAR *invalid[] = {L"", L"0", L"61", L"1.5", L"abc", L"-1", L" 1", L"4294967297"};
    WCHAR input[8];
    DWORD saved;
    unsigned i;
    for (i = 1; i <= 60; ++i) {
        wsprintfW(input, L"%u", i);
        CHECK(ParseInterval(input, &saved) && saved == i);
    }
    for (i = 0; i < ARRAYSIZE(invalid); ++i)
        CHECK(!ParseInterval(invalid[i], &saved) && saved == 60);
    return TRUE;
}

static BOOL CheckTooltip(void)
{
    static const ULONGLONG amounts[] = {
        0, 999, 1000, 999999, 1000000, 999999999, 1000000000,
        999999999999ull, 1000000000000ull, 1999999999999ull
    };
    static const LPCWSTR labels[] = {
        L"0 B", L"999 B", L"1 KB", L"999 KB", L"1 MB", L"999 MB", L"1 GB",
        L"999 GB", L"1 TB", L"1 TB"
    };
    WCHAR tooltip[DRIVE_TOOLTIP_LENGTH], expected[DRIVE_TOOLTIP_LENGTH];
    SpaceReading reading;
    unsigned i;
    for (i = 0; i < ARRAYSIZE(amounts); ++i) {
        if (amounts[i]) {
            CHECK(MeasureSpace(2 * amounts[i], amounts[i], &reading));
            FormatDriveTooltip(tooltip, &reading);
            wsprintfW(expected, L"Free 50%% (%s)\nUsed 50%% (%s)", labels[i], labels[i]);
            CHECK(!lstrcmpW(tooltip, expected));
        }
    }
    CHECK(MeasureSpace(200, 199, &reading));
    FormatDriveTooltip(tooltip, &reading);
    CHECK(!lstrcmpW(tooltip, L"Free 99% (199 B)\nUsed 1% (1 B)"));
    CHECK(MeasureSpace(MAXULONGLONG, 0, &reading));
    FormatDriveTooltip(tooltip, &reading);
    CHECK(!lstrcmpW(tooltip, L"Free 0% (0 B)\nUsed 100% (18446744 TB)"));
    return TRUE;
}

static BOOL CheckRegistryValues(void)
{
    const WCHAR runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    const WCHAR name[] = L"Tray Drive Size";
    Settings defaults;
    Settings actual;
    Settings selected = { (1u << 2) | (1u << 4), RGB(18, 52, 86), RGB(171, 205, 239), 30, FALSE, FALSE };
    WCHAR command[260];
    DWORD bytes = sizeof(command);

    LoadSettings(&defaults);
    CHECK(defaults.drives == 0 && defaults.interval == 1 && defaults.automaticStart);
    CHECK(defaults.freeColor == RGB(0, 255, 0) && defaults.usedColor == RGB(255, 0, 0));
    CHECK(UpdateAutomaticStart(TRUE));
    CHECK(RegGetValueW(HKEY_CURRENT_USER, runKey, name, RRF_RT_REG_SZ, NULL,
                      command, &bytes) == ERROR_SUCCESS);
    CHECK(command[0] == L'"' && command[lstrlenW(command) - 1] == L'"');
    CHECK(SaveSettings(&selected, &defaults));
    CHECK(RegGetValueW(HKEY_CURRENT_USER, runKey, name, RRF_RT_REG_SZ, NULL,
                      command, &bytes) == ERROR_FILE_NOT_FOUND);
    LoadSettings(&actual);
    CHECK(actual.drives == selected.drives && actual.freeColor == selected.freeColor);
    CHECK(actual.usedColor == selected.usedColor && actual.interval == selected.interval);
    CHECK(actual.automaticStart == selected.automaticStart);
    {
        WCHAR path[MAX_PATH];
        Settings changed = selected;
        HANDLE locked;
        BOOL saved;
        CHECK(SettingsPath(path));
        locked = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL, NULL);
        CHECK(locked != INVALID_HANDLE_VALUE);
        changed.interval = 10;
        changed.automaticStart = TRUE;
        saved = SaveSettings(&changed, &selected);
        CloseHandle(locked);
        CHECK(!saved);
        LoadSettings(&actual);
        CHECK(actual.interval == selected.interval && actual.automaticStart == selected.automaticStart);
        bytes = sizeof(command);
        CHECK(RegGetValueW(HKEY_CURRENT_USER, runKey, name, RRF_RT_REG_SZ, NULL,
                          command, &bytes) == ERROR_FILE_NOT_FOUND);
    }
    {
        /* An existing file stands in for another copy of the application. */
        WCHAR otherCopy[MAX_PATH + 2];
        WCHAR system[MAX_PATH];
        WCHAR staleCopy[MAX_PATH + 2];
        WCHAR own[MAX_PATH + 2];
        DWORD length;
        CHECK(GetSystemDirectoryW(system, ARRAYSIZE(system)));
        wsprintfW(otherCopy, L"\"%s\\kernel32.dll\"", system);
        wsprintfW(staleCopy, L"\"%s\\Missing folder 7f3c\\TrayDriveSize.exe\"", system);
        CHECK(RegSetKeyValueW(HKEY_CURRENT_USER, runKey, name, REG_SZ, otherCopy,
                             (lstrlenW(otherCopy) + 1) * sizeof(WCHAR)) == ERROR_SUCCESS);
        CHECK(UpdateAutomaticStart(TRUE) && UpdateAutomaticStart(FALSE));
        bytes = sizeof(command);
        CHECK(RegGetValueW(HKEY_CURRENT_USER, runKey, name, RRF_RT_REG_SZ, NULL,
                          command, &bytes) == ERROR_SUCCESS && !lstrcmpW(command, otherCopy));

        own[0] = L'"';
        length = GetModuleFileNameW(NULL, own + 1, MAX_PATH);
        CHECK(length && length < MAX_PATH);
        lstrcatW(own, L"\"");
        CHECK(RegSetKeyValueW(HKEY_CURRENT_USER, runKey, name, REG_SZ, staleCopy,
                             (lstrlenW(staleCopy) + 1) * sizeof(WCHAR)) == ERROR_SUCCESS);
        CHECK(UpdateAutomaticStart(TRUE));
        bytes = sizeof(command);
        CHECK(RegGetValueW(HKEY_CURRENT_USER, runKey, name, RRF_RT_REG_SZ, NULL,
                          command, &bytes) == ERROR_SUCCESS && !lstrcmpiW(command, own));
        CHECK(RegSetKeyValueW(HKEY_CURRENT_USER, runKey, name, REG_SZ, staleCopy,
                             (lstrlenW(staleCopy) + 1) * sizeof(WCHAR)) == ERROR_SUCCESS);
        CHECK(UpdateAutomaticStart(FALSE));
        bytes = sizeof(command);
        CHECK(RegGetValueW(HKEY_CURRENT_USER, runKey, name, RRF_RT_REG_SZ, NULL,
                          command, &bytes) == ERROR_FILE_NOT_FOUND);
    }
    return TRUE;
}

typedef struct {
    DWORD mainThread;
    BOOL startedHidden;
} StartupCheck;

static DWORD WINAPI ObserveStartup(void *context)
{
    StartupCheck *check = context;
    unsigned attempt;
    for (attempt = 0; attempt < 100; ++attempt) {
        HWND window = FindWindowW(L"Edireq.TrayDriveSize", NULL);
        DWORD process = 0;
        if (window)
            GetWindowThreadProcessId(window, &process);
        if (process == GetCurrentProcessId()) {
            check->startedHidden = !IsWindowVisible(window);
            PostMessageW(window, WM_CLOSE, 0, 0);
            return 0;
        }
        Sleep(20);
    }
    PostThreadMessageW(check->mainThread, WM_QUIT, 1, 0);
    return 1;
}

static BOOL CheckStartup(void)
{
    HMODULE module = GetModuleHandleW(NULL);
    StartupCheck check = { GetCurrentThreadId(), FALSE };
    HANDLE observer;
    MSG message;
    int result;
    HANDLE running = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\Edireq.TrayDriveSize");

    CHECK(FindResourceW(module, MAKEINTRESOURCEW(IDD_OPTIONS), RT_DIALOG) != NULL);
    CHECK(FindResourceW(module, MAKEINTRESOURCEW(IDD_ABOUT), RT_DIALOG) != NULL);
    CHECK(FindResourceW(module, MAKEINTRESOURCEW(IDI_DRIVE), RT_GROUP_ICON) != NULL);
    if (running) {
        CloseHandle(running);
        puts("Skipped this startup check because an application instance is already running.");
        return TRUE;
    }
    PeekMessageW(&message, NULL, WM_USER, WM_USER, PM_NOREMOVE);
    observer = CreateThread(NULL, 0, ObserveStartup, &check, 0, NULL);
    CHECK(observer != NULL);
    result = wWinMain(module, NULL, NULL, SW_SHOWNORMAL);
    WaitForSingleObject(observer, INFINITE);
    CloseHandle(observer);
    CHECK(result == 0 && check.startedHidden);
    return TRUE;
}

static BOOL CheckIsolatedSettings(void)
{
    WCHAR keyName[80];
    HKEY testKey;
    DWORD disposition;
    BOOL passed = FALSE;

    wsprintfW(keyName, L"Software\\TrayDriveSize-Test-%u", GetCurrentProcessId());
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, keyName, 0, NULL, REG_OPTION_NON_VOLATILE,
                         KEY_ALL_ACCESS, NULL, &testKey, &disposition) == ERROR_SUCCESS);
    if (disposition == REG_CREATED_NEW_KEY) {
        if (RegOverridePredefKey(HKEY_CURRENT_USER, testKey) == ERROR_SUCCESS) {
            WCHAR ini[MAX_PATH];
            if (SettingsPath(ini) && GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES) {
                passed = CheckStartup() && CheckRegistryValues();
                DeleteFileW(ini);
            }
            CHECK(RegOverridePredefKey(HKEY_CURRENT_USER, NULL) == ERROR_SUCCESS);
        }
        RegCloseKey(testKey);
        CHECK(RegDeleteTreeW(HKEY_CURRENT_USER, keyName) == ERROR_SUCCESS);
    } else {
        RegCloseKey(testKey);
    }
    return passed;
}

static BOOL HasIconDimensions(HICON icon, SIZE size)
{
    ICONINFO info;
    BITMAP bitmap;
    BOOL matches;
    if (!GetIconInfo(icon, &info))
        return FALSE;
    matches = GetObjectW(info.hbmColor, sizeof(bitmap), &bitmap) == sizeof(bitmap) &&
        bitmap.bmWidth == size.cx && bitmap.bmHeight == size.cy;
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    return matches;
}

static BOOL ReadIconPixels(HICON icon, DWORD *pixels)
{
    ICONINFO info;
    BITMAPINFO dib = {0};
    HDC dc;
    BOOL success = FALSE;
    if (!GetIconInfo(icon, &info))
        return FALSE;
    dc = GetDC(NULL);
    if (dc) {
        dib.bmiHeader.biSize = sizeof(dib.bmiHeader);
        dib.bmiHeader.biWidth = 16;
        dib.bmiHeader.biHeight = -16;
        dib.bmiHeader.biPlanes = 1;
        dib.bmiHeader.biBitCount = 32;
        success = GetDIBits(dc, info.hbmColor, 0, 16, pixels, &dib, DIB_RGB_COLORS) == 16;
        ReleaseDC(NULL, dc);
    }
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    return success;
}

static BOOL CheckIconCache(void)
{
    static IconCache cache;
    COLORREF freeColor = RGB(0, 255, 0);
    COLORREF usedColor = RGB(255, 0, 0);
    SIZE baseSize = {16, 16};
    SIZE scaledSize = {32, 32};
    DWORD pixels[16 * 16];
    IconSet *first;
    IconSet *second;
    HICON original;
    unsigned level;

    first = GetDriveIcons(&cache, 2, baseSize, freeColor, usedColor, TRUE);
    CHECK(first != NULL && first->unavailable != NULL);
    for (level = 0; level < 15; ++level)
        CHECK(first->levels[level] != NULL && HasIconDimensions(first->levels[level], baseSize));
    CHECK(ReadIconPixels(first->levels[0], pixels) && (pixels[2 * 16 + 7] & 0xffffff) == 0x00ff00);
    CHECK(ReadIconPixels(first->levels[14], pixels) && (pixels[2 * 16 + 7] & 0xffffff) == 0xff0000);
    CHECK(ReadIconPixels(first->unavailable, pixels) &&
          (pixels[4 * 16 + 6] & 0xffffff) == 0xffffff &&
          (pixels[3 * 16 + 6] & 0xffffff) == 0 &&
          (pixels[7 * 16 + 2] & 0xffffff) == 0x5b646e);
    CHECK(first->pending != NULL && first->pending != first->unavailable);
    CHECK(ReadIconPixels(first->pending, pixels) &&
          (pixels[1 * 16 + 8] & 0xffffff) == 0x5b646e &&
          pixels[2 * 16 + 2] == 0);
    original = first->levels[3];
    second = GetDriveIcons(&cache, 2, baseSize, freeColor, usedColor, TRUE);
    CHECK(second != NULL && second->levels[3] == original);
    second = GetDriveIcons(&cache, 3, baseSize, freeColor, usedColor, TRUE);
    CHECK(second != NULL && second->levels[3] != original);
    second = GetDriveIcons(&cache, 2, baseSize, freeColor, RGB(32, 64, 123), TRUE);
    CHECK(second != NULL && second->levels[3] != original);
    second = GetDriveIcons(&cache, 2, baseSize, freeColor, usedColor, TRUE);
    CHECK(second != NULL && second->levels[3] == original);
    second = GetDriveIcons(&cache, 2, scaledSize, freeColor, usedColor, TRUE);
    CHECK(second != NULL && HasIconDimensions(second->levels[3], scaledSize));
    FreeDriveIcons(&cache);
    return TRUE;
}

static BOOL CheckRectangles(void)
{
    static IconCache cache;
    static DWORD pixels[32 * 32];
    const COLORREF freeColor = RGB(18, 52, 86), usedColor = RGB(171, 205, 239);
    HDC dc = GetDC(NULL);
    int size;
    CHECK(dc);
    for (size = 16; size <= 32; size *= 2) {
        SIZE dimensions = {size, size};
        int border = size / 16;
        IconSet *set = GetDriveIcons(&cache, 2, dimensions, freeColor, usedColor, FALSE);
        int level;
        CHECK(set);
        for (level = 0; level <= 14; ++level) {
            ICONINFO info;
            BITMAPINFO dib = {0};
            int x, y;
            CHECK(GetIconInfo(set->levels[level], &info));
            dib.bmiHeader.biSize = sizeof(dib.bmiHeader);
            dib.bmiHeader.biWidth = size;
            dib.bmiHeader.biHeight = -size;
            dib.bmiHeader.biPlanes = 1;
            dib.bmiHeader.biBitCount = 32;
            CHECK(GetDIBits(dc, info.hbmColor, 0, size, pixels, &dib, DIB_RGB_COLORS) == size);
            DeleteObject(info.hbmColor);
            DeleteObject(info.hbmMask);
            for (y = 0; y < size; ++y) {
                for (x = 0; x < size; ++x) {
                    DWORD expected = 0;
                    if (x >= border && x < size - border && y >= border && y < size - border)
                        expected = y >= size - border - level * border ? 0xffabcdef : 0xff123456;
                    CHECK(pixels[y * size + x] == expected);
                }
            }
        }
        CHECK(GetDriveIcons(&cache, 2, dimensions, freeColor, usedColor, TRUE)->levels[7] != set->levels[7]);
    }
    ReleaseDC(NULL, dc);
    FreeDriveIcons(&cache);
    puts("SWFN-74 PASS native 16x16 and 32x32 bitmaps have exact transparent borders and configured fill colors at all 15 levels.");
    return TRUE;
}

static BOOL CheckLiveDrive(void)
{
    WCHAR windows[MAX_PATH];
    SpaceReading reading = {0};
    unsigned drive;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    BOOL success;

    CHECK(GetWindowsDirectoryW(windows, ARRAYSIZE(windows)) && windows[1] == L':');
    drive = (unsigned)(windows[0] - L'A');
    success = drive < DRIVE_COUNT && ReadDriveSpace(drive, &reading);
    if (SUCCEEDED(com))
        CoUninitialize();
    CHECK(success && reading.percent >= 0 && reading.percent <= 100 && reading.level <= 14);
    return TRUE;
}

int main(void)
{
    if (!CheckSpace() || !CheckIntervals() || !CheckTooltip() || !CheckIconCache() || !CheckRectangles() ||
        !CheckLiveDrive() || !CheckIsolatedSettings())
        return 1;
    puts("Passed rectangular fill boundaries, 64-bit capacity, a live drive read, interval input,");
    puts("icon rendering and caching, and isolated settings.");
    return 0;
}

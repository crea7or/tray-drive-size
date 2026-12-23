#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include "../src/drive.h"

enum { C_DRIVE = 2, D_DRIVE, E_DRIVE, F_DRIVE, ICON_LIMIT = 28 };
typedef struct {
    ULONGLONG total, freeBytes, callerTotal, callerFree;
    BOOL valid;
} Volume;
static Volume volumes[DRIVE_COUNT];
static DWORD mounted;
static LONG queryCount[DRIVE_COUNT];
static LONG scheduledPeriod;
static LONG scheduledFirst;
static COLORREF pickerColor;
static UINT menuChoice, menuCalls, badMenu;
static UINT defaultMenuItem, exploreMenuState, exploreCalls;
static WCHAR exploredDrive[MAX_PATH];
static UINT rowMenuState;
static BOOL rowMenuLabels;
static DWORD shellCalls, deleteCalls;
static BOOL shellIcons[ICON_LIMIT];
static HICON shellImages[ICON_LIMIT];
static WCHAR shellTips[ICON_LIMIT][128];
static WCHAR requestedUrl[128];
static UINT invalidMessages;
static BOOL alertWasVisible;
static WCHAR lastAlert[128];
static HANDLE slowDriveGate;
static BOOL blockDriveRegistration;
static BOOL blockEmptyRegistration;
static RECT testWorkArea;
static BOOL useQuotaFixture;
static WCHAR quotaVolume = L'A';
static ULONGLONG quotaClock;
static unsigned quotaQueries;

static BOOL WINAPI ReadFree(LPCWSTR root, PULARGE_INTEGER callerFree, PULARGE_INTEGER callerTotal,
                            PULARGE_INTEGER freeBytes)
{
    unsigned drive = root[0] - L'A';
    Volume *v = &volumes[drive];
    InterlockedIncrement(&queryCount[drive]);
    if (drive == C_DRIVE && slowDriveGate)
        WaitForSingleObject(slowDriveGate, 10000);
    if (!v->valid)
        return FALSE;
    if (callerFree)
        callerFree->QuadPart = v->callerFree;
    if (callerTotal)
        callerTotal->QuadPart = v->callerTotal;
    if (freeBytes)
        freeBytes->QuadPart = v->freeBytes;
    return TRUE;
}

static HRESULT WINAPI ReadCapacity(LPCWSTR root, DISK_SPACE_INFORMATION *result)
{
    Volume *v = &volumes[root[0] - L'A'];
    if (useQuotaFixture && root[0] == L'F')
        return E_NOTIMPL;
    ZeroMemory(result, sizeof(*result));
    result->ActualTotalAllocationUnits = v->total;
    result->CallerTotalAllocationUnits = v->callerTotal;
    result->SectorsPerAllocationUnit = 1;
    result->BytesPerSector = 1;
    return S_OK;
}

static FARPROC WINAPI ResolveCapacity(HMODULE module, LPCSTR name)
{
    if (!lstrcmpA(name, "GetDiskSpaceInformationW"))
        return (FARPROC)(void *)ReadCapacity;
    return GetProcAddress(module, name);
}

static DWORD WINAPI ListVolumes(void)
{
    return mounted;
}

static BOOL WINAPI QuotaVolumeInfo(LPCWSTR root, LPWSTR name, DWORD nameSize,
                                  LPDWORD serial, LPDWORD maxComponent, LPDWORD flags,
                                  LPWSTR fs, DWORD fsSize)
{
    if (useQuotaFixture && root[0] == L'F') {
        *flags = FILE_VOLUME_QUOTAS;
        return TRUE;
    }
    return GetVolumeInformationW(root, name, nameSize, serial, maxComponent, flags, fs, fsSize);
}

static BOOL WINAPI QuotaMountName(LPCWSTR root, LPWSTR name, DWORD size)
{
    if (useQuotaFixture && root[0] == L'F' && size >= 2) {
        name[0] = quotaVolume;
        name[1] = 0;
        return TRUE;
    }
    return GetVolumeNameForVolumeMountPointW(root, name, size);
}

static ULONGLONG WINAPI QuotaClock(void)
{
    return useQuotaFixture ? quotaClock : GetTickCount64();
}

static HRESULT WINAPI QuotaCreate(REFCLSID classId, LPUNKNOWN outer, DWORD context,
                                  REFIID interfaceId, LPVOID *result);

#define GetDiskFreeSpaceExW ReadFree
#define GetProcAddress ResolveCapacity
#define GetLogicalDrives ListVolumes
#define GetVolumeInformationW QuotaVolumeInfo
#define GetVolumeNameForVolumeMountPointW QuotaMountName
#define GetTickCount64 QuotaClock
#define CoCreateInstance QuotaCreate
#include "../src/drive.c"
#undef GetDiskFreeSpaceExW
#undef GetProcAddress
#undef GetLogicalDrives
#undef GetVolumeInformationW
#undef GetVolumeNameForVolumeMountPointW
#undef GetTickCount64
#undef CoCreateInstance

static ULONG STDMETHODCALLTYPE ReleaseQuota(IConnectionPointContainer *control)
{
    (void)control;
    return 0;
}

static HRESULT STDMETHODCALLTYPE InitializeQuota(DiskQuota *control, LPCWSTR root, BOOL write)
{
    (void)control; (void)root; (void)write;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE GetQuota(DiskQuota *control, DWORD *state)
{
    (void)control;
    ++quotaQueries;
    *state = DISKQUOTA_STATE_DISABLED;
    return S_OK;
}

static HRESULT WINAPI QuotaCreate(REFCLSID classId, LPUNKNOWN outer, DWORD context,
                                  REFIID interfaceId, LPVOID *result)
{
    static const DiskQuotaVtable vtable = {{0, 0, ReleaseQuota, 0, 0}, InitializeQuota, NULL, GetQuota};
    static DiskQuota fixture = {&vtable};
    if (useQuotaFixture) {
        *result = &fixture;
        return S_OK;
    }
    return CoCreateInstance(classId, outer, context, interfaceId, result);
}

static BOOL WINAPI NotifyShell(DWORD message, PNOTIFYICONDATAW data)
{
    unsigned id = data->uID;
    ++shellCalls;
    if (!id || id >= ICON_LIMIT)
        return FALSE;
    if (blockDriveRegistration && id <= DRIVE_COUNT && message == NIM_ADD)
        return FALSE;
    if (blockEmptyRegistration && id == DRIVE_COUNT + 1 && message == NIM_ADD)
        return FALSE;
    if (message == NIM_DELETE) {
        if (!shellIcons[id])
            return FALSE;
        shellIcons[id] = FALSE;
        ++deleteCalls;
        return TRUE;
    }
    if (message == NIM_SETVERSION)
        return shellIcons[id];
    if ((message == NIM_ADD && shellIcons[id]) || (message == NIM_MODIFY && !shellIcons[id]))
        return FALSE;
    shellIcons[id] = TRUE;
    shellImages[id] = data->hIcon;
    lstrcpynW(shellTips[id], data->szTip, ARRAYSIZE(shellTips[id]));
    return TRUE;
}

static BOOL WINAPI TrackMenu(HMENU menu, UINT flags, int x, int y, int reserved, HWND owner, const RECT *rect)
{
    (void)flags; (void)x; (void)y; (void)reserved; (void)owner; (void)rect;
    if (GetMenuItemCount(menu) == 2) {
        WCHAR first[24], second[24];
        GetMenuStringW(menu, 0, first, ARRAYSIZE(first), MF_BYPOSITION);
        GetMenuStringW(menu, 1, second, ARRAYSIZE(second), MF_BYPOSITION);
        rowMenuLabels = !lstrcmpW(first, L"&Open") && !lstrcmpW(second, L"Open in &Explorer");
        rowMenuState = GetMenuState(menu, 1, MF_BYPOSITION);
        return (BOOL)menuChoice;
    }
    ++menuCalls;
    defaultMenuItem = GetMenuDefaultItem(menu, FALSE, 0);
    exploreMenuState = GetMenuState(menu, 4, MF_BYCOMMAND);
    if (GetMenuItemCount(menu) != 7 || GetMenuItemID(menu, 0) != 4 ||
        GetMenuItemID(menu, 1) != 5 || GetMenuItemID(menu, 3) != 1 ||
        GetMenuItemID(menu, 4) != 2 || GetMenuItemID(menu, 6) != 3)
        ++badMenu;
    return (BOOL)menuChoice;
}

static BOOL WINAPI PickColor(LPCHOOSECOLORW picker)
{
    picker->rgbResult = pickerColor;
    return TRUE;
}

static HINSTANCE WINAPI OpenUrl(HWND window, LPCWSTR verb, LPCWSTR url, LPCWSTR arguments,
                                LPCWSTR directory, INT show)
{
    (void)window; (void)arguments; (void)directory; (void)show;
    if (!lstrcmpW(verb, L"explore")) {
        ++exploreCalls;
        lstrcpynW(exploredDrive, url, ARRAYSIZE(exploredDrive));
    }
    lstrcpynW(requestedUrl, url, ARRAYSIZE(requestedUrl));
    return (HINSTANCE)(INT_PTR)33;
}

static int WINAPI Alert(HWND owner, LPCWSTR text, LPCWSTR title, UINT flags)
{
    (void)title; (void)flags;
    ++invalidMessages;
    alertWasVisible = IsWindowVisible(owner);
    lstrcpynW(lastAlert, text, ARRAYSIZE(lastAlert));
    return IDOK;
}

static HANDLE WINAPI MakeClock(LPSECURITY_ATTRIBUTES sa, BOOL manual, LPCWSTR name)
{
    return CreateEventW(sa, manual, FALSE, name);
}

static BOOL WINAPI ArmClock(HANDLE clock, const LARGE_INTEGER *due, LONG period,
                            PTIMERAPCROUTINE callback, LPVOID argument, BOOL resume)
{
    (void)clock; (void)callback; (void)argument; (void)resume;
    InterlockedExchange(&scheduledFirst, (LONG)(-due->QuadPart / 10000));
    InterlockedExchange(&scheduledPeriod, period);
    return TRUE;
}

static BOOL WINAPI MonitorInfo(HMONITOR monitor, LPMONITORINFO info)
{
    if (testWorkArea.right > testWorkArea.left) {
        info->rcWork = testWorkArea;
        return TRUE;
    }
    return GetMonitorInfoW(monitor, info);
}

#define Shell_NotifyIconW NotifyShell
#define TrackPopupMenu TrackMenu
#define ChooseColorW PickColor
#define ShellExecuteW OpenUrl
#define MessageBoxW Alert
#define CreateWaitableTimerW MakeClock
#define CancelWaitableTimer ResetEvent
#define SetWaitableTimer ArmClock
#define GetMonitorInfoW MonitorInfo
#include "../src/app.c"
#undef Shell_NotifyIconW
#undef TrackPopupMenu
#undef ChooseColorW
#undef ShellExecuteW
#undef MessageBoxW
#undef CreateWaitableTimerW
#undef CancelWaitableTimer
#undef SetWaitableTimer
#undef GetMonitorInfoW
static WCHAR deniedSearch[MAX_PATH];

static HANDLE WINAPI FindFixtureEntries(LPCWSTR pattern, LPWIN32_FIND_DATAW data)
{
    if (deniedSearch[0] && !lstrcmpW(pattern, deniedSearch)) {
        SetLastError(ERROR_ACCESS_DENIED);
        return INVALID_HANDLE_VALUE;
    }
    return FindFirstFileW(pattern, data);
}

#define TrackPopupMenu TrackMenu
#define ShellExecuteW OpenUrl
#define FindFirstFileW FindFixtureEntries
#include "../src/size_explorer.c"
#undef TrackPopupMenu
#undef ShellExecuteW
#undef FindFirstFileW

#define REQUIRE(condition) do { if (!(condition)) { puts("FAIL: " #condition); return FALSE; } } while (0)
#define STEP(id, text) puts(id " " text)

static void Pump(void)
{
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
        if (message.message != WM_QUIT)
            DispatchMessageW(&message);
    }
}

static BOOL WaitForCount(unsigned drive, LONG count)
{
    unsigned attempt;
    for (attempt = 0; attempt < 300; ++attempt) {
        BOOL done;
        Pump();
        EnterCriticalSection(&polling.lock);
        done = queryCount[drive] >= count && !polling.workers[drive].busy;
        LeaveCriticalSection(&polling.lock);
        if (done) {
            Pump();
            return TRUE;
        }
        Sleep(5);
    }
    return FALSE;
}

static BOOL WaitForLevel(unsigned drive, unsigned level, BOOL valid)
{
    unsigned attempt;
    for (attempt = 0; attempt < 300; ++attempt) {
        Pump();
        if (readings[drive].completed && readings[drive].valid == valid &&
            (!valid || readings[drive].space.level == level))
            return TRUE;
        Sleep(5);
    }
    return FALSE;
}

static void Menu(unsigned icon, unsigned selection)
{
    menuChoice = selection;
    SendMessageW(mainWindow, WM_TRAY, MAKELPARAM(30, 30), MAKELPARAM(WM_CONTEXTMENU, icon));
}

static BOOL OpenOptions(void)
{
    unsigned attempt;
    Menu(settings.drives ? C_DRIVE + 1 : TRAY_EMPTY, MENU_OPTIONS);
    for (attempt = 0; attempt < 300; ++attempt) {
        Pump();
        if (optionsWindow && IsWindowEnabled(GetDlgItem(optionsWindow, IDOK)))
            return TRUE;
        Sleep(5);
    }
    return FALSE;
}

static void Command(HWND dialog, unsigned id)
{
    SendMessageW(dialog, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)GetDlgItem(dialog, id));
}

static BOOL TextEquals(HWND window, LPCWSTR expected)
{
    WCHAR value[256];
    GetWindowTextW(window, value, ARRAYSIZE(value));
    return !lstrcmpW(value, expected);
}

static DWORD IconMask(void)
{
    unsigned id;
    DWORD mask = 0;
    for (id = 1; id < ICON_LIMIT; ++id)
        if (shellIcons[id])
            mask |= 1u << id;
    return mask;
}

static void Supply(unsigned drive, ULONGLONG total, ULONGLONG freeBytes)
{
    Volume value = {total, freeBytes, total, freeBytes, TRUE};
    volumes[drive] = value;
}

static BOOL SaveMask(DWORD mask)
{
    HWND list;
    int index;
    REQUIRE(OpenOptions());
    list = GetDlgItem(optionsWindow, IDC_DRIVE_LIST);
    for (index = 0; index < ListView_GetItemCount(list); ++index) {
        LVITEMW item = {0};
        item.mask = LVIF_PARAM;
        item.iItem = index;
        REQUIRE(ListView_GetItem(list, &item));
        ListView_SetCheckState(list, index, (mask & (1u << item.lParam)) != 0);
    }
    Command(optionsWindow, IDOK);
    REQUIRE(!optionsWindow && settings.drives == mask);
    return TRUE;
}

static BOOL HasAppStyle(HWND win, HWND control)
{
    static HICON largeIconExpected, smallIconExpected;
    NONCLIENTMETRICSW metrics = {0};
    LOGFONTW actual = {0};
    HICON currentLarge = (HICON)SendMessageW(win, WM_GETICON, ICON_BIG, 0);
    HICON currentSmall = (HICON)SendMessageW(win, WM_GETICON, ICON_SMALL, 0);
    HFONT font = (HFONT)SendMessageW(control, WM_GETFONT, 0, 0);
    metrics.cbSize = sizeof(metrics);
    REQUIRE(currentLarge && currentSmall && font);
    if (!largeIconExpected) {
        largeIconExpected = currentLarge;
        smallIconExpected = currentSmall;
    }
    REQUIRE(currentLarge == largeIconExpected && currentSmall == smallIconExpected);
    REQUIRE(SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0));
    REQUIRE(GetObjectW(font, sizeof(actual), &actual) == sizeof(actual));
    REQUIRE(!lstrcmpW(actual.lfFaceName, metrics.lfMessageFont.lfFaceName) &&
            actual.lfHeight == metrics.lfMessageFont.lfHeight &&
            actual.lfWeight == metrics.lfMessageFont.lfWeight);
    return TRUE;
}

static BOOL OpensCentered(HWND win)
{
    RECT rect;
    MONITORINFO monitor = {sizeof(monitor)};
    LONG dx, dy;
    if (!GetWindowRect(win, &rect) ||
        !GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &monitor))
        return FALSE;
    dx = rect.left + rect.right - monitor.rcWork.left - monitor.rcWork.right;
    dy = rect.top + rect.bottom - monitor.rcWork.top - monitor.rcWork.bottom;
    return dx >= -2 && dx <= 2 && dy >= -2 && dy <= 2;
}

static BOOL TestUi(void)
{
    unsigned icon;
    unsigned index;
    HWND list;
    NMHDR link = {0};
    WCHAR notice[64] = {0};
    LRESULT count;

    REQUIRE(!IsWindowVisible(mainWindow));
    REQUIRE(IconMask() == (1u << TRAY_EMPTY) && shellImages[TRAY_EMPTY] == emptyIcon);
    REQUIRE(!lstrcmpW(shellTips[TRAY_EMPTY], L"No drives selected"));
    Menu(TRAY_EMPTY, 0);
    REQUIRE(menuCalls == 1 && !badMenu);
    REQUIRE(defaultMenuItem == (UINT)-1 && (exploreMenuState & MF_GRAYED));
    SendMessageW(mainWindow, WM_TRAY, 0, MAKELPARAM(WM_LBUTTONUP, TRAY_EMPTY));
    SendMessageW(mainWindow, WM_TRAY, 0, MAKELPARAM(WM_LBUTTONDBLCLK, TRAY_EMPTY));
    REQUIRE(!optionsWindow && !aboutWindow && menuCalls == 1);
    REQUIRE(!exploreCalls);
    Menu(TRAY_EMPTY, MENU_ABOUT);
    REQUIRE(aboutWindow && !optionsWindow && IsWindowVisible(aboutWindow));
    REQUIRE(OpensCentered(aboutWindow));
    REQUIRE(HasAppStyle(aboutWindow, GetDlgItem(aboutWindow, IDC_BUILD_VERSION)));
    REQUIRE(TextEquals(GetDlgItem(aboutWindow, IDC_BUILD_VERSION), L"Version " TDS_VERSION));
    REQUIRE(TextEquals(GetDlgItem(aboutWindow, IDC_BUILD_COMMIT), L"Commit " TDS_SOURCE_COMMIT));
    for (HWND child = GetWindow(aboutWindow, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        if (TextEquals(child, L"Built with Edireq (c) 2026"))
            GetWindowTextW(child, notice, ARRAYSIZE(notice));
    REQUIRE(!lstrcmpW(notice, L"Built with Edireq (c) 2026"));
    STEP("SWFN-13", "PASS instrumented About controls match the version header, build commit and exact notice.");
    link.hwndFrom = GetDlgItem(aboutWindow, IDC_WEBSITE);
    link.idFrom = IDC_WEBSITE;
    link.code = NM_CLICK;
    SendMessageW(aboutWindow, WM_NOTIFY, IDC_WEBSITE, (LPARAM)&link);
    REQUIRE(!lstrcmpW(requestedUrl, L"https://edireq.com"));
    STEP("SWFN-15", "PARTIAL link sends the exact HTTPS URL to ShellExecuteW; default browser launch was intercepted.");
    Command(aboutWindow, IDOK);
    REQUIRE(!aboutWindow && !IsWindowVisible(mainWindow));

    REQUIRE(OpenOptions() && !aboutWindow);
    REQUIRE(OpensCentered(optionsWindow));
    REQUIRE(HasAppStyle(optionsWindow, GetDlgItem(optionsWindow, IDC_INTERVAL)));
    list = GetDlgItem(optionsWindow, IDC_DRIVE_LIST);
    count = ListView_GetItemCount(list);
    REQUIRE(count == 2);
    for (index = 0; index < 2; ++index) {
        LVITEMW item = {0};
        item.mask = LVIF_PARAM;
        item.iItem = (int)index;
        REQUIRE(ListView_GetItem(list, &item) && item.lParam == (LPARAM)(C_DRIVE + index));
        REQUIRE(!ListView_GetCheckState(list, index));
        ListView_SetCheckState(list, index, TRUE);
        REQUIRE(ListView_GetCheckState(list, index));
    }
    ListView_SetCheckState(list, 0, FALSE);
    REQUIRE(!ListView_GetCheckState(list, 0) && ListView_GetCheckState(list, 1));
    ListView_SetCheckState(list, 1, FALSE);
    REQUIRE(!ListView_GetCheckState(list, 0) && !ListView_GetCheckState(list, 1));
    STEP("SWFN-36", "PASS two valid letters included once; invalid letter and unlettered volume excluded; checkboxes independent.");
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_FREE_COLOR), L"#00FF00"));
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_USED_COLOR), L"#FF0000"));
    pickerColor = RGB(18, 52, 86);
    Command(optionsWindow, IDC_FREE_COLOR);
    REQUIRE(options.draft.freeColor == pickerColor);
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_FREE_COLOR), L"#123456"));
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_USED_COLOR), L"#FF0000"));
    pickerColor = RGB(171, 205, 239);
    Command(optionsWindow, IDC_USED_COLOR);
    REQUIRE(options.draft.usedColor == pickerColor);
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_FREE_COLOR), L"#123456"));
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_USED_COLOR), L"#ABCDEF"));
    STEP("SWFN-43", "PARTIAL both control commands update their own RGB value and text; native modal picker interaction was simulated.");
    REQUIRE(IsDlgButtonChecked(optionsWindow, IDC_AUTOSTART) == BST_CHECKED);
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_INTERVAL), L"1"));
    Command(optionsWindow, IDCANCEL);
    for (index = 1; index <= 60; ++index) {
        REQUIRE(OpenOptions());
        SetDlgItemInt(optionsWindow, IDC_INTERVAL, index, FALSE);
        Command(optionsWindow, IDOK);
        REQUIRE(!optionsWindow && OpenOptions());
        REQUIRE(GetDlgItemInt(optionsWindow, IDC_INTERVAL, NULL, FALSE) == index);
        Command(optionsWindow, IDCANCEL);
    }
    {
        static const WCHAR *bad[] = {L"0", L"61", L"1.5", L"abc", L""};
        for (index = 0; index < ARRAYSIZE(bad); ++index) {
            REQUIRE(OpenOptions());
            SetDlgItemTextW(optionsWindow, IDC_INTERVAL, bad[index]);
            Command(optionsWindow, IDOK);
            REQUIRE(optionsWindow && invalidMessages == index + 1 && alertWasVisible);
            Command(optionsWindow, IDCANCEL);
            REQUIRE(OpenOptions() && TextEquals(GetDlgItem(optionsWindow, IDC_INTERVAL), L"60"));
            Command(optionsWindow, IDCANCEL);
        }
    }
    STEP("SWFN-47", "PASS Options saved and reopened all 60 legal intervals; rejected all five invalid inputs and retained 60.");

    REQUIRE(SaveMask(1u << C_DRIVE));
    REQUIRE(IconMask() == (1u << (C_DRIVE + 1)));
    REQUIRE(SaveMask((1u << C_DRIVE) | (1u << D_DRIVE)));
    REQUIRE(IconMask() == ((1u << (C_DRIVE + 1)) | (1u << (D_DRIVE + 1))));
    for (icon = C_DRIVE + 1; icon <= D_DRIVE + 1; ++icon) {
        unsigned prior = menuCalls;
        unsigned opened = exploreCalls;
        WCHAR root[] = L"A:\\";
        root[0] = (WCHAR)(L'A' + icon - 1);
        SendMessageW(mainWindow, WM_TRAY, 0, MAKELPARAM(WM_LBUTTONUP, icon));
        REQUIRE(exploreCalls == opened);
        SendMessageW(mainWindow, WM_TRAY, 0, MAKELPARAM(WM_LBUTTONDBLCLK, icon));
        REQUIRE(exploreCalls == opened + 1 && !lstrcmpW(exploredDrive, root));
        REQUIRE(!optionsWindow && !aboutWindow && menuCalls == prior);
        Menu(icon, MENU_EXPLORE);
        REQUIRE(defaultMenuItem == MENU_EXPLORE && !(exploreMenuState & MF_GRAYED));
        REQUIRE(exploreCalls == opened + 2 && !lstrcmpW(exploredDrive, root));
        version4[icon] = FALSE;
        SendMessageW(mainWindow, WM_TRAY, icon, WM_LBUTTONDBLCLK);
        version4[icon] = TRUE;
        REQUIRE(exploreCalls == opened + 3 && !lstrcmpW(exploredDrive, root));
        SendMessageW(mainWindow, WM_TRAY, 0, MAKELPARAM(NIN_KEYSELECT, icon));
        REQUIRE(exploreCalls == opened + 4 && !lstrcmpW(exploredDrive, root));
        SendMessageW(mainWindow, WM_TRAY, 0, MAKELPARAM(NIN_KEYSELECT, icon));
        REQUIRE(exploreCalls == opened + 4);
        Menu(icon, MENU_OPTIONS);
        REQUIRE(optionsWindow && !aboutWindow);
        Command(optionsWindow, IDCANCEL);
        Menu(icon, MENU_ABOUT);
        REQUIRE(aboutWindow && !optionsWindow);
        Command(aboutWindow, IDOK);
        REQUIRE(menuCalls == prior + 3 && !badMenu);
    }
    STEP("SWFN-114", "PASS menu and both callback formats sent the correct drive root to the Explorer verb; no drive means no launch.");
    STEP("SWFN-19", "PARTIAL real context menu construction handles all three injected shell callbacks; physical clicks were not sent.");
    STEP("SWFN-22", "PARTIAL injected releases and double clicks open neither dialog; only expected menu commands open each one.");
    REQUIRE(SaveMask(1u << D_DRIVE));
    REQUIRE(IconMask() == (1u << (D_DRIVE + 1)));
    REQUIRE(SaveMask(0));
    REQUIRE(IconMask() == (1u << TRAY_EMPTY));
    STEP("SWFN-63", "PARTIAL Shell_NotifyIcon trace shows correct icon sets, resource and tooltip; Explorer display was not tested.");
    return TRUE;
}

static BOOL ExpectDriveTooltip(ULONGLONG capacity, ULONGLONG freeBytes, LPCWSTR expected)
{
    LONG otherReads = InterlockedCompareExchange(&queryCount[D_DRIVE], 0, 0);
    LONG driveReads = InterlockedCompareExchange(&queryCount[C_DRIVE], 0, 0);
    Supply(C_DRIVE, capacity, freeBytes);
    SetEvent(polling.timer);
    REQUIRE(WaitForCount(C_DRIVE, driveReads + 1) && WaitForCount(D_DRIVE, otherReads + 1));
    Pump();
    REQUIRE(!lstrcmpW(shellTips[C_DRIVE + 1], expected));
    return TRUE;
}

static BOOL TestDriveTooltips(void)
{
    static const struct {
        ULONGLONG bytes;
        LPCWSTR amount;
    } samples[] = {
        {999, L"999 B"}, {1000, L"1 KB"}, {1001, L"1 KB"},
        {999999, L"999 KB"}, {1000000, L"1 MB"}, {1000001, L"1 MB"},
        {999999999, L"999 MB"}, {1000000000, L"1 GB"}, {1000000001, L"1 GB"},
        {999999999999ull, L"999 GB"}, {1000000000000ull, L"1 TB"}, {1000000000001ull, L"1 TB"}
    };
    WCHAR expected[DRIVE_TOOLTIP_LENGTH];
    HICON before;
    unsigned i;

    REQUIRE(ExpectDriveTooltip(1999, 1000, L"Free 50% (1 KB)\nUsed 50% (999 B)"));
    REQUIRE(ExpectDriveTooltip(200, 199, L"Free 99% (199 B)\nUsed 1% (1 B)"));
    REQUIRE(ExpectDriveTooltip(200, 200, L"Free 100% (200 B)\nUsed 0% (0 B)"));
    for (i = 0; i < ARRAYSIZE(samples); ++i) {
        wsprintfW(expected, L"Free 50%% (%s)\nUsed 50%% (%s)", samples[i].amount, samples[i].amount);
        REQUIRE(ExpectDriveTooltip(2 * samples[i].bytes, samples[i].bytes, expected));
    }
    REQUIRE(ExpectDriveTooltip(2000, 1000, L"Free 50% (1 KB)\nUsed 50% (1 KB)"));
    before = shellImages[C_DRIVE + 1];
    REQUIRE(ExpectDriveTooltip(4000, 2000, L"Free 50% (2 KB)\nUsed 50% (2 KB)"));
    REQUIRE(shellImages[C_DRIVE + 1] == before);
    STEP("SWFN-142", "PASS exact two-line tooltip, half-up rounding, zero used space, all four unit boundaries and refresh without an icon change.");
    return TRUE;
}

static BOOL TestSlowDrive(void)
{
    Settings original = settings;
    Settings next = settings;
    LONG c = queryCount[C_DRIVE], d = queryCount[D_DRIVE];
    BOOL fallback, pending, independent, failed, holder;

    slowDriveGate = CreateEventW(NULL, TRUE, FALSE, NULL);
    REQUIRE(slowDriveGate != NULL);
    volumes[C_DRIVE].valid = FALSE;
    next.drives = (1u << C_DRIVE) | (1u << D_DRIVE);
    blockDriveRegistration = TRUE;
    ApplySettings(&next);
    fallback = IconMask() == (1u << TRAY_EMPTY) &&
        !lstrcmpW(shellTips[TRAY_EMPTY], L"Setting up drive icons...");
    blockDriveRegistration = FALSE;
    SyncTray();
    pending = !lstrcmpW(shellTips[C_DRIVE + 1], L"Reading drive space...") &&
        !(IconMask() & (1u << TRAY_EMPTY)) &&
        shellImages[C_DRIVE + 1] == GetDriveIcons(&icons, C_DRIVE, TrayIconSize(), settings.freeColor,
            settings.usedColor, settings.drawDriveLetter != 0)->pending;
    independent = WaitForCount(D_DRIVE, d + 1);
    SetEvent(polling.timer);
    independent = independent && WaitForCount(D_DRIVE, d + 2) &&
        queryCount[C_DRIVE] == c + 1;
    SetEvent(slowDriveGate);
    failed = WaitForCount(C_DRIVE, c + 1) &&
        !lstrcmpW(shellTips[C_DRIVE + 1], L"Drive space unavailable");
    CloseHandle(slowDriveGate);
    slowDriveGate = NULL;
    next.drives = 0;
    blockEmptyRegistration = TRUE;
    ApplySettings(&next);
    holder = IconMask() == (1u << (C_DRIVE + 1));
    blockEmptyRegistration = FALSE;
    SyncTray();
    holder = holder && IconMask() == (1u << TRAY_EMPTY);
    Supply(C_DRIVE, 7000, 3000);
    ApplySettings(&original);
    REQUIRE(fallback && pending && independent && failed && holder);
    puts("PASS tray fallback in both directions, pending versus failed read, and continuing polls while another drive is blocked.");
    return TRUE;
}

static BOOL TestDriveInputs(void)
{
    static const unsigned intervals[] = {1, 2, 60};
    Settings next = settings;
    ULONG index, tick;
    HICON validOther;
    HICON before;
    LONG c, d, e;
    SpaceReading reading;

    mounted |= 1u << E_DRIVE;
    Supply(E_DRIVE, 7000, 4300);
    next.drives = (1u << C_DRIVE) | (1u << D_DRIVE);
    for (index = 0; index < ARRAYSIZE(intervals); ++index) {
        next.interval = intervals[index];
        c = queryCount[C_DRIVE];
        d = queryCount[D_DRIVE];
        e = queryCount[E_DRIVE];
        InterlockedExchange(&scheduledPeriod, 0);
        ApplySettings(&next);
        REQUIRE(WaitForCount(C_DRIVE, c + 1) && WaitForCount(D_DRIVE, d + 1));
        for (tick = 0; tick < 300 && !scheduledPeriod; ++tick)
            Sleep(5);
        REQUIRE(scheduledPeriod == (LONG)next.interval * 1000 && scheduledFirst == scheduledPeriod);
        for (tick = 1; tick <= 3; ++tick) {
            REQUIRE(queryCount[C_DRIVE] == c + (LONG)tick);
            REQUIRE(queryCount[D_DRIVE] == d + (LONG)tick);
            REQUIRE(queryCount[E_DRIVE] == e);
            SetEvent(polling.timer);
            REQUIRE(WaitForCount(C_DRIVE, c + 1 + (LONG)tick) &&
                    WaitForCount(D_DRIVE, d + 1 + (LONG)tick));
        }
        REQUIRE(queryCount[C_DRIVE] == c + 4 && queryCount[D_DRIVE] == d + 4 && queryCount[E_DRIVE] == e);
    }
    Supply(C_DRIVE, 8ull << 40, 2ull << 40);
    REQUIRE(ReadDriveSpace(C_DRIVE, &reading) && reading.percent == 75);
    volumes[C_DRIVE].callerTotal = 1ull << 40;
    volumes[C_DRIVE].callerFree = 1ull << 39;
    REQUIRE(ReadDriveSpace(C_DRIVE, &reading) && reading.percent == 75);
    STEP("SWFN-59", "PASS virtual timer reports correct delay/period at 1/2/60 seconds with 3 ticks each; selected drives only; quota fixture 75% in both cases.");
    for (index = 0; index <= 14; ++index) {
        d = queryCount[D_DRIVE];
        Supply(C_DRIVE, 2800, 2800 - 200 * index);
        SetEvent(polling.timer);
        REQUIRE(WaitForCount(D_DRIVE, d + 1) && WaitForLevel(C_DRIVE, index, TRUE));
        REQUIRE(shellImages[C_DRIVE + 1] == GetDriveIcons(&icons, C_DRIVE, TrayIconSize(),
                   settings.freeColor, settings.usedColor, settings.drawDriveLetter != 0)->levels[index]);
    }
    Supply(C_DRIVE, 2800, 2400);
    SetEvent(polling.timer);
    REQUIRE(WaitForLevel(C_DRIVE, 2, TRUE));
    before = shellImages[C_DRIVE + 1];
    Supply(C_DRIVE, 2800, 600);
    SetEvent(polling.timer);
    REQUIRE(WaitForLevel(C_DRIVE, 11, TRUE) && before != shellImages[C_DRIVE + 1]);
    STEP("SWFN-68", "PASS all 15 levels reached the tray icon; the next poll changed the icon from 2 to 11 rows.");

    REQUIRE(TestDriveTooltips());
    validOther = shellImages[D_DRIVE + 1];
    for (index = 0; index < 3; ++index) {
        Supply(C_DRIVE, 7000, 7000);
        SetEvent(polling.timer);
        REQUIRE(WaitForLevel(C_DRIVE, 0, TRUE));
        switch (index) {
        case 0: volumes[C_DRIVE].valid = FALSE; break;
        case 1: Supply(C_DRIVE, 0, 0); break;
        case 2: Supply(C_DRIVE, 7, 8); break;
        }
        SetEvent(polling.timer);
        REQUIRE(WaitForLevel(C_DRIVE, 0, FALSE));
        REQUIRE(!lstrcmpW(shellTips[C_DRIVE + 1], L"Drive space unavailable"));
        REQUIRE(shellImages[C_DRIVE + 1] == GetDriveIcons(&icons, C_DRIVE, TrayIconSize(),
                    settings.freeColor, settings.usedColor, settings.drawDriveLetter != 0)->unavailable);
        REQUIRE(shellImages[D_DRIVE + 1] == validOther);
    }
    Supply(C_DRIVE, 7000, 1400);
    SetEvent(polling.timer);
    REQUIRE(WaitForLevel(C_DRIVE, 11, TRUE));
    REQUIRE(lstrcmpW(shellTips[C_DRIVE + 1], L"Drive space unavailable") != 0);
    STEP("SWFN-80", "PASS failed/zero/out-of-range reads select the unavailable glyph and tooltip, D is unaffected, next valid read restores chart and tooltip.");
    return TRUE;
}

static BOOL TestQuotaCache(void)
{
    SpaceReading reading;
    Volume original = volumes[F_DRIVE];
    useQuotaFixture = TRUE;
    Supply(F_DRIVE, 8000, 2000);
    REQUIRE(ReadDriveSpace(F_DRIVE, &reading) && quotaQueries == 1 && reading.percent == 75);
    quotaClock = 29999;
    REQUIRE(ReadDriveSpace(F_DRIVE, &reading) && quotaQueries == 1);
    quotaClock = 30000;
    REQUIRE(ReadDriveSpace(F_DRIVE, &reading) && quotaQueries == 2);
    quotaVolume = L'B';
    REQUIRE(ReadDriveSpace(F_DRIVE, &reading) && quotaQueries == 3);
    Supply(F_DRIVE, 4000, 2000);
    REQUIRE(ReadDriveSpace(F_DRIVE, &reading) && quotaQueries == 4 && reading.percent == 50);
    useQuotaFixture = FALSE;
    volumes[F_DRIVE] = original;
    STEP("SWFN-59", "PASS simulated legacy quota cache reuse, expiration, and invalidation on volume or capacity change.");
    return TRUE;
}

static BOOL DialogAt(HWND window, LONG x, LONG y)
{
    RECT rect;
    return GetWindowRect(window, &rect) && rect.left == x && rect.top == y;
}

static BOOL TestWindowPositions(void)
{
    RECT rect, about;
    POINT point;
    testWorkArea = (RECT){0, 0, 2000, 1400};
    REQUIRE(OpenOptions());
    REQUIRE(SetWindowPos(optionsWindow, NULL, 450, 380, 0, 0, SWP_NOSIZE | SWP_NOZORDER));
    Command(optionsWindow, IDCANCEL);
    Menu(TRAY_EMPTY, MENU_ABOUT);
    REQUIRE(aboutWindow && SetWindowPos(aboutWindow, NULL, 600, 500, 0, 0, SWP_NOSIZE | SWP_NOZORDER));
    Command(aboutWindow, IDOK);
    REQUIRE(ReadWindowPosition(L"Options", &point) && point.x == 450 && point.y == 380);
    REQUIRE(ReadWindowPosition(L"About", &point) && point.x == 600 && point.y == 500);
    REQUIRE(OpenOptions() && DialogAt(optionsWindow, 450, 380));
    Menu(TRAY_EMPTY, MENU_ABOUT);
    REQUIRE(DialogAt(aboutWindow, 600, 500));
    REQUIRE(GetWindowRect(optionsWindow, &rect) && GetWindowRect(aboutWindow, &about));
    testWorkArea.right = max(rect.right - rect.left, about.right - about.left) + 60;
    testWorkArea.bottom = max(rect.bottom - rect.top, about.bottom - about.top) + 60;
    SendMessageW(mainWindow, WM_DISPLAYCHANGE, 0, 0);
    REQUIRE(GetWindowRect(optionsWindow, &rect) && rect.right <= testWorkArea.right && rect.bottom <= testWorkArea.bottom);
    REQUIRE(GetWindowRect(aboutWindow, &about) && about.right <= testWorkArea.right && about.bottom <= testWorkArea.bottom);
    Command(optionsWindow, IDCANCEL);
    Command(aboutWindow, IDOK);
    REQUIRE(WriteWindowPosition(L"Options", (POINT){-4000, 9000}));
    REQUIRE(WriteWindowPosition(L"About", (POINT){9000, -4000}));
    REQUIRE(OpenOptions() && GetWindowRect(optionsWindow, &rect));
    REQUIRE(rect.left == 0 && rect.bottom == testWorkArea.bottom);
    Menu(TRAY_EMPTY, MENU_ABOUT);
    REQUIRE(GetWindowRect(aboutWindow, &about) && about.top == 0 && about.right == testWorkArea.right);
    testWorkArea.bottom = 80;
    SendMessageW(mainWindow, WM_DISPLAYCHANGE, 0, 0);
    REQUIRE(GetWindowRect(optionsWindow, &rect) && rect.top == 0);
    REQUIRE(GetWindowRect(aboutWindow, &about) && about.top == 0);
    Command(optionsWindow, IDCANCEL);
    Command(aboutWindow, IDOK);
    testWorkArea.right = 0;
    STEP("SWFN-110", "PASS independent positions, Cancel persistence, reopen, off-screen correction, and oversized windows after injected display changes.");
    return TRUE;
}

static BOOL IconHasWhite(HICON icon)
{
    ICONINFO info;
    BITMAP image;
    BITMAPINFO dib = {0};
    DWORD *pixels = NULL;
    HDC dc = NULL;
    BOOL found = FALSE;
    if (!GetIconInfo(icon, &info))
        return FALSE;
    if (GetObjectW(info.hbmColor, sizeof(image), &image) == sizeof(image)) {
        DWORD count = (DWORD)image.bmWidth * (DWORD)image.bmHeight;
        pixels = HeapAlloc(GetProcessHeap(), 0, count * sizeof(*pixels));
        dc = GetDC(NULL);
        dib.bmiHeader.biSize = sizeof(dib.bmiHeader);
        dib.bmiHeader.biWidth = image.bmWidth;
        dib.bmiHeader.biHeight = image.bmHeight;
        dib.bmiHeader.biPlanes = 1;
        dib.bmiHeader.biBitCount = 32;
        if (pixels && dc && GetDIBits(dc, info.hbmColor, 0, image.bmHeight, pixels, &dib, DIB_RGB_COLORS)) {
            DWORD i;
            for (i = 0; i < count && !found; ++i)
                found = (pixels[i] & 0xffffff) == 0xffffff;
        }
    }
    if (dc) ReleaseDC(NULL, dc);
    if (pixels) HeapFree(GetProcessHeap(), 0, pixels);
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    return found;
}

static BOOL TestNewOptions(void)
{
    WCHAR path[MAX_PATH], exe[MAX_PATH], command[MAX_PATH + 30];
    PROCESS_INFORMATION process;
    STARTUPINFOW startup = {0};
    DWORD result;
    HWND list;

    REQUIRE(OpenOptions());
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_DRIVE_LETTER), L"Draw disk drive letter over icon"));
    REQUIRE(IsDlgButtonChecked(optionsWindow, IDC_DRIVE_LETTER) == BST_CHECKED);
    Command(optionsWindow, IDCANCEL);
    REQUIRE(WaitForLevel(C_DRIVE, 11, TRUE));
    volumes[D_DRIVE].valid = FALSE;
    SetEvent(polling.timer);
    REQUIRE(WaitForLevel(D_DRIVE, 0, FALSE));
    REQUIRE(IconHasWhite(shellImages[C_DRIVE + 1]) && IconHasWhite(shellImages[D_DRIVE + 1]));
    REQUIRE(OpenOptions());
    CheckDlgButton(optionsWindow, IDC_DRIVE_LETTER, BST_UNCHECKED);
    Command(optionsWindow, IDOK);
    REQUIRE(!optionsWindow && !IconHasWhite(shellImages[C_DRIVE + 1]) &&
            !IconHasWhite(shellImages[D_DRIVE + 1]));
    REQUIRE(OpenOptions());
    CheckDlgButton(optionsWindow, IDC_DRIVE_LETTER, BST_CHECKED);
    Command(optionsWindow, IDOK);
    REQUIRE(!optionsWindow && IconHasWhite(shellImages[C_DRIVE + 1]) &&
            IconHasWhite(shellImages[D_DRIVE + 1]));
    STEP("SWFN-99", "PASS default and label; checked, clear, and checked again on valid and unavailable icons.");

    Supply(D_DRIVE, 7000, 3000);
    REQUIRE(OpenOptions());
    list = GetDlgItem(optionsWindow, IDC_DRIVE_LIST);
    REQUIRE(ListView_GetItemCount(list) == 3);
    ListView_SetCheckState(list, 0, TRUE);
    ListView_SetCheckState(list, 1, FALSE);
    ListView_SetCheckState(list, 2, TRUE);
    pickerColor = RGB(18, 52, 86);
    Command(optionsWindow, IDC_FREE_COLOR);
    pickerColor = RGB(171, 205, 239);
    Command(optionsWindow, IDC_USED_COLOR);
    SetDlgItemInt(optionsWindow, IDC_INTERVAL, 30, FALSE);
    CheckDlgButton(optionsWindow, IDC_AUTOSTART, BST_UNCHECKED);
    CheckDlgButton(optionsWindow, IDC_DRIVE_LETTER, BST_UNCHECKED);
    {
        HANDLE locked;
        DWORD previousInterval = settings.interval;
        REQUIRE(SettingsPath(path));
        locked = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        REQUIRE(locked != INVALID_HANDLE_VALUE);
        Command(optionsWindow, IDOK);
        CloseHandle(locked);
        REQUIRE(optionsWindow && settings.interval == previousInterval &&
                !lstrcmpW(lastAlert, L"Could not save settings. Check that the application folder is writable."));
    }
    Command(optionsWindow, IDOK);
    REQUIRE(!optionsWindow && SettingsPath(path));
    { WCHAR letters[16]; GetPrivateProfileStringW(L"Options", L"Drives", L"missing", letters, ARRAYSIZE(letters), path); REQUIRE(!lstrcmpW(letters, L"C,E")); }
    {
        WCHAR color[16];
        GetPrivateProfileStringW(L"Options", L"FreeColor", L"", color, ARRAYSIZE(color), path);
        REQUIRE(!lstrcmpW(color, L"#123456"));
        GetPrivateProfileStringW(L"Options", L"UsedColor", L"", color, ARRAYSIZE(color), path);
        REQUIRE(!lstrcmpW(color, L"#ABCDEF"));
    }
    REQUIRE(GetPrivateProfileIntW(L"Options", L"PollingInterval", -1, path) == 30);
    REQUIRE(GetPrivateProfileIntW(L"Options", L"AutomaticStart", -1, path) == 0);
    REQUIRE(GetPrivateProfileIntW(L"Options", L"DrawDriveLetter", -1, path) == 0);
    REQUIRE(WriteWindowPosition(L"Options", (POINT){80, 90}));
    REQUIRE(WriteWindowPosition(L"About", (POINT){150, 160}));
    Menu(C_DRIVE + 1, MENU_EXIT);
    REQUIRE(!IsWindow(mainWindow));
    REQUIRE(GetModuleFileNameW(NULL, exe, ARRAYSIZE(exe)));
    wsprintfW(command, L"\"%s\" --restore-options", exe);
    startup.cb = sizeof(startup);
    REQUIRE(CreateProcessW(exe, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process));
    result = WaitForSingleObject(process.hProcess, 10000);
    if (result == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &result);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    REQUIRE(result == 0);
    STEP("SWFN-110", "PASS new process independently restored both saved dialog coordinates.");
    REQUIRE(WritePrivateProfileStringW(L"Options", L"Drives", L"20", path));
    REQUIRE(WritePrivateProfileStringW(L"Options", L"UsedColor", NULL, path));
    REQUIRE(WritePrivateProfileStringW(L"Options", L"AllocatedColor", L"1193046", path));
    {
        Settings previous, cleared;
        LoadSettings(&previous);
        REQUIRE(previous.drives == 20);
        REQUIRE(previous.usedColor == 1193046);
        REQUIRE(WritePrivateProfileStringW(L"Options", L"Drives", L"c, E", path));
        LoadSettings(&previous);
        REQUIRE(previous.drives == 20);
        cleared = previous;
        cleared.drives = 0;
        REQUIRE(SaveSettings(&cleared, &previous));
        {
            WCHAR color[16];
            GetPrivateProfileStringW(L"Options", L"UsedColor", L"", color, ARRAYSIZE(color), path);
            REQUIRE(!lstrcmpW(color, L"#563412"));
            GetPrivateProfileStringW(L"Options", L"AllocatedColor", L"missing", color, ARRAYSIZE(color), path);
            REQUIRE(!lstrcmpW(color, L"missing"));
        }
        {
            WCHAR letters[16];
            GetPrivateProfileStringW(L"Options", L"Drives", L"missing", letters, ARRAYSIZE(letters), path);
            REQUIRE(!letters[0]);
        }
    }
    STEP("SWFN-54", "PASS all six settings in the side-by-side INI; a new process reopened Options and verified every value.");
    return TRUE;
}

static BOOL WaitForListing(void)
{
    unsigned attempt;
    for (attempt = 0; attempt < 300; ++attempt) {
        Pump();
        PollScan();
        if (!scan && visible && visible->listed)
            return TRUE;
        Sleep(5);
    }
    {
        char report[MAX_PATH + 100];
        wsprintfA(report, "Scan state: active=%d, listed=%d, entries=%u, path=%ls",
                  scan != NULL, visible && visible->listed,
                  visible ? (UINT)visible->count : 0, currentPath);
        puts(report);
    }
    return FALSE;
}

static BOOL SetFixtureSize(LPCWSTR file, DWORD bytes)
{
    HANDLE handle = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    BOOL ok;
    if (handle == INVALID_HANDLE_VALUE)
        return FALSE;
    ok = SetFilePointer(handle, (LONG)bytes, NULL, FILE_BEGIN) == bytes && SetEndOfFile(handle);
    CloseHandle(handle);
    return ok;
}

static void NotifySizeRow(UINT code, int row)
{
    NMITEMACTIVATE event = {0};
    RECT bounds;
    event.hdr.hwndFrom = entryList;
    event.hdr.code = code;
    event.iItem = row;
    ListView_EnsureVisible(entryList, row, FALSE);
    if (ListView_GetItemRect(entryList, row, &bounds, LVIR_BOUNDS)) {
        event.ptAction.x = ListView_GetColumnWidth(entryList, 0) + 2;
        event.ptAction.y = (bounds.top + bounds.bottom) / 2;
    }
    SendMessageW(explorerWindow, WM_NOTIFY, 0, (LPARAM)&event);
}

static void ClickSizeColumn(int column)
{
    NMLISTVIEW event = {0};
    event.hdr.hwndFrom = entryList;
    event.hdr.code = LVN_COLUMNCLICK;
    event.iSubItem = column;
    SendMessageW(explorerWindow, WM_NOTIFY, 0, (LPARAM)&event);
}

static BOOL InspectSizeExplorer(LPCWSTR root, LPCWSTR folder, LPCWSTR nestedFile)
{
    WCHAR cell[64];
    unsigned menuBefore = menuCalls;
    Menu(TRAY_EMPTY, MENU_SIZE);
    REQUIRE(menuCalls == menuBefore + 1 && !explorerWindow);
    ShowSizeExplorer(mainWindow, root);
    REQUIRE(explorerWindow);
    REQUIRE(HasAppStyle(explorerWindow, entryList));
    REQUIRE(ListView_GetExtendedListViewStyle(entryList) & LVS_EX_GRIDLINES);
    STEP("SWFN-135", "PASS all three windows share the resource icons and use the Windows message font.");
    REQUIRE(WaitForListing());
    REQUIRE(visible->count == 3);
    ListView_GetItemText(entryList, 3, 1, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"0 B (incomplete)"));
    REQUIRE(!(GetWindowLongPtrW(entryList, GWL_STYLE) & WS_HSCROLL));
    REQUIRE(SetWindowPos(explorerWindow, NULL, 0, 0, 280, 115,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE));
    REQUIRE(GetWindowLongPtrW(entryList, GWL_STYLE) & WS_VSCROLL);
    REQUIRE(!(GetWindowLongPtrW(entryList, GWL_STYLE) & WS_HSCROLL));
    ClickSizeColumn(0);
    ListView_GetItemText(entryList, 0, 0, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"..."));
    ListView_GetItemText(entryList, 1, 0, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"root.bin"));
    ClickSizeColumn(1);
    ListView_GetItemText(entryList, 1, 1, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"2 KB"));
    ClickSizeColumn(1);
    ListView_GetItemText(entryList, 1, 1, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"500 B"));
    ListView_GetItemText(entryList, 3, 0, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"AAA unreadable"));
    ClickSizeColumn(0);
    ListView_GetItemText(entryList, 1, 0, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"Folder"));
    ListView_GetItemText(entryList, 1, 1, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"2 KB"));
    ListView_GetItemText(entryList, 2, 1, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"500 B"));
    {
        unsigned countBefore = exploreCalls;
        menuChoice = ROW_EXPLORE;
        NotifySizeRow(NM_RCLICK, 2);
        REQUIRE(rowMenuLabels && (rowMenuState & MF_GRAYED) && exploreCalls == countBefore);
        NotifySizeRow(NM_RCLICK, 1);
        REQUIRE(rowMenuLabels && !(rowMenuState & MF_GRAYED) &&
                exploreCalls == countBefore + 1 && !lstrcmpW(exploredDrive, folder));
        menuChoice = ROW_OPEN;
        NotifySizeRow(NM_RCLICK, 1);
        REQUIRE(WaitForListing() && !lstrcmpW(currentPath, folder));
        NotifySizeRow(NM_DBLCLK, 0);
        REQUIRE(!lstrcmpW(currentPath, root) && WaitForListing());
    }
    NotifySizeRow(NM_CLICK, 1);
    REQUIRE(!lstrcmpW(currentPath, root));
    NotifySizeRow(NM_DBLCLK, 1);
    REQUIRE(WaitForListing() && !lstrcmpW(currentPath, folder));
    ListView_GetItemText(entryList, 0, 0, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"..."));
    NotifySizeRow(NM_CLICK, 0);
    REQUIRE(!lstrcmpW(currentPath, folder));
    NotifySizeRow(NM_DBLCLK, 0);
    REQUIRE(!lstrcmpW(currentPath, root) && WaitForListing());
    REQUIRE(SetFixtureSize(nestedFile, 4800));
    NotifySizeRow(NM_DBLCLK, 1);
    REQUIRE(visible && !visible->preview);
    ListView_GetItemText(entryList, 1, 1, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"2 KB"));
    REQUIRE(WaitForListing());
    ListView_GetItemText(entryList, 1, 1, cell, ARRAYSIZE(cell));
    REQUIRE(!lstrcmpW(cell, L"4 KB"));
    return TRUE;
}

static BOOL TestSizeExplorer(void)
{
    WCHAR temp[MAX_PATH], root[MAX_PATH], folder[MAX_PATH], rootFile[MAX_PATH], nestedFile[MAX_PATH];
    WCHAR deniedFolder[MAX_PATH];
    BOOL result = FALSE;
    REQUIRE(GetTempPathW(ARRAYSIZE(temp), temp) && GetTempFileNameW(temp, L"TDS", 0, root));
    if (!DeleteFileW(root) || !CreateDirectoryW(root, NULL))
        return FALSE;
    if (!JoinPath(folder, root, L"Folder") || !JoinPath(rootFile, root, L"root.bin") ||
        !JoinPath(nestedFile, folder, L"nested.bin") ||
        !JoinPath(deniedFolder, root, L"AAA unreadable") ||
        !JoinPath(deniedSearch, deniedFolder, L"*")) {
        RemoveDirectoryW(root);
        return FALSE;
    }
    if (CreateDirectoryW(folder, NULL) && CreateDirectoryW(deniedFolder, NULL) &&
        SetFixtureSize(rootFile, 500) && SetFixtureSize(nestedFile, 2500))
        result = InspectSizeExplorer(root, folder, nestedFile);
    if (explorerWindow)
        DestroyWindow(explorerWindow);
    DeleteFileW(nestedFile);
    DeleteFileW(rootFile);
    RemoveDirectoryW(folder);
    RemoveDirectoryW(deniedFolder);
    RemoveDirectoryW(root);
    REQUIRE(result);
    STEP("SWFN-131", "PASS native list and filesystem fixture: sizes, incomplete indication and ordering, folder commands, parent navigation, and cached refresh.");
    return TRUE;
}

static BOOL RunCases(void)
{
    WNDCLASSW wnd = {0};
    INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_LINK_CLASS};
    LPCWSTR className = L"TrayDriveSize.InstrumentedTests";
    DWORD deletesBefore;

    instance = GetModuleHandleW(NULL);
    wnd.hInstance = instance;
    wnd.lpfnWndProc = MainProc;
    wnd.lpszClassName = className;
    REQUIRE(InitCommonControlsEx(&controls) && RegisterClassW(&wnd));
    InitializeCriticalSection(&polling.lock);
    mainWindow = CreateWindowExW(WS_EX_TOOLWINDOW, className, L"Tray Drive Size test",
                                WS_POPUP, 0, 0, 0, 0, NULL, NULL, instance, NULL);
    REQUIRE(mainWindow && StartPolling());
    LoadSettings(&settings);
    REQUIRE(UpdateAutomaticStart(settings.automaticStart != 0));
    mounted = (1u << C_DRIVE) | (1u << D_DRIVE) | (1u << F_DRIVE);
    Supply(C_DRIVE, 7000, 6000);
    Supply(D_DRIVE, 7000, 3000);
    Supply(E_DRIVE, 7000, 2300);
    SetPolling();
    SyncTray();
    REQUIRE(TestUi());
    REQUIRE(TestSizeExplorer());
    REQUIRE(TestWindowPositions());
    REQUIRE(TestSlowDrive());
    REQUIRE(TestDriveInputs());
    REQUIRE(TestQuotaCache());
    REQUIRE(!IsWindowVisible(mainWindow));
    STEP("SWFN-17", "PARTIAL hidden host and dialog-close behavior passed; separate release-process restart is covered independently only by the startup check.");
    deletesBefore = deleteCalls;
    Menu(C_DRIVE + 1, MENU_EXIT);
    REQUIRE(!IsWindow(mainWindow) && !IconMask() && deleteCalls == deletesBefore + 2 && !badMenu);
    stopping = FALSE;
    mainWindow = CreateWindowExW(WS_EX_TOOLWINDOW, className, L"Tray Drive Size test",
                                WS_POPUP, 0, 0, 0, 0, NULL, NULL, instance, NULL);
    REQUIRE(mainWindow);
    settings.drives = 0;
    SyncTray();
    REQUIRE(IconMask() == (1u << TRAY_EMPTY));
    deletesBefore = deleteCalls;
    Menu(TRAY_EMPTY, MENU_EXIT);
    REQUIRE(!IsWindow(mainWindow) && !IconMask() && deleteCalls == deletesBefore + 1 && !badMenu);
    STEP("SWFN-25", "PARTIAL selected-drive and no-selection Exit removed all icons before window destruction at the Shell_NotifyIcon boundary.");
    stopping = FALSE;
    mainWindow = CreateWindowExW(WS_EX_TOOLWINDOW, className, L"Tray Drive Size test",
                                WS_POPUP, 0, 0, 0, 0, NULL, NULL, instance, NULL);
    Supply(D_DRIVE, 7000, 3000);
    REQUIRE(mainWindow && SaveMask((1u << C_DRIVE) | (1u << D_DRIVE)));
    Supply(C_DRIVE, 7000, 1400);
    SetPolling();
    return TestNewOptions();
}

static BOOL CheckRestoredOptions(void)
{
    WNDCLASSW wnd = {0};
    INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_LINK_CLASS};
    HWND list;
    instance = GetModuleHandleW(NULL);
    wnd.hInstance = instance;
    wnd.lpfnWndProc = MainProc;
    wnd.lpszClassName = L"TrayDriveSize.RestartCheck";
    REQUIRE(InitCommonControlsEx(&controls) && RegisterClassW(&wnd));
    mainWindow = CreateWindowExW(0, wnd.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, instance, NULL);
    REQUIRE(mainWindow);
    mounted = (1u << C_DRIVE) | (1u << D_DRIVE) | (1u << E_DRIVE);
    Supply(C_DRIVE, 7000, 3000);
    Supply(D_DRIVE, 7000, 3000);
    Supply(E_DRIVE, 7000, 3000);
    LoadSettings(&settings);
    testWorkArea = (RECT){0, 0, 2000, 1400};
    REQUIRE(OpenOptions());
    REQUIRE(DialogAt(optionsWindow, 80, 90));
    Menu(C_DRIVE + 1, MENU_ABOUT);
    REQUIRE(DialogAt(aboutWindow, 150, 160));
    Command(aboutWindow, IDOK);
    list = GetDlgItem(optionsWindow, IDC_DRIVE_LIST);
    REQUIRE(ListView_GetItemCount(list) == 3 && ListView_GetCheckState(list, 0) &&
            !ListView_GetCheckState(list, 1) && ListView_GetCheckState(list, 2));
    REQUIRE(TextEquals(GetDlgItem(optionsWindow, IDC_FREE_COLOR), L"#123456") &&
            TextEquals(GetDlgItem(optionsWindow, IDC_USED_COLOR), L"#ABCDEF") &&
            TextEquals(GetDlgItem(optionsWindow, IDC_INTERVAL), L"30"));
    REQUIRE(IsDlgButtonChecked(optionsWindow, IDC_AUTOSTART) == BST_UNCHECKED &&
            IsDlgButtonChecked(optionsWindow, IDC_DRIVE_LETTER) == BST_UNCHECKED);
    DestroyWindow(mainWindow);
    return TRUE;
}

int main(int argc, char **argv)
{
    WCHAR keyName[80];
    WCHAR ini[MAX_PATH];
    HKEY key;
    HDESK desktop;
    HDESK original = GetThreadDesktop(GetCurrentThreadId());
    DWORD disposition;
    BOOL passed;

    (void)argv;
    if (argc == 2)
        return CheckRestoredOptions() ? 0 : 1;
    if (!SettingsPath(ini) || GetFileAttributesW(ini) != INVALID_FILE_ATTRIBUTES)
        return 2;
    wsprintfW(keyName, L"Software\\TrayDriveSize-E2E-%u", GetCurrentProcessId());
    if (RegCreateKeyExW(HKEY_CURRENT_USER, keyName, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &key,
                        &disposition) != ERROR_SUCCESS || disposition != REG_CREATED_NEW_KEY)
        return 2;
    desktop = CreateDesktopW(keyName + 9, NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!desktop || !SetThreadDesktop(desktop) || RegOverridePredefKey(HKEY_CURRENT_USER, key) != ERROR_SUCCESS) {
        if (desktop) {
            SetThreadDesktop(original);
            CloseDesktop(desktop);
        }
        RegCloseKey(key);
        RegDeleteTreeW(HKEY_CURRENT_USER, keyName);
        return 2;
    }
    passed = RunCases();
    if (mainWindow && IsWindow(mainWindow))
        ExitApplication();
    StopPolling();
    DeleteCriticalSection(&polling.lock);
    FreeDriveIcons(&icons);
    if (emptyIcon)
        DestroyIcon(emptyIcon);
    RegOverridePredefKey(HKEY_CURRENT_USER, NULL);
    RegCloseKey(key);
    if (RegDeleteTreeW(HKEY_CURRENT_USER, keyName) != ERROR_SUCCESS)
        passed = FALSE;
    if (GetFileAttributesW(ini) != INVALID_FILE_ATTRIBUTES && !DeleteFileW(ini))
        passed = FALSE;
    return passed ? 0 : 1;
}

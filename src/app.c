#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include "build_commit.h"
#include "drive.h"
#include "icons.h"
#include "resource.h"
#include "settings.h"
#include "size_explorer.h"
#include "window_style.h"
#include "version.h"

enum {
    WM_TRAY = WM_APP + 1, WM_READING, WM_DISCOVERY,
    TRAY_EMPTY = DRIVE_COUNT + 1, MENU_OPTIONS = 1, MENU_ABOUT, MENU_EXIT, MENU_EXPLORE, MENU_SIZE,
    RETRY_TIMER = 1, RETRY_DELAY_MS = 1000
};

typedef struct {
    SpaceReading space;
    BOOL valid;
    BOOL completed;
    DWORD generation;
} DriveReading;

typedef struct {
    HANDLE ready;
    HANDLE thread;
    BOOL busy;
    DWORD generation;
} DriveWorker;

typedef struct {
    HANDLE workChanged;
    HANDLE stop;
    HANDLE timer;
    HANDLE thread;
    CRITICAL_SECTION lock;
    DWORD drives;
    DWORD interval;
    DWORD generation;
    DriveReading latest[DRIVE_COUNT];
    DriveWorker workers[DRIVE_COUNT];
} Polling;

typedef struct {
    Settings draft;
    DWORD listed;
    COLORREF customColors[16];
} Options;

static HINSTANCE instance;
static HWND mainWindow;
static HWND optionsWindow;
static HWND aboutWindow;
static UINT taskbarCreated;
static Settings settings;
static Polling polling;
static Options options;
static IconCache icons;
static DriveReading readings[DRIVE_COUNT];
static BOOL added[TRAY_EMPTY + 1];
static BOOL version4[TRAY_EMPTY + 1];
static HICON emptyIcon;
static SIZE emptySize;
static DWORD discoverySequence;
static BOOL stopping;
static UINT lastKeySelectIcon;
static DWORD lastKeySelectTime;

/* Tray icon IDs: drive icons use 1 through DRIVE_COUNT, the no-selection icon TRAY_EMPTY. */
static UINT DriveIconId(unsigned drive)
{
    return drive + 1;
}

static void ScheduleTrayRetry(void)
{
    SetTimer(mainWindow, RETRY_TIMER, RETRY_DELAY_MS, NULL);
}

static void KeepDialogVisible(HWND window, const WCHAR *name)
{
    RECT rect;
    POINT position;
    MONITORINFO monitor = {sizeof(monitor)};
    LONG width, height;

    if (!window || !GetWindowRect(window, &rect))
        return;
    position.x = rect.left;
    position.y = rect.top;
    if (name)
        ReadWindowPosition(name, &position);
    if (!GetMonitorInfoW(MonitorFromPoint(position, MONITOR_DEFAULTTONEAREST), &monitor))
        return;
    width = rect.right - rect.left;
    height = rect.bottom - rect.top;
    position.x = max(monitor.rcWork.left, min(position.x, monitor.rcWork.right - width));
    position.y = max(monitor.rcWork.top, min(position.y, monitor.rcWork.bottom - height));
    if (position.x != rect.left || position.y != rect.top)
        SetWindowPos(window, NULL, position.x, position.y, 0, 0,
                     SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
}

static void SaveDialogPosition(HWND window, const WCHAR *name)
{
    RECT rect;
    if (GetWindowRect(window, &rect)) {
        POINT point = {rect.left, rect.top};
        WriteWindowPosition(name, point);
    }
}

static DWORD WINAPI PollDrive(void *argument)
{
    unsigned drive = (unsigned)(UINT_PTR)argument;
    DriveWorker *worker = &polling.workers[drive];
    HANDLE events[] = {polling.stop, worker->ready};
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);

    while (WaitForMultipleObjects(ARRAYSIZE(events), events, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        DriveReading reading = {0};
        reading.generation = worker->generation;
        reading.valid = ReadDriveSpace(drive, &reading.space);
        reading.completed = TRUE;
        EnterCriticalSection(&polling.lock);
        polling.latest[drive] = reading;
        PostMessageW(mainWindow, WM_READING, drive, 0);
        worker->busy = FALSE;
        LeaveCriticalSection(&polling.lock);
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    return 0;
}

static void PollPass(DWORD drives, DWORD generation)
{
    unsigned drive;
    EnterCriticalSection(&polling.lock);
    for (drive = 0; drive < DRIVE_COUNT; ++drive) {
        DriveWorker *worker = &polling.workers[drive];
        if (!(drives & DriveBit(drive)) || worker->busy)
            continue;
        if (!worker->ready)
            worker->ready = CreateEventW(NULL, FALSE, FALSE, NULL);
        if (worker->ready && !worker->thread)
            worker->thread = CreateThread(NULL, 0, PollDrive, (void *)(UINT_PTR)drive, 0, NULL);
        if (worker->thread) {
            worker->generation = generation;
            worker->busy = TRUE;
            SetEvent(worker->ready);
        }
    }
    LeaveCriticalSection(&polling.lock);
}

static DWORD WINAPI PollingThread(void *unused)
{
    HANDLE events[] = {polling.stop, polling.workChanged, polling.timer};
    DWORD drives = 0;
    DWORD generation = 0;
    (void)unused;

    for (;;) {
        DWORD event = WaitForMultipleObjects(ARRAYSIZE(events), events, FALSE, INFINITE);
        if (event == WAIT_OBJECT_0 + 1) {
            DWORD interval;
            LARGE_INTEGER due;

            CancelWaitableTimer(polling.timer);
            EnterCriticalSection(&polling.lock);
            drives = polling.drives;
            interval = polling.interval;
            generation = polling.generation;
            LeaveCriticalSection(&polling.lock);
            if (drives) {
                PollPass(drives, generation);
                due.QuadPart = -(LONGLONG)interval * 10000000;
                SetWaitableTimer(polling.timer, &due, (LONG)interval * 1000, NULL, NULL, FALSE);
            }
        } else if (event == WAIT_OBJECT_0 + 2) {
            PollPass(drives, generation);
        } else {
            break;
        }
    }
    return 0;
}

static BOOL StartPolling(void)
{
    polling.stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    polling.workChanged = CreateEventW(NULL, FALSE, FALSE, NULL);
    polling.timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    if (polling.stop && polling.workChanged && polling.timer)
        polling.thread = CreateThread(NULL, 0, PollingThread, NULL, 0, NULL);
    return polling.thread != NULL;
}

static void SetPolling(void)
{
    EnterCriticalSection(&polling.lock);
    polling.drives = settings.drives;
    polling.interval = settings.interval;
    ++polling.generation;
    LeaveCriticalSection(&polling.lock);
    SetEvent(polling.workChanged);
}

static BOOL StopPolling(void)
{
    HANDLE threads[DRIVE_COUNT];
    DWORD count = 0;
    unsigned drive;

    if (polling.thread) {
        SetEvent(polling.stop);
        CancelSynchronousIo(polling.thread);
        if (WaitForSingleObject(polling.thread, 1000) != WAIT_OBJECT_0)
            return FALSE;
        CloseHandle(polling.thread);
    }
    for (drive = 0; drive < DRIVE_COUNT; ++drive) {
        HANDLE thread = polling.workers[drive].thread;
        if (thread) {
            CancelSynchronousIo(thread);
            threads[count++] = thread;
        }
    }
    if (count && WaitForMultipleObjects(count, threads, TRUE, 1000) != WAIT_OBJECT_0)
        return FALSE;
    for (drive = 0; drive < DRIVE_COUNT; ++drive) {
        if (polling.workers[drive].thread)
            CloseHandle(polling.workers[drive].thread);
        if (polling.workers[drive].ready)
            CloseHandle(polling.workers[drive].ready);
    }
    if (polling.timer)
        CloseHandle(polling.timer);
    if (polling.workChanged)
        CloseHandle(polling.workChanged);
    if (polling.stop)
        CloseHandle(polling.stop);
    return TRUE;
}

static NOTIFYICONDATAW TrayData(UINT id)
{
    NOTIFYICONDATAW data = {0};
    data.cbSize = sizeof(data);
    data.hWnd = mainWindow;
    data.uID = id;
    return data;
}

static BOOL PutTrayIcon(UINT id, HICON icon, const WCHAR *tooltip)
{
    NOTIFYICONDATAW data = TrayData(id);
    BOOL registered = added[id];
    BOOL created = FALSE;
    BOOL success;

    if (!icon)
        return FALSE;
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = WM_TRAY;
    data.hIcon = icon;
    lstrcpynW(data.szTip, tooltip, ARRAYSIZE(data.szTip));
    if (registered) {
        success = Shell_NotifyIconW(NIM_MODIFY, &data);
        if (!success)
            success = created = Shell_NotifyIconW(NIM_ADD, &data);
    } else {
        success = created = Shell_NotifyIconW(NIM_ADD, &data);
        if (!success)
            success = Shell_NotifyIconW(NIM_MODIFY, &data);
    }
    if (success && (created || !version4[id])) {
        data.uVersion = NOTIFYICON_VERSION_4;
        version4[id] = Shell_NotifyIconW(NIM_SETVERSION, &data);
    }
    added[id] = registered || success;
    return success;
}

static void RemoveTrayIcon(UINT id)
{
    if (added[id]) {
        NOTIFYICONDATAW data = TrayData(id);
        Shell_NotifyIconW(NIM_DELETE, &data);
        added[id] = FALSE;
        version4[id] = FALSE;
    }
}

static BOOL UpdateDriveIcon(unsigned drive, SIZE size)
{
    WCHAR tooltip[DRIVE_TOOLTIP_LENGTH];
    IconSet *set = GetDriveIcons(&icons, drive, size, settings.freeColor, settings.usedColor,
                                 settings.drawDriveLetter != 0);
    DriveReading *reading = &readings[drive];

    if (!set)
        return FALSE;
    if (!reading->completed)
        return PutTrayIcon(DriveIconId(drive), set->pending, L"Reading drive space...");
    if (!reading->valid)
        return PutTrayIcon(DriveIconId(drive), set->unavailable, L"Drive space unavailable");
    FormatDriveTooltip(tooltip, &reading->space);
    return PutTrayIcon(DriveIconId(drive), set->levels[reading->space.level], tooltip);
}

static BOOL UpdateEmptyIcon(SIZE size)
{
    HICON previous = NULL;
    BOOL success;
    if (!emptyIcon || size.cx != emptySize.cx || size.cy != emptySize.cy) {
        HICON replacement = LoadImageW(instance, MAKEINTRESOURCEW(IDI_DRIVE), IMAGE_ICON,
                                      size.cx, size.cy, LR_DEFAULTCOLOR);
        if (!replacement)
            return FALSE;
        previous = emptyIcon;
        emptyIcon = replacement;
        emptySize = size;
    }
    success = PutTrayIcon(TRAY_EMPTY, emptyIcon,
                         settings.drives ? L"Setting up drive icons..." : L"No drives selected");
    if (previous)
        DestroyIcon(previous);
    return success;
}

static void SyncTray(void)
{
    SIZE size = TrayIconSize();
    unsigned drive;
    BOOL success = TRUE;
    BOOL haveMenuIcon = FALSE;

    for (drive = 0; drive < DRIVE_COUNT; ++drive) {
        if (settings.drives & DriveBit(drive)) {
            if (!UpdateDriveIcon(drive, size))
                success = FALSE;
            if (added[DriveIconId(drive)])
                haveMenuIcon = TRUE;
        }
    }
    if (haveMenuIcon) {
        RemoveTrayIcon(TRAY_EMPTY);
    } else if (UpdateEmptyIcon(size)) {
        haveMenuIcon = TRUE;
    } else {
        success = FALSE;
    }
    /* Remove unselected drive icons, but keep one as the menu until another icon registers. */
    for (drive = 0; drive < DRIVE_COUNT; ++drive) {
        if (settings.drives & DriveBit(drive))
            continue;
        if (!haveMenuIcon && added[DriveIconId(drive)])
            haveMenuIcon = TRUE;
        else
            RemoveTrayIcon(DriveIconId(drive));
    }
    if (success)
        KillTimer(mainWindow, RETRY_TIMER);
    else
        ScheduleTrayRetry();
}

static void UpdateReading(unsigned drive)
{
    DriveReading reading;
    BOOL displayChanged;
    if (drive >= DRIVE_COUNT || !(settings.drives & DriveBit(drive)))
        return;
    EnterCriticalSection(&polling.lock);
    reading = polling.latest[drive];
    LeaveCriticalSection(&polling.lock);
    /* Only this thread changes the generation, so it can be read without the lock. */
    if (reading.generation != polling.generation)
        return;
    displayChanged = reading.completed != readings[drive].completed ||
        reading.valid != readings[drive].valid ||
        (reading.valid && reading.space.level != readings[drive].space.level);
    if (!displayChanged && reading.valid) {
        WCHAR before[DRIVE_TOOLTIP_LENGTH], after[DRIVE_TOOLTIP_LENGTH];
        FormatDriveTooltip(before, &readings[drive].space);
        FormatDriveTooltip(after, &reading.space);
        displayChanged = lstrcmpW(before, after) != 0;
    }
    readings[drive] = reading;
    if (displayChanged || !added[DriveIconId(drive)]) {
        if (UpdateDriveIcon(drive, TrayIconSize()))
            RemoveTrayIcon(TRAY_EMPTY);
        else
            ScheduleTrayRetry();
    }
}

static void ApplySettings(const Settings *changed)
{
    DWORD changedDrives = settings.drives ^ changed->drives;
    BOOL scheduleChanged = changedDrives || settings.interval != changed->interval;
    unsigned drive;
    for (drive = 0; drive < DRIVE_COUNT; ++drive)
        if (changedDrives & DriveBit(drive))
            ZeroMemory(&readings[drive], sizeof(readings[drive]));
    settings = *changed;
    if (scheduleChanged)
        SetPolling();
    SyncTray();
}

static void UpdateColorControl(HWND dialog, int control, COLORREF color)
{
    WCHAR text[8];
    FormatOptionColor(text, color);
    SetDlgItemTextW(dialog, control, text);
    InvalidateRect(GetDlgItem(dialog, control), NULL, TRUE);
}

static void DrawColorControl(DRAWITEMSTRUCT *item)
{
    RECT border = item->rcItem;
    RECT swatch;
    RECT text;
    COLORREF color = item->CtlID == IDC_FREE_COLOR ? options.draft.freeColor : options.draft.usedColor;
    HBRUSH fill = CreateSolidBrush(color);
    WCHAR hex[8];

    DrawFrameControl(item->hDC, &border, DFC_BUTTON,
                     DFCS_BUTTONPUSH | ((item->itemState & ODS_SELECTED) ? DFCS_PUSHED : 0));
    InflateRect(&border, -4, -4);
    swatch = border;
    swatch.right = swatch.left + (border.bottom - border.top) * 2;
    if (fill) {
        FillRect(item->hDC, &swatch, fill);
        DeleteObject(fill);
    }
    FrameRect(item->hDC, &swatch, GetSysColorBrush(COLOR_WINDOWTEXT));
    text = border;
    text.left = swatch.right + 6;
    FormatOptionColor(hex, color);
    SetTextColor(item->hDC, GetSysColor(COLOR_BTNTEXT));
    SetBkMode(item->hDC, TRANSPARENT);
    {
        HFONT font = (HFONT)SendMessageW(item->hwndItem, WM_GETFONT, 0, 0);
        HGDIOBJ previous = font ? SelectObject(item->hDC, font) : NULL;
        DrawTextW(item->hDC, hex, -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (previous && previous != HGDI_ERROR)
            SelectObject(item->hDC, previous);
    }
    if (item->itemState & ODS_FOCUS)
        DrawFocusRect(item->hDC, &border);
}

static void ChooseSettingColor(HWND dialog, int control)
{
    COLORREF *value = control == IDC_FREE_COLOR ? &options.draft.freeColor : &options.draft.usedColor;
    CHOOSECOLORW chooser = {0};
    chooser.lStructSize = sizeof(chooser);
    chooser.hwndOwner = dialog;
    chooser.rgbResult = *value;
    chooser.lpCustColors = options.customColors;
    chooser.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColorW(&chooser)) {
        *value = chooser.rgbResult;
        UpdateColorControl(dialog, control, *value);
    }
}

static DWORD WINAPI DiscoveryThread(void *request)
{
    HRESULT com = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    DWORD drives = DiscoverDrives();
    if (SUCCEEDED(com))
        CoUninitialize();
    PostMessageW(mainWindow, WM_DISCOVERY, (WPARAM)request, (LPARAM)drives);
    return 0;
}

static void PopulateDriveList(HWND dialog, DWORD drives)
{
    HWND list = GetDlgItem(dialog, IDC_DRIVE_LIST);
    unsigned drive;

    options.listed = drives;
    ListView_DeleteAllItems(list);
    for (drive = 0; drive < DRIVE_COUNT; ++drive) {
        if (drives & DriveBit(drive)) {
            WCHAR label[] = { (WCHAR)(L'A' + drive), L':', L'\0' };
            LVITEMW item = {0};
            int index;
            item.mask = LVIF_TEXT | LVIF_PARAM;
            item.iItem = ListView_GetItemCount(list);
            item.pszText = label;
            item.lParam = drive;
            index = ListView_InsertItem(list, &item);
            if (index >= 0)
                ListView_SetCheckState(list, index, (options.draft.drives & DriveBit(drive)) != 0);
        }
    }
}

static BOOL SaveOptions(HWND dialog)
{
    WCHAR input[32];
    HWND list = GetDlgItem(dialog, IDC_DRIVE_LIST);
    int index;

    GetDlgItemTextW(dialog, IDC_INTERVAL, input, ARRAYSIZE(input));
    if (!ParseInterval(input, &options.draft.interval)) {
        MessageBoxW(dialog, L"Enter a whole number from 1 to 60.", L"Polling interval", MB_OK | MB_ICONWARNING);
        SetFocus(GetDlgItem(dialog, IDC_INTERVAL));
        SendDlgItemMessageW(dialog, IDC_INTERVAL, EM_SETSEL, 0, -1);
        return FALSE;
    }
    options.draft.drives &= ~options.listed;
    for (index = 0; index < ListView_GetItemCount(list); ++index) {
        LVITEMW item = {0};
        item.mask = LVIF_PARAM;
        item.iItem = index;
        if (ListView_GetItem(list, &item) && ListView_GetCheckState(list, index))
            options.draft.drives |= DriveBit((unsigned)item.lParam);
    }
    options.draft.automaticStart = IsDlgButtonChecked(dialog, IDC_AUTOSTART) == BST_CHECKED;
    options.draft.drawDriveLetter = IsDlgButtonChecked(dialog, IDC_DRIVE_LETTER) == BST_CHECKED;
    if (!SaveSettings(&options.draft, &settings)) {
        MessageBoxW(dialog, L"Could not save settings. Check that the application folder is writable.",
                    L"Tray Drive Size", MB_OK | MB_ICONERROR);
        return FALSE;
    }
    ApplySettings(&options.draft);
    return TRUE;
}

static INT_PTR CALLBACK OptionsDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_INITDIALOG: {
        HWND list = GetDlgItem(dialog, IDC_DRIVE_LIST);
        LVCOLUMNW column = {0};
        RECT width;
        HANDLE discovery;

        options.draft = settings;
        options.listed = 0;
        ListView_SetExtendedListViewStyle(list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
        GetClientRect(list, &width);
        column.mask = LVCF_WIDTH;
        column.cx = width.right - GetSystemMetrics(SM_CXVSCROLL);
        ListView_InsertColumn(list, 0, &column);
        SetDlgItemInt(dialog, IDC_INTERVAL, settings.interval, FALSE);
        SendDlgItemMessageW(dialog, IDC_INTERVAL, EM_SETLIMITTEXT, 30, 0);
        CheckDlgButton(dialog, IDC_AUTOSTART, settings.automaticStart ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_DRIVE_LETTER, settings.drawDriveLetter ? BST_CHECKED : BST_UNCHECKED);
        UpdateColorControl(dialog, IDC_FREE_COLOR, settings.freeColor);
        UpdateColorControl(dialog, IDC_USED_COLOR, settings.usedColor);
        EnableWindow(GetDlgItem(dialog, IDOK), FALSE);
        ++discoverySequence;
        discovery = CreateThread(NULL, 0, DiscoveryThread, (void *)(UINT_PTR)discoverySequence, 0, NULL);
        if (discovery)
            CloseHandle(discovery);
        else
            PostMessageW(mainWindow, WM_DISCOVERY, discoverySequence, DiscoverDrives());
        return TRUE;
    }
    case WM_DRAWITEM:
        if (wParam == IDC_FREE_COLOR || wParam == IDC_USED_COLOR) {
            DrawColorControl((DRAWITEMSTRUCT *)lParam);
            return TRUE;
        }
        break;
    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDC_FREE_COLOR:
        case IDC_USED_COLOR:
            if (HIWORD(wParam) == BN_CLICKED)
                ChooseSettingColor(dialog, LOWORD(wParam));
            return TRUE;
        case IDOK:
            if (IsWindowEnabled(GetDlgItem(dialog, IDOK)) && SaveOptions(dialog))
                DestroyWindow(dialog);
            return TRUE;
        case IDCANCEL:
            DestroyWindow(dialog);
            return TRUE;
        }
        break;
    case WM_CLOSE:
        DestroyWindow(dialog);
        return TRUE;
    case WM_DESTROY:
        SaveDialogPosition(dialog, L"Options");
        break;
    case WM_NCDESTROY:
        optionsWindow = NULL;
        break;
    }
    return FALSE;
}

static INT_PTR CALLBACK AboutDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_INITDIALOG:
        SetDlgItemTextW(dialog, IDC_BUILD_VERSION, L"Version " TDS_VERSION);
        SetDlgItemTextW(dialog, IDC_BUILD_COMMIT, L"Commit " TDS_SOURCE_COMMIT);
        return TRUE;
    case WM_NOTIFY: {
        NMHDR *notice = (NMHDR *)lParam;
        if (notice->idFrom == IDC_WEBSITE && (notice->code == NM_CLICK || notice->code == NM_RETURN))
            ShellExecuteW(dialog, L"open", L"https://edireq.com", NULL, NULL, SW_SHOWNORMAL);
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) != IDOK && LOWORD(wParam) != IDCANCEL)
            break;
        /* Fall through. */
    case WM_CLOSE:
        DestroyWindow(dialog);
        return TRUE;
    case WM_DESTROY:
        SaveDialogPosition(dialog, L"About");
        break;
    case WM_NCDESTROY:
        aboutWindow = NULL;
        break;
    }
    return FALSE;
}

static void OpenDialog(HWND *active, unsigned id, DLGPROC procedure)
{
    if (!*active) {
        *active = CreateDialogParamW(instance, MAKEINTRESOURCEW(id), mainWindow, procedure, 0);
        if (*active) {
            ApplyAppWindowStyle(*active);
            KeepDialogVisible(*active, id == IDD_OPTIONS ? L"Options" : L"About");
        }
    }
    if (*active) {
        ShowWindow(*active, SW_SHOWNORMAL);
        SetForegroundWindow(*active);
    }
}

static void ExitApplication(void)
{
    unsigned id;
    if (stopping)
        return;
    stopping = TRUE;
    KillTimer(mainWindow, RETRY_TIMER);
    for (id = 1; id <= TRAY_EMPTY; ++id)
        RemoveTrayIcon(id);
    DestroyWindow(mainWindow);
}

static unsigned IconDrive(UINT icon)
{
    return icon - 1;
}

static BOOL IsSelectedDriveIcon(UINT icon)
{
    return icon > 0 && icon <= DRIVE_COUNT && (settings.drives & DriveBit(IconDrive(icon)));
}

static void OpenDriveInExplorer(UINT icon)
{
    WCHAR root[4];
    if (IsSelectedDriveIcon(icon)) {
        DriveRoot(root, IconDrive(icon));
        ShellExecuteW(mainWindow, L"explore", root, NULL, NULL, SW_SHOWNORMAL);
    }
}

static void ShowTrayMenu(POINT point, UINT icon)
{
    HMENU menu = CreatePopupMenu();
    UINT command;
    BOOL canExplore = IsSelectedDriveIcon(icon);

    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING | (canExplore ? MF_ENABLED : MF_GRAYED),
                MENU_EXPLORE, L"Open in &Explorer");
    if (canExplore)
        SetMenuDefaultItem(menu, MENU_EXPLORE, FALSE);
    AppendMenuW(menu, MF_STRING | (canExplore ? MF_ENABLED : MF_GRAYED),
                MENU_SIZE, L"&Size explorer");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, MENU_OPTIONS, L"&Options");
    AppendMenuW(menu, MF_STRING, MENU_ABOUT, L"&About");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, MENU_EXIT, L"E&xit");
    SetForegroundWindow(mainWindow);
    command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                             point.x, point.y, 0, mainWindow, NULL);
    DestroyMenu(menu);
    PostMessageW(mainWindow, WM_NULL, 0, 0);
    switch (command) {
    case MENU_EXPLORE:
        OpenDriveInExplorer(icon);
        break;
    case MENU_SIZE:
        if (IsSelectedDriveIcon(icon))
            OpenSizeExplorer(mainWindow, (WCHAR)(L'A' + IconDrive(icon)));
        break;
    case MENU_OPTIONS:
        OpenDialog(&optionsWindow, IDD_OPTIONS, OptionsDialog);
        break;
    case MENU_ABOUT:
        OpenDialog(&aboutWindow, IDD_ABOUT, AboutDialog);
        break;
    case MENU_EXIT:
        ExitApplication();
        break;
    }
}

static LRESULT CALLBACK MainProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (taskbarCreated && message == taskbarCreated) {
        ZeroMemory(added, sizeof(added));
        ZeroMemory(version4, sizeof(version4));
        SyncTray();
        return 0;
    }
    switch (message) {
    case WM_TRAY: {
        UINT event = LOWORD(lParam);
        UINT icon = HIWORD(lParam);
        BOOL legacy = !icon && wParam > 0 && wParam <= TRAY_EMPTY && !version4[wParam];
        if (legacy)
            icon = (UINT)wParam;
        if (event == NIN_KEYSELECT) {
            /* Some Windows versions send NIN_KEYSELECT twice for one Enter key press. */
            DWORD now = GetTickCount();
            if (icon != lastKeySelectIcon || now - lastKeySelectTime >= GetDoubleClickTime())
                OpenDriveInExplorer(icon);
            lastKeySelectIcon = icon;
            lastKeySelectTime = now;
        } else if (event == WM_LBUTTONDBLCLK) {
            OpenDriveInExplorer(icon);
        } else if (event == WM_CONTEXTMENU || (legacy && event == WM_RBUTTONUP)) {
            POINT point;
            if (!legacy) {
                point.x = GET_X_LPARAM(wParam);
                point.y = GET_Y_LPARAM(wParam);
            } else {
                GetCursorPos(&point);
            }
            ShowTrayMenu(point, icon);
        }
        return 0;
    }
    case WM_READING:
        UpdateReading((unsigned)wParam);
        return 0;
    case WM_DISCOVERY:
        if (optionsWindow && (DWORD)wParam == discoverySequence) {
            PopulateDriveList(optionsWindow, (DWORD)lParam);
            EnableWindow(GetDlgItem(optionsWindow, IDOK), TRUE);
        }
        return 0;
    case WM_TIMER:
        if (wParam != RETRY_TIMER)
            break;
        /* Fall through. */
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        if (mainWindow && !stopping) {
            KeepDialogVisible(optionsWindow, NULL);
            KeepDialogVisible(aboutWindow, NULL);
            SyncTray();
        }
        return 0;
    case WM_CLOSE:
        ExitApplication();
        return 0;
    case WM_ENDSESSION:
        if (wParam)
            ExitApplication();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE module, HINSTANCE previous, WCHAR *commandLine, int show)
{
    static const WCHAR className[] = L"Edireq.TrayDriveSize";
    WNDCLASSW windowClass = {0};
    INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_LINK_CLASS};
    HANDLE singleInstance;
    MSG message;
    int result = 1;
    (void)previous;
    (void)commandLine;
    (void)show;

    singleInstance = CreateMutexW(NULL, FALSE, L"Local\\Edireq.TrayDriveSize");
    if (!singleInstance)
        return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(singleInstance);
        return 0;
    }
    instance = module;
    windowClass.lpfnWndProc = MainProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = className;
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    InitializeCriticalSection(&polling.lock);
    if (InitCommonControlsEx(&controls) && RegisterClassW(&windowClass))
        mainWindow = CreateWindowExW(WS_EX_TOOLWINDOW, className, L"Tray Drive Size",
                                    WS_POPUP, 0, 0, 0, 0, NULL, NULL, instance, NULL);
    if (mainWindow && StartPolling()) {
        ApplyAppWindowStyle(mainWindow);
        LoadSettings(&settings);
        UpdateAutomaticStart(settings.automaticStart != 0);
        SetPolling();
        SyncTray();
        while ((result = GetMessageW(&message, NULL, 0, 0)) > 0) {
            if ((!optionsWindow || !IsDialogMessageW(optionsWindow, &message)) &&
                (!aboutWindow || !IsDialogMessageW(aboutWindow, &message))) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
    }
    if (mainWindow && IsWindow(mainWindow))
        ExitApplication();
    if (StopPolling())
        DeleteCriticalSection(&polling.lock);
    FreeDriveIcons(&icons);
    if (emptyIcon)
        DestroyIcon(emptyIcon);
    CloseHandle(singleInstance);
    return result == 0 ? 0 : 1;
}

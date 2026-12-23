#include "size_explorer.h"
#include "drive.h"
#include "window_style.h"
#include <commctrl.h>
#include <stdlib.h>

enum { CACHE_COUNT = 16, SCAN_TIMER = 1 };

typedef struct {
    WCHAR name[MAX_PATH];
    ULONGLONG bytes;
    BOOL folder, link, complete;
} Entry;

typedef struct {
    WCHAR path[MAX_PATH];
    Entry *entries;
    SIZE_T count, capacity;
    BOOL listed, preview;
} Listing;

typedef struct {
    LONG references, cancelled, previewReady;
    Listing result, preview;
} Scan;

static HWND explorerWindow, entryList, pathLabel, statusLabel;
static WCHAR currentPath[MAX_PATH];
static Listing cache[CACHE_COUNT];
static Listing preview;
static Listing *visible;
static unsigned nextCache;
static HANDLE scanThread;
static Scan *scan;
static BOOL refreshPending;

static BOOL JoinPath(WCHAR result[MAX_PATH], LPCWSTR base, LPCWSTR name)
{
    int length = lstrlenW(base);
    BOOL separator = length && base[length - 1] != L'\\';
    if (length + separator + lstrlenW(name) >= MAX_PATH)
        return FALSE;
    lstrcpyW(result, base);
    if (separator)
        lstrcatW(result, L"\\");
    lstrcatW(result, name);
    return TRUE;
}

static BOOL Cancelled(Scan *job)
{
    return InterlockedCompareExchange(&job->cancelled, 0, 0) != 0;
}

static BOOL IsDotEntry(LPCWSTR name)
{
    return !lstrcmpW(name, L".") || !lstrcmpW(name, L"..");
}

static HANDLE FindEntries(LPCWSTR folder, WIN32_FIND_DATAW *data)
{
    WCHAR pattern[MAX_PATH];
    if (JoinPath(pattern, folder, L"*"))
        return FindFirstFileW(pattern, data);
    SetLastError(ERROR_FILENAME_EXCED_RANGE);
    return INVALID_HANDLE_VALUE;
}

static ULONGLONG FileSize(const WIN32_FIND_DATAW *data)
{
    return ((ULONGLONG)data->nFileSizeHigh << 32) | data->nFileSizeLow;
}

static BOOL AddSize(ULONGLONG *total, ULONGLONG size)
{
    if (size > MAXULONGLONG - *total) {
        *total = MAXULONGLONG;
        return FALSE;
    }
    *total += size;
    return TRUE;
}

static BOOL SumFolder(Scan *job, LPCWSTR folder, ULONGLONG *bytes)
{
    WIN32_FIND_DATAW data;
    HANDLE search;
    BOOL complete = TRUE;

    if (Cancelled(job))
        return FALSE;
    search = FindEntries(folder, &data);
    if (search == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    do {
        if (Cancelled(job))
            break;
        if (IsDotEntry(data.cFileName))
            continue;
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            WCHAR child[MAX_PATH];
            if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
                continue;
            if (!JoinPath(child, folder, data.cFileName) || !SumFolder(job, child, bytes))
                complete = FALSE;
        } else if (!AddSize(bytes, FileSize(&data))) {
            complete = FALSE;
        }
    } while (FindNextFileW(search, &data));
    complete = complete && !Cancelled(job) && GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(search);
    return complete;
}

static void ClearListing(Listing *listing)
{
    if (listing->entries)
        HeapFree(GetProcessHeap(), 0, listing->entries);
    ZeroMemory(listing, sizeof(*listing));
}

static void ReleaseScan(Scan *job)
{
    if (InterlockedDecrement(&job->references) == 0) {
        ClearListing(&job->result);
        ClearListing(&job->preview);
        HeapFree(GetProcessHeap(), 0, job);
    }
}

static BOOL AppendEntry(Listing *listing, const Entry *entry)
{
    if (listing->count == listing->capacity) {
        SIZE_T limit = MAXLONG / sizeof(*entry);
        SIZE_T capacity = listing->capacity ? listing->capacity * 2 : 64;
        Entry *entries;
        if (capacity > limit)
            return FALSE;
        entries = listing->entries
            ? HeapReAlloc(GetProcessHeap(), 0, listing->entries, capacity * sizeof(*entry))
            : HeapAlloc(GetProcessHeap(), 0, capacity * sizeof(*entry));
        if (!entries)
            return FALSE;
        listing->capacity = capacity;
        listing->entries = entries;
    }
    listing->entries[listing->count++] = *entry;
    return TRUE;
}

static int __cdecl CompareEntries(const void *a, const void *b)
{
    const Entry *left = a, *right = b;
    if (left->folder != right->folder)
        return left->folder ? -1 : 1;
    return CompareStringOrdinal(left->name, -1, right->name, -1, TRUE) - CSTR_EQUAL;
}

static DWORD WINAPI ScanFolder(void *state)
{
    Scan *job = state;
    Listing *result = &job->result;
    WIN32_FIND_DATAW data;
    HANDLE search;
    DWORD previousMode;
    BOOL changedMode = SetThreadErrorMode(SEM_FAILCRITICALERRORS, &previousMode);
    SIZE_T i;

    search = FindEntries(result->path, &data);
    if (search == INVALID_HANDLE_VALUE) {
        result->listed = GetLastError() == ERROR_FILE_NOT_FOUND;
    } else {
        BOOL readable = TRUE;
        do {
            Entry entry = {0};
            if (Cancelled(job))
                break;
            if (IsDotEntry(data.cFileName))
                continue;
            lstrcpyW(entry.name, data.cFileName);
            entry.folder = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            entry.link = entry.folder && (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
            if (!entry.folder) {
                entry.bytes = FileSize(&data);
                entry.complete = TRUE;
            }
            if (!AppendEntry(result, &entry)) {
                readable = FALSE;
                break;
            }
        } while (FindNextFileW(search, &data));
        result->listed = readable && !Cancelled(job) && GetLastError() == ERROR_NO_MORE_FILES;
        FindClose(search);
    }
    if (result->count > 1 && !Cancelled(job))
        qsort(result->entries, result->count, sizeof(*result->entries), CompareEntries);
    if (result->count && !Cancelled(job)) {
        SIZE_T bytes = result->count * sizeof(*result->entries);
        job->preview.entries = HeapAlloc(GetProcessHeap(), 0, bytes);
        if (job->preview.entries) {
            CopyMemory(job->preview.entries, result->entries, bytes);
            job->preview.count = result->count;
            job->preview.preview = TRUE;
            InterlockedExchange(&job->previewReady, TRUE);
        }
    }
    for (i = 0; i < result->count && !Cancelled(job); ++i) {
        Entry *entry = &result->entries[i];
        WCHAR child[MAX_PATH];
        if (entry->folder && !entry->link)
            entry->complete = JoinPath(child, result->path, entry->name) &&
                SumFolder(job, child, &entry->bytes);
    }
    if (changedMode)
        SetThreadErrorMode(previousMode, NULL);
    ReleaseScan(job);
    return 0;
}

static Listing *Cached(LPCWSTR path)
{
    unsigned i;
    for (i = 0; i < CACHE_COUNT; ++i)
        if (cache[i].path[0] && !lstrcmpiW(cache[i].path, path))
            return &cache[i];
    return NULL;
}

static void AddRow(int index, LPCWSTR name, LPCWSTR size, LPARAM identity)
{
    LVITEMW item = {0};
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = index;
    item.pszText = (LPWSTR)name;
    item.lParam = identity;
    index = ListView_InsertItem(entryList, &item);
    if (index >= 0)
        ListView_SetItemText(entryList, index, 1, (LPWSTR)size);
}

static void FitColumns(void)
{
    RECT client;
    int width;
    int sizeWidth;
    if (!entryList || !GetClientRect(entryList, &client))
        return;
    width = client.right;
    /* Reserve room before the vertical scrollbar appears. */
    if (!(GetWindowLongPtrW(entryList, GWL_STYLE) & WS_VSCROLL))
        width -= GetSystemMetrics(SM_CXVSCROLL);
    width = max(0, width);
    sizeWidth = min(135, width / 2);
    ListView_SetColumnWidth(entryList, 0, width - sizeWidth);
    ListView_SetColumnWidth(entryList, 1, sizeWidth);
}

static void DisplayListing(Listing *listing)
{
    SIZE_T i;
    int row = 0;
    visible = listing;
    SendMessageW(entryList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(entryList);
    if (lstrlenW(currentPath) > 3)
        AddRow(row++, L"...", L"", -1);
    if (listing) {
        for (i = 0; i < listing->count; ++i) {
            const Entry *entry = &listing->entries[i];
            WCHAR size[48];
            FormatSizeAmount(size, entry->bytes);
            if (entry->link)
                lstrcpyW(size, L"Directory link");
            else if (listing->preview && entry->folder)
                lstrcpyW(size, L"Calculating...");
            else if (!entry->complete)
                lstrcatW(size, L" (incomplete)");
            AddRow(row++, entry->name, size, (LPARAM)i);
        }
    }
    FitColumns();
    SendMessageW(entryList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(entryList, NULL, TRUE);
}

static void StartScan(void)
{
    Scan *job = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*job));
    refreshPending = FALSE;
    if (job) {
        job->references = 2;
        lstrcpyW(job->result.path, currentPath);
        scanThread = CreateThread(NULL, 0, ScanFolder, job, 0, NULL);
        if (scanThread) {
            scan = job;
            return;
        }
        HeapFree(GetProcessHeap(), 0, job);
    }
    SetWindowTextW(statusLabel, L"Could not start the scan.");
}

static void Navigate(LPCWSTR path)
{
    lstrcpyW(currentPath, path);
    SetWindowTextW(pathLabel, currentPath);
    DisplayListing(Cached(currentPath));
    ClearListing(&preview);
    SetWindowTextW(statusLabel, visible ? L"Refreshing cached sizes..." : L"Calculating sizes...");
    if (scan) {
        InterlockedExchange(&scan->cancelled, TRUE);
        CancelSynchronousIo(scanThread);
        refreshPending = TRUE;
    } else {
        StartScan();
    }
}

static void PollScan(void)
{
    Listing *slot;
    Scan *finished;
    BOOL complete;
    if (!scan)
        return;
    if (WaitForSingleObject(scanThread, 0) != WAIT_OBJECT_0) {
        if (!visible && !Cancelled(scan) && InterlockedCompareExchange(&scan->previewReady, 0, TRUE)) {
            preview = scan->preview;
            ZeroMemory(&scan->preview, sizeof(scan->preview));
            DisplayListing(&preview);
        }
        return;
    }
    CloseHandle(scanThread);
    scanThread = NULL;
    finished = scan;
    scan = NULL;
    if (!Cancelled(finished)) {
        complete = finished->result.listed;
        if (complete || !visible || visible->preview) {
            slot = Cached(currentPath);
            if (!slot) {
                slot = &cache[nextCache];
                nextCache = (nextCache + 1) % CACHE_COUNT;
            }
            ClearListing(slot);
            *slot = finished->result;
            ZeroMemory(&finished->result, sizeof(finished->result));
            DisplayListing(slot);
        }
        ClearListing(&preview);
        SetWindowTextW(statusLabel, complete ? L"" : L"Could not read all entries.");
    }
    ReleaseScan(finished);
    if (refreshPending)
        StartScan();
}

static void ActivateRow(int index)
{
    LVITEMW item = {0};
    WCHAR path[MAX_PATH];
    item.mask = LVIF_PARAM;
    item.iItem = index;
    if (index < 0 || !ListView_GetItem(entryList, &item))
        return;
    if (item.lParam == -1) {
        WCHAR *parent;
        lstrcpyW(path, currentPath);
        parent = path + lstrlenW(path);
        while (parent > path + 3 && parent[-1] != L'\\')
            --parent;
        if (parent > path + 3)
            --parent;
        *parent = L'\0';
        Navigate(path);
    } else if (visible && (SIZE_T)item.lParam < visible->count) {
        const Entry *entry = &visible->entries[item.lParam];
        if (entry->folder && !entry->link) {
            if (JoinPath(path, currentPath, entry->name))
                Navigate(path);
            else
                SetWindowTextW(statusLabel, L"The folder path is too long.");
        }
    }
}

static LRESULT CALLBACK SizeExplorerProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_CREATE: {
        LVCOLUMNW column = {0};
        pathLabel = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_PATHELLIPSIS,
                                  0, 0, 0, 0, hwnd, NULL, NULL, NULL);
        statusLabel = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                    0, 0, 0, 0, hwnd, NULL, NULL, NULL);
        entryList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL,
            0, 0, 0, 0, hwnd, NULL, NULL, NULL);
        if (!entryList || !pathLabel || !statusLabel || !SetTimer(hwnd, SCAN_TIMER, 100, NULL))
            return -1;
        ApplyAppWindowStyle(hwnd);
        ListView_SetExtendedListViewStyle(entryList,
            LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
        column.mask = LVCF_TEXT | LVCF_WIDTH;
        column.pszText = L"Name";
        column.cx = 350;
        ListView_InsertColumn(entryList, 0, &column);
        column.pszText = L"Size";
        column.cx = 135;
        ListView_InsertColumn(entryList, 1, &column);
        {
            HWND header = ListView_GetHeader(entryList);
            SetWindowLongPtrW(header, GWL_STYLE,
                              GetWindowLongPtrW(header, GWL_STYLE) | HDS_NOSIZING);
        }
        return 0;
    }
    case WM_SIZE: {
        int width = max(0, (int)LOWORD(lParam) - 20);
        int height = HIWORD(lParam);
        MoveWindow(pathLabel, 10, 10, width, 20, TRUE);
        MoveWindow(entryList, 10, 34, width, max(0, height - 64), TRUE);
        MoveWindow(statusLabel, 10, max(34, height - 23), width, 20, TRUE);
        FitColumns();
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR *notice = (NMHDR *)lParam;
        if (notice->hwndFrom == entryList) {
            if (notice->code == NM_DBLCLK)
                ActivateRow(((NMITEMACTIVATE *)lParam)->iItem);
            else if (notice->code == NM_RETURN)
                ActivateRow(ListView_GetNextItem(entryList, -1, LVNI_FOCUSED));
        }
        return 0;
    }
    case WM_TIMER:
        if (wParam == SCAN_TIMER)
            PollScan();
        return 0;
    case WM_CLOSE:
        ShowWindow(hwnd, SW_HIDE);
        return 0;
    case WM_DESTROY: {
        unsigned i;
        KillTimer(hwnd, SCAN_TIMER);
        if (scan) {
            InterlockedExchange(&scan->cancelled, TRUE);
            CancelSynchronousIo(scanThread);
            ReleaseScan(scan);
            CloseHandle(scanThread);
            scan = NULL;
        }
        for (i = 0; i < CACHE_COUNT; ++i)
            ClearListing(&cache[i]);
        ClearListing(&preview);
        visible = NULL;
        explorerWindow = NULL;
        refreshPending = FALSE;
        return 0;
    }
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

static void ShowSizeExplorer(HWND owner, LPCWSTR path)
{
    static const WCHAR className[] = L"Edireq.TrayDriveSize.SizeExplorer";
    if (!explorerWindow) {
        WNDCLASSW cls = {0};
        cls.lpfnWndProc = SizeExplorerProc;
        cls.hInstance = GetModuleHandleW(NULL);
        cls.lpszClassName = className;
        cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
        cls.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
        if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return;
        explorerWindow = CreateWindowExW(WS_EX_APPWINDOW, className, L"Size explorer",
            WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 620, 420,
            owner, NULL, cls.hInstance, NULL);
    }
    if (explorerWindow) {
        Navigate(path);
        ShowWindow(explorerWindow, SW_SHOWNORMAL);
        SetForegroundWindow(explorerWindow);
        SetFocus(entryList);
    }
}

void OpenSizeExplorer(HWND owner, WCHAR driveLetter)
{
    WCHAR root[] = L"A:\\";
    root[0] = driveLetter;
    ShowSizeExplorer(owner, root);
}

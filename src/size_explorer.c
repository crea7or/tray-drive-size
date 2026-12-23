#include "size_explorer.h"
#include "drive.h"
#include "window_style.h"
#include <commctrl.h>
#include <shellapi.h>
#include <stdlib.h>
#include <windowsx.h>

enum { CACHE_COUNT = 16, SCAN_TIMER = 1, ROW_OPEN = 1, ROW_EXPLORE };
enum { COLUMN_NAME, COLUMN_SIZE, COLUMN_COUNT };

/* Item data of the "..." row. Other rows store their index in the visible listing. */
#define PARENT_ROW ((LPARAM)-1)
/* Length of a drive root such as "C:\". */
#define ROOT_LENGTH 3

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
static WCHAR displayedPath[MAX_PATH];
static int sortColumn;
static BOOL sortDescending;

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

static BOOL IsDriveRoot(LPCWSTR path)
{
    return lstrlenW(path) <= ROOT_LENGTH;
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

/* Cloud placeholders and other reparse folders hold real data, so only junctions,
   mount points and symbolic links count as directory links. */
static BOOL IsDirectoryLink(const WIN32_FIND_DATAW *data)
{
    if (!(data->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        !(data->dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return FALSE;
    return data->dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT ||
        data->dwReserved0 == IO_REPARSE_TAG_SYMLINK;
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
            if (IsDirectoryLink(&data))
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
    int nameOrder = CompareStringOrdinal(left->name, -1, right->name, -1, TRUE) - CSTR_EQUAL;

    if (left->complete != right->complete)
        return left->complete ? -1 : 1;
    if (sortColumn == COLUMN_SIZE) {
        if (left->complete && left->bytes != right->bytes) {
            int sizeOrder = left->bytes < right->bytes ? -1 : 1;
            return sortDescending ? -sizeOrder : sizeOrder;
        }
        return nameOrder;
    }
    return sortDescending ? -nameOrder : nameOrder;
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
            entry.link = IsDirectoryLink(&data);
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
        ListView_SetItemText(entryList, index, COLUMN_SIZE, (LPWSTR)size);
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
    ListView_SetColumnWidth(entryList, COLUMN_NAME, width - sizeWidth);
    ListView_SetColumnWidth(entryList, COLUMN_SIZE, sizeWidth);
}

static void DisplayListing(Listing *listing)
{
    SIZE_T i;
    int row = 0;
    WCHAR selected[MAX_PATH] = L"";
    int top = 0;
    BOOL samePath = !lstrcmpiW(displayedPath, currentPath);
    if (samePath) {
        int index = ListView_GetNextItem(entryList, -1, LVNI_SELECTED);
        if (index >= 0)
            ListView_GetItemText(entryList, index, COLUMN_NAME, selected, ARRAYSIZE(selected));
        top = ListView_GetTopIndex(entryList);
    }
    lstrcpyW(displayedPath, currentPath);
    visible = listing;
    if (listing && listing->count > 1)
        qsort(listing->entries, listing->count, sizeof(*listing->entries), CompareEntries);
    SendMessageW(entryList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(entryList);
    if (!IsDriveRoot(currentPath))
        AddRow(row++, L"...", L"", PARENT_ROW);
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
    if (samePath) {
        RECT first;
        if (selected[0]) {
            LVFINDINFOW find = {0};
            int index;
            find.flags = LVFI_STRING;
            find.psz = selected;
            index = ListView_FindItem(entryList, -1, &find);
            if (index >= 0)
                ListView_SetItemState(entryList, index, LVIS_SELECTED | LVIS_FOCUSED,
                                      LVIS_SELECTED | LVIS_FOCUSED);
        }
        if (top > 0 && ListView_GetItemRect(entryList, 0, &first, LVIR_BOUNDS))
            ListView_Scroll(entryList, 0, top * (first.bottom - first.top));
    }
    SendMessageW(entryList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(entryList, NULL, TRUE);
}

static void ShowSortDirection(void)
{
    HWND header = ListView_GetHeader(entryList);
    int column;
    for (column = 0; column < COLUMN_COUNT; ++column) {
        HDITEMW item = {0};
        item.mask = HDI_FORMAT;
        if (Header_GetItem(header, column, &item)) {
            item.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
            if (column == sortColumn)
                item.fmt |= sortDescending ? HDF_SORTDOWN : HDF_SORTUP;
            Header_SetItem(header, column, &item);
        }
    }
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

static void CancelScan(void)
{
    if (scan) {
        InterlockedExchange(&scan->cancelled, TRUE);
        CancelSynchronousIo(scanThread);
    }
}

static void Navigate(LPCWSTR path)
{
    lstrcpyW(currentPath, path);
    SetWindowTextW(pathLabel, currentPath);
    DisplayListing(Cached(currentPath));
    ClearListing(&preview);
    SetWindowTextW(statusLabel, visible ? L"Refreshing cached sizes..." : L"Calculating sizes...");
    if (scan) {
        CancelScan();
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

static BOOL FolderForRow(int index, WCHAR path[MAX_PATH])
{
    LVITEMW item = {0};
    item.mask = LVIF_PARAM;
    item.iItem = index;
    if (index < 0 || !ListView_GetItem(entryList, &item))
        return FALSE;
    if (item.lParam == PARENT_ROW) {
        /* Cut the last path element, but keep the backslash of a drive root. */
        WCHAR *parent;
        lstrcpyW(path, currentPath);
        parent = path + lstrlenW(path);
        while (parent > path + ROOT_LENGTH && parent[-1] != L'\\')
            --parent;
        if (parent > path + ROOT_LENGTH)
            --parent;
        *parent = L'\0';
        return TRUE;
    } else if (visible && (SIZE_T)item.lParam < visible->count) {
        const Entry *entry = &visible->entries[item.lParam];
        if (entry->folder && !entry->link)
            return JoinPath(path, currentPath, entry->name);
    }
    return FALSE;
}

static void ActivateRow(int index)
{
    WCHAR path[MAX_PATH];
    if (FolderForRow(index, path))
        Navigate(path);
}

static int RowAt(POINT point)
{
    LVHITTESTINFO hit = {0};
    hit.pt = point;
    return ListView_SubItemHitTest(entryList, &hit);
}

static void ShowRowMenu(int index, POINT point)
{
    WCHAR path[MAX_PATH];
    BOOL canOpen;
    HMENU menu;
    UINT command;
    if (index < 0)
        return;
    canOpen = FolderForRow(index, path);
    menu = CreatePopupMenu();
    if (!menu)
        return;
    AppendMenuW(menu, MF_STRING | (canOpen ? MF_ENABLED : MF_GRAYED), ROW_OPEN, L"&Open");
    AppendMenuW(menu, MF_STRING | (canOpen ? MF_ENABLED : MF_GRAYED), ROW_EXPLORE, L"Open in &Explorer");
    if (canOpen)
        SetMenuDefaultItem(menu, ROW_OPEN, FALSE);
    ListView_SetItemState(entryList, index, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ClientToScreen(entryList, &point);
    /* The scan can refresh during the menu. Keep the original folder path. */
    command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                             point.x, point.y, 0, explorerWindow, NULL);
    DestroyMenu(menu);
    if (canOpen && command == ROW_OPEN)
        Navigate(path);
    else if (canOpen && command == ROW_EXPLORE)
        ShellExecuteW(explorerWindow, L"explore", path, NULL, NULL, SW_SHOWNORMAL);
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
        ListView_InsertColumn(entryList, COLUMN_NAME, &column);
        column.pszText = L"Size";
        column.cx = 135;
        ListView_InsertColumn(entryList, COLUMN_SIZE, &column);
        {
            HWND header = ListView_GetHeader(entryList);
            SetWindowLongPtrW(header, GWL_STYLE,
                              GetWindowLongPtrW(header, GWL_STYLE) | HDS_NOSIZING);
        }
        ShowSortDirection();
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
                ActivateRow(RowAt(((NMITEMACTIVATE *)lParam)->ptAction));
            else if (notice->code == NM_RCLICK) {
                POINT point = ((NMITEMACTIVATE *)lParam)->ptAction;
                ShowRowMenu(RowAt(point), point);
                return TRUE;
            }
            else if (notice->code == NM_RETURN)
                ActivateRow(ListView_GetNextItem(entryList, -1, LVNI_FOCUSED));
            else if (notice->code == LVN_COLUMNCLICK) {
                int column = ((NMLISTVIEW *)notice)->iSubItem;
                if (column == COLUMN_NAME || column == COLUMN_SIZE) {
                    /* A new Name sort starts ascending, a new Size sort descending. */
                    sortDescending = column == sortColumn ? !sortDescending : column == COLUMN_SIZE;
                    sortColumn = column;
                    ShowSortDirection();
                    DisplayListing(visible);
                }
            }
        }
        return 0;
    }
    case WM_CONTEXTMENU:
        if ((HWND)wParam == entryList && GET_X_LPARAM(lParam) == -1 && GET_Y_LPARAM(lParam) == -1) {
            int index = ListView_GetNextItem(entryList, -1, LVNI_FOCUSED);
            RECT bounds;
            if (index >= 0 && ListView_GetItemRect(entryList, index, &bounds, LVIR_BOUNDS)) {
                POINT point = {bounds.left, bounds.bottom};
                ShowRowMenu(index, point);
            }
            return 0;
        }
        break;
    case WM_TIMER:
        if (wParam == SCAN_TIMER)
            PollScan();
        return 0;
    case WM_CLOSE:
        /* Keep the cache, but stop reading the disk while the window is hidden. */
        CancelScan();
        refreshPending = FALSE;
        ShowWindow(hwnd, SW_HIDE);
        return 0;
    case WM_DESTROY: {
        unsigned i;
        KillTimer(hwnd, SCAN_TIMER);
        if (scan) {
            CancelScan();
            ReleaseScan(scan);
            CloseHandle(scanThread);
            scan = NULL;
        }
        for (i = 0; i < CACHE_COUNT; ++i)
            ClearListing(&cache[i]);
        ClearListing(&preview);
        visible = NULL;
        displayedPath[0] = L'\0';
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

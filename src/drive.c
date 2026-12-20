#include "drive.h"
#include <initguid.h>
#pragma warning(push)
#pragma warning(disable: 4201) /* Anonymous union in the Windows SDK OLE header. */
#include <dskquota.h>
#pragma warning(pop)
#include <winioctl.h>

typedef HRESULT (WINAPI *ReadDiskSpace)(LPCWSTR, DISK_SPACE_INFORMATION *);

/* The SDK quota header omits the inherited slots from its C declaration. */
typedef struct DiskQuota DiskQuota;
typedef struct {
    IConnectionPointContainerVtbl base;
    HRESULT (STDMETHODCALLTYPE *Initialize)(DiskQuota *, LPCWSTR, BOOL);
    HRESULT (STDMETHODCALLTYPE *SetQuotaState)(DiskQuota *, DWORD);
    HRESULT (STDMETHODCALLTYPE *GetQuotaState)(DiskQuota *, DWORD *);
} DiskQuotaVtable;
struct DiskQuota {
    const DiskQuotaVtable *vtable;
};

BOOL MeasureSpace(ULONGLONG capacity, ULONGLONG freeBytes, SpaceReading *reading)
{
    ULONGLONG used;
    unsigned level;

    if (!capacity || freeBytes > capacity)
        return FALSE;

    used = capacity - freeBytes;
    reading->freeBytes = freeBytes;
    reading->allocatedBytes = used;
    reading->percent = 100.0 * (double)used / (double)capacity;
    /* Compare whole bytes to exact half-step thresholds without overflowing. */
    for (level = 0; level < 14; ++level) {
        unsigned numerator = level * 2 + 1;
        ULONGLONG midpoint = (capacity / 28) * numerator +
            ((capacity % 28) * numerator + 27) / 28;
        if (used < midpoint)
            break;
    }
    reading->level = level;
    return TRUE;
}

static unsigned ScaleAmount(ULONGLONG *bytes)
{
    unsigned unit = 0;
    while (*bytes >= 1000 && unit < 4) {
        *bytes /= 1000;
        ++unit;
    }
    return unit;
}

void FormatDriveTooltip(WCHAR text[DRIVE_TOOLTIP_LENGTH], const SpaceReading *reading)
{
    static const LPCWSTR units[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
    ULONGLONG freeAmount = reading->freeBytes, allocatedAmount = reading->allocatedBytes;
    unsigned freeUnit = ScaleAmount(&freeAmount), allocatedUnit = ScaleAmount(&allocatedAmount);
    unsigned allocatedPercent = (unsigned)reading->percent;

    if (allocatedPercent < 100) {
        ULONGLONG capacity = reading->freeBytes + reading->allocatedBytes;
        unsigned numerator = 2 * allocatedPercent + 1;
        ULONGLONG midpoint = (capacity / 200) * numerator +
            ((capacity % 200) * numerator + 199) / 200;
        if (reading->allocatedBytes >= midpoint)
            ++allocatedPercent;
    }

    /* The largest scaled value is MAXULONGLONG / 10^12, which fits in UINT. */
    wsprintfW(text, L"Free %u%% (%u %s)\nAllocated %u%% (%u %s)",
              100 - allocatedPercent, (UINT)freeAmount, units[freeUnit],
              allocatedPercent, (UINT)allocatedAmount, units[allocatedUnit]);
}

static BOOL BytesForUnits(ULONGLONG units, DWORD sectors, DWORD bytes, ULONGLONG *capacity)
{
    ULONGLONG unitSize = (ULONGLONG)sectors * bytes;
    if (!unitSize || !units || units > MAXULONGLONG / unitSize)
        return FALSE;
    *capacity = units * unitSize;
    return TRUE;
}

static BOOL QuotasDoNotLimitSpace(const WCHAR *root)
{
    DWORD flags;
    DWORD state = DISKQUOTA_STATE_ENFORCE;
    HRESULT result;
    DiskQuota *control = NULL;

    if (!GetVolumeInformationW(root, NULL, 0, NULL, NULL, &flags, NULL, 0))
        return FALSE;
    if (!(flags & FILE_VOLUME_QUOTAS))
        return TRUE;

    result = CoCreateInstance(&CLSID_DiskQuotaControl, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IDiskQuotaControl, (void **)&control);
    if (FAILED(result))
        return FALSE;
    result = control->vtable->Initialize(control, root, FALSE);
    if (SUCCEEDED(result))
        result = control->vtable->GetQuotaState(control, &state);
    control->vtable->base.Release((IConnectionPointContainer *)control);
    return SUCCEEDED(result) && !(state & DISKQUOTA_STATE_ENFORCE);
}

static BOOL ReadNtfsCapacity(const WCHAR *root, ULONGLONG *capacity)
{
    WCHAR name[MAX_PATH];
    size_t length;
    HANDLE volume;
    NTFS_VOLUME_DATA_BUFFER info;
    DWORD returned;
    BOOL success;

    if (!GetVolumeNameForVolumeMountPointW(root, name, ARRAYSIZE(name)))
        return FALSE;
    length = (size_t)lstrlenW(name);
    if (!length || name[length - 1] != L'\\')
        return FALSE;
    name[length - 1] = L'\0';
    volume = CreateFileW(name, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, OPEN_EXISTING, 0, NULL);
    if (volume == INVALID_HANDLE_VALUE)
        return FALSE;
    success = DeviceIoControl(volume, FSCTL_GET_NTFS_VOLUME_DATA, NULL, 0,
                              &info, sizeof(info), &returned, NULL);
    CloseHandle(volume);
    return success && returned >= sizeof(info) && info.TotalClusters.QuadPart > 0 &&
        BytesForUnits((ULONGLONG)info.TotalClusters.QuadPart, 1, info.BytesPerCluster, capacity);
}

BOOL ReadDriveSpace(unsigned drive, SpaceReading *reading)
{
    WCHAR root[] = L"A:\\";
    ULARGE_INTEGER callerCapacity;
    ULARGE_INTEGER freeBytes;
    ULONGLONG capacity;
    DISK_SPACE_INFORMATION info;
    ReadDiskSpace readDiskSpace;
    DWORD previousMode;
    BOOL changedMode;
    BOOL result = FALSE;

    root[0] = (WCHAR)(L'A' + drive);
    changedMode = SetThreadErrorMode(SEM_FAILCRITICALERRORS, &previousMode);
    if (GetDiskFreeSpaceExW(root, NULL, &callerCapacity, &freeBytes)) {
        readDiskSpace = (ReadDiskSpace)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),
                                                            "GetDiskSpaceInformationW");
        if (readDiskSpace && SUCCEEDED(readDiskSpace(root, &info))) {
            if (BytesForUnits(info.ActualTotalAllocationUnits, info.SectorsPerAllocationUnit,
                              info.BytesPerSector, &capacity))
                result = MeasureSpace(capacity, freeBytes.QuadPart, reading);
        } else if (QuotasDoNotLimitSpace(root)) {
            result = MeasureSpace(callerCapacity.QuadPart, freeBytes.QuadPart, reading);
        } else if (ReadNtfsCapacity(root, &capacity)) {
            result = MeasureSpace(capacity, freeBytes.QuadPart, reading);
        }
    }
    if (changedMode)
        SetThreadErrorMode(previousMode, NULL);
    return result;
}

DWORD DiscoverDrives(void)
{
    DWORD present = GetLogicalDrives();
    DWORD valid = 0;
    SpaceReading reading;
    unsigned drive;

    for (drive = 0; drive < DRIVE_COUNT; ++drive) {
        DWORD bit = 1u << drive;
        if ((present & bit) && ReadDriveSpace(drive, &reading))
            valid |= bit;
    }
    return valid;
}

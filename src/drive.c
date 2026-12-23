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
    reading->usedBytes = used;
    reading->percent = 100.0 * (double)used / (double)capacity;
    /* Compare whole bytes to exact half-step thresholds without overflowing. */
    for (level = 0; level < FILL_STEPS; ++level) {
        const unsigned halfSteps = 2 * FILL_STEPS;
        unsigned numerator = level * 2 + 1;
        ULONGLONG midpoint = (capacity / halfSteps) * numerator +
            ((capacity % halfSteps) * numerator + halfSteps - 1) / halfSteps;
        if (used < midpoint)
            break;
    }
    reading->level = level;
    return TRUE;
}

void FormatSizeAmount(WCHAR text[32], ULONGLONG bytes)
{
    static const LPCWSTR units[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
    unsigned unit = 0;
    while (bytes >= 1000 && unit + 1 < ARRAYSIZE(units)) {
        bytes /= 1000;
        ++unit;
    }
    /* Even the largest byte count fits in UINT after scaling. */
    wsprintfW(text, L"%u %s", (UINT)bytes, units[unit]);
}

void FormatDriveTooltip(WCHAR text[DRIVE_TOOLTIP_LENGTH], const SpaceReading *reading)
{
    WCHAR freeAmount[32], usedAmount[32];
    unsigned usedPercent = (unsigned)reading->percent;

    if (usedPercent < 100) {
        ULONGLONG capacity = reading->freeBytes + reading->usedBytes;
        unsigned numerator = 2 * usedPercent + 1;
        ULONGLONG midpoint = (capacity / 200) * numerator +
            ((capacity % 200) * numerator + 199) / 200;
        if (reading->usedBytes >= midpoint)
            ++usedPercent;
    }

    FormatSizeAmount(freeAmount, reading->freeBytes);
    FormatSizeAmount(usedAmount, reading->usedBytes);
    wsprintfW(text, L"Free %u%% (%s)\nUsed %u%% (%s)",
              100 - usedPercent, freeAmount, usedPercent, usedAmount);
}

static BOOL BytesForUnits(ULONGLONG units, DWORD sectors, DWORD bytes, ULONGLONG *capacity)
{
    ULONGLONG unitSize = (ULONGLONG)sectors * bytes;
    if (!unitSize || !units || units > MAXULONGLONG / unitSize)
        return FALSE;
    *capacity = units * unitSize;
    return TRUE;
}

typedef struct {
    WCHAR volume[64];
    ULONGLONG callerCapacity;
    ULONGLONG expires;
    BOOL unrestricted;
} QuotaCacheEntry;

static SRWLOCK quotaCacheLock = SRWLOCK_INIT;
static QuotaCacheEntry quotaCache[DRIVE_COUNT];

static BOOL QuotasDoNotLimitSpace(unsigned drive, LPCWSTR root, ULONGLONG callerCapacity)
{
    DWORD flags;
    DWORD state = DISKQUOTA_STATE_ENFORCE;
    HRESULT result;
    DiskQuota *control = NULL;
    WCHAR volume[64];
    BOOL cacheable;
    BOOL unrestricted;
    ULONGLONG now;
    QuotaCacheEntry *entry = &quotaCache[drive];

    if (!GetVolumeInformationW(root, NULL, 0, NULL, NULL, &flags, NULL, 0))
        return FALSE;
    if (!(flags & FILE_VOLUME_QUOTAS))
        return TRUE;

    cacheable = GetVolumeNameForVolumeMountPointW(root, volume, ARRAYSIZE(volume));
    now = GetTickCount64();
    if (cacheable) {
        AcquireSRWLockShared(&quotaCacheLock);
        if (now < entry->expires && callerCapacity == entry->callerCapacity &&
            !lstrcmpiW(volume, entry->volume)) {
            unrestricted = entry->unrestricted;
            ReleaseSRWLockShared(&quotaCacheLock);
            return unrestricted;
        }
        ReleaseSRWLockShared(&quotaCacheLock);
    }

    result = CoCreateInstance(&CLSID_DiskQuotaControl, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IDiskQuotaControl, (void **)&control);
    if (FAILED(result))
        return FALSE;
    result = control->vtable->Initialize(control, root, FALSE);
    if (SUCCEEDED(result))
        result = control->vtable->GetQuotaState(control, &state);
    control->vtable->base.Release((IConnectionPointContainer *)control);
    unrestricted = SUCCEEDED(result) && !(state & DISKQUOTA_STATE_ENFORCE);
    if (cacheable && SUCCEEDED(result)) {
        AcquireSRWLockExclusive(&quotaCacheLock);
        lstrcpyW(entry->volume, volume);
        entry->callerCapacity = callerCapacity;
        entry->expires = now + 30000;
        entry->unrestricted = unrestricted;
        ReleaseSRWLockExclusive(&quotaCacheLock);
    }
    return unrestricted;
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
    WCHAR root[4];
    ULARGE_INTEGER callerCapacity;
    ULARGE_INTEGER freeBytes;
    ULONGLONG capacity;
    DISK_SPACE_INFORMATION info;
    ReadDiskSpace readDiskSpace;
    DWORD previousMode;
    BOOL changedMode;
    BOOL result = FALSE;

    DriveRoot(root, drive);
    changedMode = SetThreadErrorMode(SEM_FAILCRITICALERRORS, &previousMode);
    if (GetDiskFreeSpaceExW(root, NULL, &callerCapacity, &freeBytes)) {
        readDiskSpace = (ReadDiskSpace)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),
                                                            "GetDiskSpaceInformationW");
        if (readDiskSpace && SUCCEEDED(readDiskSpace(root, &info))) {
            if (BytesForUnits(info.ActualTotalAllocationUnits, info.SectorsPerAllocationUnit,
                              info.BytesPerSector, &capacity))
                result = MeasureSpace(capacity, freeBytes.QuadPart, reading);
        } else if (QuotasDoNotLimitSpace(drive, root, callerCapacity.QuadPart)) {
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
        DWORD bit = DriveBit(drive);
        if ((present & bit) && ReadDriveSpace(drive, &reading))
            valid |= bit;
    }
    return valid;
}

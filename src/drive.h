#ifndef TDS_DRIVE_H
#define TDS_DRIVE_H

#include <windows.h>

#define DRIVE_COUNT 26
#define DRIVE_TOOLTIP_LENGTH 128
#define FILL_STEPS 14 /* Fill levels run from 0 through FILL_STEPS. */

static __inline DWORD DriveBit(unsigned drive)
{
    return 1u << drive;
}

/* Writes "X:\" for the drive number. */
static __inline void DriveRoot(WCHAR root[4], unsigned drive)
{
    root[0] = (WCHAR)(L'A' + drive);
    root[1] = L':';
    root[2] = L'\\';
    root[3] = L'\0';
}

typedef struct {
    double percent;
    unsigned level;
    ULONGLONG freeBytes;
    ULONGLONG usedBytes;
} SpaceReading;

BOOL MeasureSpace(ULONGLONG capacity, ULONGLONG freeBytes, SpaceReading *reading);
void FormatDriveTooltip(WCHAR text[DRIVE_TOOLTIP_LENGTH], const SpaceReading *reading);
void FormatSizeAmount(WCHAR text[32], ULONGLONG bytes);
BOOL ReadDriveSpace(unsigned drive, SpaceReading *reading);
DWORD DiscoverDrives(void);

#endif

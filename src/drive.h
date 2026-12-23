#ifndef TDS_DRIVE_H
#define TDS_DRIVE_H

#include <windows.h>

#define DRIVE_COUNT 26
#define DRIVE_TOOLTIP_LENGTH 128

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

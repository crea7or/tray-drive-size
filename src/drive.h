#ifndef TDS_DRIVE_H
#define TDS_DRIVE_H

#include <windows.h>

#define DRIVE_COUNT 26

typedef struct {
    double percent;
    unsigned level;
} SpaceReading;

BOOL MeasureSpace(ULONGLONG capacity, ULONGLONG freeBytes, SpaceReading *reading);
BOOL ReadDriveSpace(unsigned drive, SpaceReading *reading);
DWORD DiscoverDrives(void);

#endif

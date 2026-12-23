#include "window_style.h"
#include "resource.h"

static BOOL CALLBACK ApplyControlFont(HWND control, LPARAM font)
{
    SendMessageW(control, WM_SETFONT, (WPARAM)font, TRUE);
    return TRUE;
}

void ApplyAppWindowStyle(HWND window)
{
    static HFONT font;
    static HICON largeIcon, smallIcon;
    HMODULE module = GetModuleHandleW(NULL);
    LPCWSTR resource = MAKEINTRESOURCEW(IDI_DRIVE);

    if (!font) {
        NONCLIENTMETRICSW metrics = {0};
        metrics.cbSize = sizeof(metrics);
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0))
            font = CreateFontIndirectW(&metrics.lfMessageFont);
        if (!font)
            font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    }
    if (!largeIcon)
        largeIcon = LoadImageW(module, resource, IMAGE_ICON,
                              GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    if (!smallIcon)
        smallIcon = LoadImageW(module, resource, IMAGE_ICON,
                              GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);

    SendMessageW(window, WM_SETICON, ICON_BIG, (LPARAM)largeIcon);
    SendMessageW(window, WM_SETICON, ICON_SMALL, (LPARAM)smallIcon);
    ApplyControlFont(window, (LPARAM)font);
    EnumChildWindows(window, ApplyControlFont, (LPARAM)font);
}

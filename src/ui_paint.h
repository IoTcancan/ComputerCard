#ifndef CC_UI_PAINT_H
#define CC_UI_PAINT_H
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum UiSurface {
    UI_SURFACE_CARD,
    UI_SURFACE_PRIMARY,
    UI_SURFACE_DANGER,
    UI_SURFACE_SEARCH,
    UI_SURFACE_FRAME,
    UI_SURFACE_COUNT
} UiSurface;

/* Bounds are in HDC pixels. The corner radius is specified in DIP. */
BOOL ui_d2d_round(UiSurface surface,HDC dc,const RECT *bounds,UINT dpi,int radius,
    COLORREF backdrop,COLORREF fill,COLORREF stroke);
/* A null point array draws the application logo. The caller owns the icon. */
HICON ui_d2d_icon(int size,COLORREF ink,const POINT *points,UINT count);
HICON ui_d2d_search_icon(int size);
HBITMAP ui_load_bitmap_resource(HINSTANCE module,UINT id);
void ui_d2d_shutdown(void);

#ifdef __cplusplus
}
#endif
#endif

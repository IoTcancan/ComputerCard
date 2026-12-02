#include "ui_paint.h"
#include <d2d1.h>
#include <dxgiformat.h>
#include <wincodec.h>

using CreateFactory = HRESULT (WINAPI *)(D2D1_FACTORY_TYPE,REFIID,const D2D1_FACTORY_OPTIONS *,void **);

struct Surface {
    ID2D1DCRenderTarget *target;
    ID2D1SolidColorBrush *brush;
};

static HMODULE library;
static ID2D1Factory *factory;
static Surface surfaces[UI_SURFACE_COUNT];
static BOOL attempted;
static constexpr GUID wic_factory_id={0xcacaf262,0x9370,0x4615,{0xa1,0x3b,0x9f,0x55,0x39,0xda,0x4c,0x0a}};

static void release_surface(Surface &surface) {
    if(surface.brush)surface.brush->Release();
    if(surface.target)surface.target->Release();
    surface={};
}

static bool load_factory() {
    WCHAR path[MAX_PATH];
    constexpr WCHAR name[]=L"\\d2d1.dll";
    if(attempted)return factory!=nullptr;
    attempted=TRUE;
    UINT length=GetSystemDirectoryW(path,ARRAYSIZE(path));
    if(!length||length>ARRAYSIZE(path)-ARRAYSIZE(name))return false;
    for(UINT i=0;i<ARRAYSIZE(name);i++)path[length+i]=name[i];
    library=LoadLibraryW(path);
    if(!library)return false;
    // MSVC's Windows API cast is confined to retrieving this one entry point.
#pragma warning(suppress:4191)
    auto create=reinterpret_cast<CreateFactory>(GetProcAddress(library,"D2D1CreateFactory"));
    return create&&SUCCEEDED(create(D2D1_FACTORY_TYPE_SINGLE_THREADED,__uuidof(ID2D1Factory),nullptr,
        reinterpret_cast<void **>(&factory)));
}

static D2D1_COLOR_F color(COLORREF value) {
    return {GetRValue(value)/255.0f,GetGValue(value)/255.0f,GetBValue(value)/255.0f,1.0f};
}

BOOL ui_d2d_round(UiSurface slot,HDC dc,const RECT *bounds,UINT dpi,int radius,
                  COLORREF backdrop,COLORREF fill,COLORREF stroke) {
    const LONG width=bounds->right-bounds->left,height=bounds->bottom-bounds->top;
    // Keep large panels off the retained Direct2D intermediate buffers.
    constexpr LONG max_surface_pixels=160*1024;
    if(width<=0||height<=0||width>max_surface_pixels/height||!load_factory())return FALSE;
    Surface &surface=surfaces[slot];
    if(!surface.target){
        const auto properties=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
        if(FAILED(factory->CreateDCRenderTarget(&properties,&surface.target))||
           FAILED(surface.target->CreateSolidColorBrush(color(fill),&surface.brush))){
            release_surface(surface);
            return FALSE;
        }
    }
    if(FAILED(surface.target->BindDC(dc,bounds))){release_surface(surface);return FALSE;}
    surface.target->SetDpi(static_cast<float>(dpi),static_cast<float>(dpi));
    const float pixel=96.0f/dpi;
    const float inset=pixel/2.0f;
    const D2D1_ROUNDED_RECT rounded={
        {inset,inset,(bounds->right-bounds->left)*pixel-inset,(bounds->bottom-bounds->top)*pixel-inset},
        static_cast<float>(radius),static_cast<float>(radius)};
    surface.target->BeginDraw();
    surface.target->Clear(color(backdrop));
    surface.brush->SetColor(color(fill));
    surface.target->FillRoundedRectangle(rounded,surface.brush);
    surface.brush->SetColor(color(stroke));
    surface.target->DrawRoundedRectangle(rounded,surface.brush,pixel);
    if(SUCCEEDED(surface.target->EndDraw()))return TRUE;
    release_surface(surface);
    return FALSE;
}

void ui_d2d_shutdown(void) {
    for(Surface &surface:surfaces)release_surface(surface);
    if(factory){factory->Release();factory=nullptr;}
    if(library){FreeLibrary(library);library=nullptr;}
    attempted=FALSE;
}

struct LogoCommand { char kind; float xy[4]; };
#include "logo_geometry.inc"

static ID2D1PathGeometry *make_logo_path(const LogoCommand *commands,UINT count) {
    ID2D1PathGeometry *path=nullptr;
    ID2D1GeometrySink *sink=nullptr;
    if(FAILED(factory->CreatePathGeometry(&path)))return nullptr;
    if(FAILED(path->Open(&sink))){path->Release();return nullptr;}
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    for(UINT i=0;i<count;i++){
        const auto &cmd=commands[i];
        const auto point=D2D1::Point2F(cmd.xy[0],cmd.xy[1]);
        switch(cmd.kind){
        case 'M':sink->BeginFigure(point,D2D1_FIGURE_BEGIN_FILLED);break;
        case 'L':sink->AddLine(point);break;
        case 'Q':sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(point,D2D1::Point2F(cmd.xy[2],cmd.xy[3])));break;
        case 'Z':sink->EndFigure(D2D1_FIGURE_END_CLOSED);break;
        }
    }
    HRESULT result=sink->Close();
    sink->Release();
    if(FAILED(result)){path->Release();return nullptr;}
    return path;
}

static ID2D1LinearGradientBrush *logo_gradient(ID2D1RenderTarget *target,COLORREF first,COLORREF last) {
    const D2D1_GRADIENT_STOP colors[]={{0.0f,color(first)},{1.0f,color(last)}};
    ID2D1GradientStopCollection *stops=nullptr;
    ID2D1LinearGradientBrush *brush=nullptr;
    if(SUCCEEDED(target->CreateGradientStopCollection(colors,ARRAYSIZE(colors),&stops))){
        target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
            D2D1::Point2F(),D2D1::Point2F(logo_width,logo_height)),stops,&brush);
        stops->Release();
    }
    return brush;
}

static bool draw_logo(ID2D1RenderTarget *target,int size) {
    auto *frame=make_logo_path(logo_frame,ARRAYSIZE(logo_frame));
    auto *wordmark=make_logo_path(logo_wordmark,ARRAYSIZE(logo_wordmark));
    auto *edge=logo_gradient(target,RGB(0,136,255),RGB(153,51,238));
    auto *screen=logo_gradient(target,RGB(34,153,255),RGB(170,68,255));
    ID2D1SolidColorBrush *white=nullptr;
    target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&white);
    const bool ready=frame&&wordmark&&edge&&screen&&white;
    if(ready){
        const float scale=size/(logo_width>logo_height?logo_width:logo_height);
        target->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale));
        target->FillGeometry(frame,edge);
        target->FillRoundedRectangle(logo_panel,screen);
        target->FillGeometry(wordmark,white);
    }
    if(white)white->Release();
    if(screen)screen->Release();
    if(edge)edge->Release();
    if(wordmark)wordmark->Release();
    if(frame)frame->Release();
    return ready;
}

static bool draw_glyph(ID2D1RenderTarget *target,int size,COLORREF ink,const POINT *points,UINT count) {
    ID2D1SolidColorBrush *brush=nullptr;
    if(FAILED(target->CreateSolidColorBrush(color(ink),&brush)))return false;
    const float scale=size/24.0f;
    target->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale));
    D2D1_POINT_2F previous={};
    bool connected=false;
    for(UINT i=0;i<count;i++){
        if(points[i].x<0){connected=false;continue;}
        const auto next=D2D1::Point2F(static_cast<float>(points[i].x),static_cast<float>(points[i].y));
        if(connected)target->DrawLine(previous,next,brush,1.8f);
        previous=next;
        connected=true;
    }
    brush->Release();
    return true;
}

static bool draw_search(ID2D1RenderTarget *target,int size) {
    const D2D1_GRADIENT_STOP colors[]={{0,D2D1::ColorF(0x00a7e8)},{1,D2D1::ColorF(0x8c37e2)}};
    ID2D1GradientStopCollection *stops=nullptr;
    ID2D1LinearGradientBrush *brush=nullptr;
    if(FAILED(target->CreateGradientStopCollection(colors,ARRAYSIZE(colors),&stops)))return false;
    HRESULT result=target->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
        D2D1::Point2F(4,4),D2D1::Point2F(21,21)),stops,&brush);
    stops->Release();
    if(FAILED(result))return false;
    const float scale=size/24.0f;
    target->SetTransform(D2D1::Matrix3x2F::Scale(scale,scale));
    target->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(10,10),7,7),brush,1.9f);
    target->DrawLine(D2D1::Point2F(15,15),D2D1::Point2F(22,22),brush,2.3f);
    brush->Release();
    return true;
}

static HICON render_icon(int size,COLORREF ink,const POINT *points,UINT count,bool search) {
    if(size<=0||size>256||!load_factory())return nullptr;
    HRESULT apartment=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(apartment)&&apartment!=RPC_E_CHANGED_MODE)return nullptr;
    IWICImagingFactory *wic=nullptr;
    IWICBitmap *bitmap=nullptr;
    ID2D1RenderTarget *target=nullptr;
    HICON icon=nullptr;
    /* Use local GUIDs so the portable build keeps its existing import set. */
    static constexpr GUID pbgra={0x6fddc324,0x4e03,0x4bfe,{0xb1,0x85,0x3d,0x77,0x76,0x8d,0xc9,0x10}};
    const auto properties=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96.0f,96.0f);
    if(SUCCEEDED(CoCreateInstance(wic_factory_id,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)))&&
       SUCCEEDED(wic->CreateBitmap(size,size,pbgra,WICBitmapCacheOnLoad,&bitmap))&&
       SUCCEEDED(factory->CreateWicBitmapRenderTarget(bitmap,properties,&target))){
        target->BeginDraw();
        target->Clear(D2D1::ColorF(0,0.0f));
        const bool drawn=search?draw_search(target,size):(points?draw_glyph(target,size,ink,points,count):draw_logo(target,size));
        if(SUCCEEDED(target->EndDraw())&&drawn){
            BITMAPINFO info={};
            info.bmiHeader.biSize=sizeof(info.bmiHeader);
            info.bmiHeader.biWidth=size;
            info.bmiHeader.biHeight=-size;
            info.bmiHeader.biPlanes=1;
            info.bmiHeader.biBitCount=32;
            void *pixels=nullptr;
            BYTE empty_mask[8192]={};
            HBITMAP image=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
            HBITMAP mask=CreateBitmap(size,size,1,1,empty_mask);
            if(image&&mask&&SUCCEEDED(bitmap->CopyPixels(nullptr,size*4,size*size*4,static_cast<BYTE *>(pixels)))){
                ICONINFO data={TRUE,0,0,mask,image};
                icon=CreateIconIndirect(&data);
            }
            if(mask)DeleteObject(mask);
            if(image)DeleteObject(image);
        }
    }
    if(target)target->Release();
    if(bitmap)bitmap->Release();
    if(wic)wic->Release();
    if(SUCCEEDED(apartment))CoUninitialize();
    return icon;
}

HICON ui_d2d_icon(int size,COLORREF ink,const POINT *points,UINT count) {
    return render_icon(size,ink,points,count,false);
}

HBITMAP ui_load_bitmap_resource(HINSTANCE module,UINT id) {
    HRSRC resource=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
    if(!resource)return nullptr;
    HGLOBAL data=LoadResource(module,resource);
    auto *bytes=static_cast<BYTE *>(data?LockResource(data):nullptr);
    DWORD length=SizeofResource(module,resource);
    if(!bytes||!length)return nullptr;
    HRESULT apartment=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(apartment)&&apartment!=RPC_E_CHANGED_MODE)return nullptr;
    IWICImagingFactory *wic=nullptr;
    IWICStream *stream=nullptr;
    IWICBitmapDecoder *decoder=nullptr;
    IWICBitmapFrameDecode *frame=nullptr;
    IWICFormatConverter *converter=nullptr;
    HBITMAP result=nullptr;
    UINT width=0,height=0;
    static constexpr GUID bgr={0x6fddc324,0x4e03,0x4bfe,{0xb1,0x85,0x3d,0x77,0x76,0x8d,0xc9,0x0e}};
    if(SUCCEEDED(CoCreateInstance(wic_factory_id,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)))&&
       SUCCEEDED(wic->CreateStream(&stream))&&SUCCEEDED(stream->InitializeFromMemory(bytes,length))&&
       SUCCEEDED(wic->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnDemand,&decoder))&&
       SUCCEEDED(decoder->GetFrame(0,&frame))&&SUCCEEDED(frame->GetSize(&width,&height))&&
       width>0&&height>0&&width<=2048&&height<=2048&&
       SUCCEEDED(wic->CreateFormatConverter(&converter))&&
       SUCCEEDED(converter->Initialize(frame,bgr,WICBitmapDitherTypeNone,nullptr,0.0,WICBitmapPaletteTypeCustom))){
        BITMAPINFO info={};
        info.bmiHeader.biSize=sizeof(info.bmiHeader);
        info.bmiHeader.biWidth=static_cast<LONG>(width);
        info.bmiHeader.biHeight=-static_cast<LONG>(height);
        info.bmiHeader.biPlanes=1;
        info.bmiHeader.biBitCount=32;
        void *pixels=nullptr;
        result=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        if(result&&FAILED(converter->CopyPixels(nullptr,width*4,width*height*4,static_cast<BYTE *>(pixels)))){
            DeleteObject(result);
            result=nullptr;
        }
    }
    if(converter)converter->Release();
    if(frame)frame->Release();
    if(decoder)decoder->Release();
    if(stream)stream->Release();
    if(wic)wic->Release();
    if(SUCCEEDED(apartment))CoUninitialize();
    return result;
}

HICON ui_d2d_search_icon(int size) {
    return render_icon(size,0,nullptr,0,true);
}
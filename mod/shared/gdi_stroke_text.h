// Shared C/C++ GDI stroke text. Original approved paths, no installed/system font.
// Pixel height is a complete 8x16 cell, including bearings and descender space.
// Reads the DC text colour; 4x supersampling, slightly heavier round-capped strokes.
// The destination DC pen, clipping and current position remain untouched.
#pragma once
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#ifdef _MSC_VER
#pragma comment(lib, "msimg32.lib")
#endif
#include "gdi_stroke_paths.h"
static inline int N3StrokeWidth(int px) { return px > 1 ? (px+1)/2 : 1; }
static inline SIZE N3StrokeMeasure(int count, int px, int advance) {
    SIZE s = {count > 0 ? count * advance : 0, px}; return s;
}
// Only the frame-meter DIB uses per-pixel alpha; other GDI callers keep normal compositing.
static __declspec(thread) int n3_stroke_layered;
// The coverage (0-255 per pixel) of the texts drawn last, per thread: an overlay draws nearly the same labels every time, and the 4x supersampled
// lines are the slow part. The colour is not in it. A long or big text is drawn without being kept.
enum { N3STROKE_KEEP=64, N3STROKE_CHARS=64, N3STROKE_PIXELS=65536 };
typedef struct { unsigned char* a; int count,px,advance; unsigned stamp; char text[N3STROKE_CHARS]; } N3StrokeMask;
typedef struct { unsigned stamp; N3StrokeMask m[N3STROKE_KEEP]; } N3StrokeMasks;
static __declspec(thread) N3StrokeMasks* n3_stroke_masks;  // a pointer only: every thread of the game gets this storage
static inline int N3StrokeDraw(HDC dc,const char* text,int count,int px,int advance,unsigned char* out) {
    const int S=4,w=count*advance,h=px,sw=w*S,sh=h*S;
    HDC hi=CreateCompatibleDC(dc); if(!hi) return 0;
    BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=sw;bi.bmiHeader.biHeight=-sh;
    bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
    unsigned* high=NULL;
    HBITMAP hb=CreateDIBSection(hi,&bi,DIB_RGB_COLORS,(void**)&high,NULL,0);
    if(!hb) { DeleteDC(hi);return 0; }
    HGDIOBJ oh=SelectObject(hi,hb);
    memset(high,0,(size_t)sw*sh*4);
    int thick=(int)(px*1.24f*S/16.f+.5f);if(thick<3)thick=3;
    HPEN pen=CreatePen(PS_SOLID,thick,RGB(255,255,255));
    HGDIOBJ op=SelectObject(hi,pen);
    for(int i=0;i<count;++i) {
        unsigned char ch=(unsigned char)text[i];if(ch<32 || ch>126)ch='?';
        const N3StrokeGlyph g=n3_stroke_glyphs[ch-32];
        for(unsigned j=0;j<g.count;++j) {
            const N3StrokeSegment t=n3_stroke_segments[g.first+j];
            const int ax=i*advance*S+(int)((1.1f+5.8f*t.x0)*advance*S/8.f+.5f);
            const int ay=(int)((2.2f+10.f*t.y0)*px*S/16.f+.5f);
            const int bx=i*advance*S+(int)((1.1f+5.8f*t.x1)*advance*S/8.f+.5f);
            const int by=(int)((2.2f+10.f*t.y1)*px*S/16.f+.5f);
            MoveToEx(hi,ax,ay,NULL);LineTo(hi,bx,by);
        }
    }
    GdiFlush();
    for(int yy=0;yy<h;++yy)for(int xx=0;xx<w;++xx) {
        unsigned sum=0;
        for(int dy=0;dy<S;++dy)for(int dx=0;dx<S;++dx)sum+=high[(yy*S+dy)*sw+xx*S+dx]&255;
        out[yy*w+xx]=(unsigned char)((sum+8)/16);
    }
    SelectObject(hi,op);DeleteObject(pen);SelectObject(hi,oh);DeleteObject(hb);DeleteDC(hi);
    return 1;
}
// *own = 1: the caller frees it.
static inline unsigned char* N3StrokeCoverage(HDC dc,const char* text,int count,int px,int advance,int* own) {
    const size_t n=(size_t)count*advance*px;
    N3StrokeMask* v=NULL;
    *own=0;
    if(count<=N3STROKE_CHARS && n<=N3STROKE_PIXELS) {
        if(!n3_stroke_masks) n3_stroke_masks=(N3StrokeMasks*)calloc(1,sizeof(N3StrokeMasks));
        if(n3_stroke_masks) {
            N3StrokeMasks* c=n3_stroke_masks;
            v=&c->m[0];
            for(int i=0;i<N3STROKE_KEEP;++i) {
                N3StrokeMask* m=&c->m[i];
                if(m->a && m->count==count && m->px==px && m->advance==advance && !memcmp(m->text,text,(size_t)count)) { m->stamp=++c->stamp;return m->a; }
                if(m->stamp<v->stamp) v=m;
            }
        }
    }
    unsigned char* a=(unsigned char*)malloc(n);
    if(!a) return NULL;
    if(!N3StrokeDraw(dc,text,count,px,advance,a)) { free(a);return NULL; }
    if(!v) { *own=1;return a; }
    free(v->a);
    v->a=a;v->count=count;v->px=px;v->advance=advance;v->stamp=++n3_stroke_masks->stamp;
    memcpy(v->text,text,(size_t)count);
    return a;
}
static inline void N3StrokeText(HDC dc,int x,int y,const char* text,int count,int px,int advance) {
    if(!text || count<=0 || count>4096 || px<=0 || px>512 || advance<=0 || advance>512) return;
    const int w=count*advance,h=px;
    const COLORREF color=GetTextColor(dc);
    const unsigned rr=GetRValue(color),gg=GetGValue(color),bb=GetBValue(color);
    DIBSECTION dst={0};
    // Layered callers create top-down DIBs; GetObject normalizes biHeight to positive.
    const int direct=n3_stroke_layered && GetObject(GetCurrentObject(dc,OBJ_BITMAP),sizeof(dst),&dst)==sizeof(dst)
        && dst.dsBm.bmBits && dst.dsBm.bmBitsPixel==32;
    // The clip area once: asking Windows about every pixel (PtVisible) took half a core for the frame meter alone. Only a clip that is not one
    // rectangle still needs it.
    RECT clip={0};
    const int kind=direct?GetClipBox(dc,&clip):ERROR,each=direct && kind!=SIMPLEREGION;
    if(direct && kind==NULLREGION) return;
    int own=0;
    unsigned char* cover=N3StrokeCoverage(dc,text,count,px,advance,&own);
    if(!cover) return;
    HDC lo=NULL;HBITMAP lb=NULL;HGDIOBJ ol=NULL;unsigned* low=NULL;
    if(!direct) {
        BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;
        bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
        lo=CreateCompatibleDC(dc);
        lb=lo?CreateDIBSection(lo,&bi,DIB_RGB_COLORS,(void**)&low,NULL,0):NULL;
        if(!lb) { if(lo)DeleteDC(lo);if(own)free(cover);return; }
        ol=SelectObject(lo,lb);
    }
    GdiFlush();  // the caller's own fills and lines are in the picture before it is read
    for(int yy=0;yy<h;++yy)for(int xx=0;xx<w;++xx) {
        const unsigned a=cover[yy*w+xx];
        if(direct && !a) continue;
        const unsigned src=(a<<24)|(((rr*a+127)/255)<<16)|(((gg*a+127)/255)<<8)|((bb*a+127)/255);
        if(!direct) { low[yy*w+xx]=src;continue; }
        const int px0=x+xx,py0=y+yy;
        if(px0>=0 && px0<dst.dsBm.bmWidth && py0>=0 && py0<dst.dsBm.bmHeight
           && (each ? PtVisible(dc,px0,py0) : px0>=clip.left && px0<clip.right && py0>=clip.top && py0<clip.bottom)) {
            unsigned* d=(unsigned*)((char*)dst.dsBm.bmBits+py0*dst.dsBm.bmWidthBytes)+px0;
            unsigned v=*d,da=v>>24;
            if(!da) { // GDI fills have no alpha; reconstruct the established panel/key contract.
                const unsigned c=v&0xffffff;
                da=c==0xff00ff?0:c==0x10151e?115:255;
                v=((da<<24)|(((((v>>16)&255)*da+127)/255)<<16)|(((((v>>8)&255)*da+127)/255)<<8)|(((v&255)*da+127)/255));
            }
            unsigned out=0;
            for(int shift=0;shift<=24;shift+=8)out|=((((src>>shift)&255)+(((v>>shift)&255)*(255-a)+127)/255)<<shift);
            *d=out;
        }
    }
    if(!direct) {
        BLENDFUNCTION blend={AC_SRC_OVER,0,255,AC_SRC_ALPHA}; AlphaBlend(dc,x,y,w,h,lo,0,0,w,h,blend);
        SelectObject(lo,ol);DeleteObject(lb);DeleteDC(lo);
    }
    if(own) free(cover);
}
// Word-wrap within a caller-provided rectangle, including hard breaks and long words.
static inline void N3StrokeWrapped(HDC dc,const char* text,RECT r,int px,int advance) {
    if(!text || px<=0 || advance<=0 || r.right-r.left<advance) return;
    const int saved=SaveDC(dc); if(!saved) return;
    IntersectClipRect(dc,r.left,r.top,r.right,r.bottom);
    const int cols=(r.right-r.left)/advance;
    while(*text && r.top+px<=r.bottom) {
        int n=0,last=-1;
        while(text[n] && text[n]!='\n' && n<cols) { if(text[n]==' ') last=n; ++n; }
        int used=n;
        if(n==cols && text[n] && text[n]!='\n' && last>0) used=last;
        N3StrokeText(dc,r.left,r.top,text,used,px,advance);
        text+=used; while(*text==' ') ++text; if(*text=='\n') ++text;
        r.top+=px+2;
    }
    RestoreDC(dc,saved);
}
// Paint a color-key GDI scene into a per-pixel-alpha window. AA coverage must not
// be blended against magenta (otherwise color-key presentation leaves fringes).
// alpha = the whole window's constant opacity (N3StrokeWindow: 235). TASK #137007: the soul core overlay's opacity row.
static inline void N3StrokeWindowAlpha(HWND wnd,void (*paint)(HDC,int,int),BYTE alpha) {
    RECT r;GetClientRect(wnd,&r);const int w=r.right,h=r.bottom;if(w<=0||h<=0)return;
    HDC scr=GetDC(NULL),dc=CreateCompatibleDC(scr);BITMAPINFO bi={0};unsigned* bits=NULL;
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;
    bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
    HBITMAP bm=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    if(bm) {
        HGDIOBJ old=SelectObject(dc,bm);n3_stroke_layered=1;paint(dc,w,h);n3_stroke_layered=0;GdiFlush();
        for(size_t i=0;i<(size_t)w*h;++i)if(!(bits[i]>>24))bits[i]=(bits[i]&0xffffff)==0xff00ff?0:bits[i]|0xff000000;
        POINT origin={0,0};SIZE size={w,h};BLENDFUNCTION blend={AC_SRC_OVER,0,alpha,AC_SRC_ALPHA};
        UpdateLayeredWindow(wnd,scr,NULL,&size,dc,&origin,0,&blend,ULW_ALPHA);
        SelectObject(dc,old);DeleteObject(bm);
    }
    DeleteDC(dc);ReleaseDC(NULL,scr);
}
static inline void N3StrokeWindow(HWND wnd,void (*paint)(HDC,int,int)) { N3StrokeWindowAlpha(wnd,paint,235); }

/* Included after launcher state and BMP decoder. No third-party DLLs required. */
#include "C710_Alpha.h"
#ifdef C710_NATIVE_IMAGES
/* Bound temporary decoder allocations; each block stores its payload length. */
static size_t c710_decode_bytes;
#define C710_DECODE_CAP (8U*1024U*1024U)
typedef union { size_t n; double align; void *pointer_align; } C710DecodeHeader;
static void *C710DecodeAlloc(size_t n){C710DecodeHeader *p;if(n>C710_DECODE_CAP-c710_decode_bytes)return NULL;p=(C710DecodeHeader*)malloc(sizeof(*p)+n);if(!p)return NULL;p->n=n;c710_decode_bytes+=n;return p+1;}
static void C710DecodeFree(void *v){if(v){C710DecodeHeader *p=(C710DecodeHeader*)v-1;c710_decode_bytes-=p->n;free(p);}}
static void *C710DecodeRealloc(void *v,size_t n){C710DecodeHeader *p;void *q;size_t old;if(!v)return C710DecodeAlloc(n);if(!n){C710DecodeFree(v);return NULL;}p=(C710DecodeHeader*)v-1;old=p->n;if(n>old&&n-old>C710_DECODE_CAP-c710_decode_bytes)return NULL;q=realloc(p,sizeof(*p)+n);if(!q)return NULL;p=(C710DecodeHeader*)q;p->n=n;c710_decode_bytes=c710_decode_bytes-old+n;return p+1;}
#define STBI_MALLOC(n) C710DecodeAlloc(n)
#define STBI_REALLOC(p,n) C710DecodeRealloc(p,n)
#define STBI_FREE(p) C710DecodeFree(p)
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#define STBI_MAX_DIMENSIONS 640
#include "vendor/stb_image.h"
#endif
#define C710_ASSET_CAP (6U*1024U*1024U)
static HBITMAP C710Dib565(HDC dc,int w,int h,void **bits) {
    struct {BITMAPINFOHEADER h;DWORD masks[3];} bi;
    ZeroMemory(&bi,sizeof(bi));bi.h.biSize=sizeof(BITMAPINFOHEADER);bi.h.biWidth=w;bi.h.biHeight=h;
    bi.h.biPlanes=1;bi.h.biBitCount=16;bi.h.biCompression=BI_BITFIELDS;bi.h.biSizeImage=((w*2+3)&~3)*h;
    bi.masks[0]=0xf800;bi.masks[1]=0x07e0;bi.masks[2]=0x001f;
    return CreateDIBSection(dc,(BITMAPINFO*)&bi,DIB_RGB_COLORS,bits,NULL,0);
}
static void C710ForgetAlpha(HBITMAP bmp) {
    int i;for(i=0;i<32;i++)if(c710_alpha[i].bmp==bmp && bmp){
        c710_alpha_bytes-=c710_alpha[i].bytes;if(c710_alpha[i].a)HeapFree(GetProcessHeap(),0,c710_alpha[i].a);ZeroMemory(&c710_alpha[i],sizeof(c710_alpha[i]));return;
    }
}
static int C710FreeImageSlot(void){int i;for(i=0;i<32&&c710_alpha[i].bmp;i++);return i<32?i:-1;}
static int C710RegisterLegacy(HBITMAP bmp,void *bits,int w,int h,int stride){int i=C710FreeImageSlot();unsigned n=(unsigned)stride*h;if(i<0||n>C710_ASSET_CAP-c710_alpha_bytes)return 0;c710_alpha[i].bmp=bmp;c710_alpha[i].bits=bits;c710_alpha[i].w=w;c710_alpha[i].h=h;c710_alpha[i].stride=stride;c710_alpha[i].legacy=1;c710_alpha[i].bytes=n;c710_alpha_bytes+=n;return 1;}
static HBITMAP C710RgbaBitmap(LauncherState *st,const unsigned char *rgba,int w,int h) {
    int x,y,i,has=0,stride=(w*2+3)&~3;unsigned n,bytes;void *bits=NULL;HBITMAP bmp;unsigned char *alpha=NULL;
    if(w<1||h<1||w>640||h>640||(unsigned)w*h>307200)return NULL;
    n=(unsigned)w*h;for(i=0;i<(int)n;i++)if(rgba[i*4+3]!=255){has=1;break;}
    i=C710FreeImageSlot();bytes=(unsigned)stride*h+(has?n:0);if(i<0||bytes>C710_ASSET_CAP-c710_alpha_bytes)return NULL;if(has){alpha=HeapAlloc(GetProcessHeap(),0,n);if(!alpha)return NULL;}
    bmp=C710Dib565(st->hBackDC,w,h,&bits);
    if(!bmp||!bits){if(bmp)DeleteObject(bmp);if(alpha)HeapFree(GetProcessHeap(),0,alpha);return NULL;}
    for(y=0;y<h;y++){
        unsigned short *d=(unsigned short*)((unsigned char*)bits+(h-1-y)*stride);
        for(x=0;x<w;x++){const unsigned char *p=rgba+4*(y*w+x);d[x]=(unsigned short)BmpRGB565(p[0],p[1],p[2]);if(alpha)alpha[y*w+x]=p[3];}
    }
    /* Track opaque decoded images too: no magenta key is applied to native PNG/JPEG. */
    c710_alpha[i].bmp=bmp;c710_alpha[i].bits=bits;c710_alpha[i].a=alpha;c710_alpha[i].w=w;c710_alpha[i].h=h;c710_alpha[i].stride=stride;c710_alpha[i].bytes=bytes;c710_alpha_bytes+=bytes;
    return bmp;
}
static HBITMAP C710DecodeOther(LauncherState *st,const unsigned char *raw,DWORD size) {
    HBITMAP bmp=NULL;int w,h;unsigned char *rgba=NULL;
    /* C7A1: 4 magic, uint16 LE width/height, top-down straight RGBA8888. */
    if(size>=8&&!memcmp(raw,"C7A1",4)) {
        w=BmpU16(raw+4);h=BmpU16(raw+6);
        if(w>0&&h>0&&w<=640&&h<=640&&(unsigned)w*h<=307200&&size==8+4U*w*h) return C710RgbaBitmap(st,raw+8,w,h);
        return NULL;
    }
#ifdef C710_NATIVE_IMAGES
    {int channels; if(!stbi_info_from_memory(raw,(int)size,&w,&h,&channels)||w<1||h<1||w>640||h>640||(unsigned)w*h>307200)return NULL;
     rgba=stbi_load_from_memory(raw,(int)size,&w,&h,&channels,4);
     if(rgba){bmp=C710RgbaBitmap(st,rgba,w,h);stbi_image_free(rgba);}}
#else
    (void)rgba;
#endif
    return bmp;
}
/* Return -1 for a legacy bitmap, 0 on failure, 1 when composited. */
static int C710DrawAlpha(LauncherState *st,HDC dc,HBITMAP bmp,int x,int y,int w,int h,int use_key) {
    int i,xx,yy,l,t,r,b,sx,sy,region;RECT clip; C710AlphaAsset *a;unsigned xmap[SCREEN_W];
    if(!bmp)return -1;
    for(i=0;i<32&&c710_alpha[i].bmp!=bmp;i++){}
    if(i==32)return -1;
    a=&c710_alpha[i];
    if(a->legacy&&!use_key)return -1; /* fast GDI opaque path */
    if(!a->legacy&&!a->a)return -2; /* opaque native image, never key magenta */
    if(!st->back_pixels||dc!=st->hBackDC)return a->legacy?-1:0;
    l=x<0?0:x;t=y<0?0:y;r=x+w>SCREEN_W?SCREEN_W:x+w;b=y+h>SCREEN_H?SCREEN_H:y+h;
    region=GetClipBox(dc,&clip);if(region==NULLREGION)return 1;if(region!=ERROR){if(l<clip.left)l=clip.left;if(t<clip.top)t=clip.top;if(r>clip.right)r=clip.right;if(b>clip.bottom)b=clip.bottom;}
#ifndef _WIN32_WCE
    GdiFlush();
#endif
    if(l>=r||t>=b)return 1;
    /* Exact-size and legacy keyed images take the inexpensive one-tap path. */
    if(a->legacy || (a->w==w&&a->h==h)) {
        for(xx=l;xx<r;xx++)xmap[xx]=(unsigned)(xx-x)*a->w/w;
        for(yy=t;yy<b;yy++){
            unsigned short *d=(unsigned short*)st->back_pixels+(SCREEN_H-1-yy)*SCREEN_W;
            unsigned short *s;sy=(yy-y)*a->h/h;s=(unsigned short*)((unsigned char*)a->bits+(a->h-1-sy)*a->stride);
            for(xx=l;xx<r;xx++){sx=xmap[xx];if(a->legacy){if(s[sx]!=0xf81f)d[xx]=s[sx];}else d[xx]=C710Blend565(d[xx],s[sx],a->a[sy*a->w+sx]);}
        }
        return 1;
    }
    /* Four-tap premultiplied resampling prevents transparent-edge RGB bleed. */
    for(xx=l;xx<r;xx++)xmap[xx]=C710SampleCoord(xx-x,a->w,w);
    for(yy=t;yy<b;yy++){
        unsigned cy=C710SampleCoord(yy-y,a->h,h),fy=cy&15;int sy1;
        unsigned short *d=(unsigned short*)st->back_pixels+(SCREEN_H-1-yy)*SCREEN_W,*s0,*s1;
        sy=cy>>4;sy1=sy+1<a->h?sy+1:sy;s0=(unsigned short*)((unsigned char*)a->bits+(a->h-1-sy)*a->stride);s1=(unsigned short*)((unsigned char*)a->bits+(a->h-1-sy1)*a->stride);
        for(xx=l;xx<r;xx++){unsigned cx=xmap[xx];int sx1;unsigned short colors[4];unsigned char alpha[4];sx=cx>>4;sx1=sx+1<a->w?sx+1:sx;
            colors[0]=s0[sx];colors[1]=s0[sx1];colors[2]=s1[sx];colors[3]=s1[sx1];alpha[0]=a->a[sy*a->w+sx];alpha[1]=a->a[sy*a->w+sx1];alpha[2]=a->a[sy1*a->w+sx];alpha[3]=a->a[sy1*a->w+sx1];
            d[xx]=C710Bilinear565(d[xx],colors,alpha,cx&15,fy);
        }
    }
    return 1;
}

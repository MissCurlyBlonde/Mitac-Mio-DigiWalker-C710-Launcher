#ifndef C710_AUDIO_H
#define C710_AUDIO_H
/* In-process waveform volume. Windows preview is a sandbox and never changes
 * the host mixer. Keep the last nonzero stereo pair across mute and zero. */

/* C710_AUDIO_MATH_BEGIN */
static DWORD C710Peak(DWORD value, int stereo) {
    DWORD l=value&65535u,r=value>>16;
    return stereo && r>l ? r : l;
}
static int C710Percent(DWORD value,int stereo) {
    return (int)((C710Peak(value,stereo)*100u+32767u)/65535u);
}
static DWORD C710VolumePair(int percent,DWORD balance,int stereo) {
    DWORD peak=C710Peak(balance,stereo),level,l,r;
    if(percent<0)percent=0;
    if(percent>100)percent=100;
    level=((DWORD)percent*65535u+50u)/100u;
    if(!peak||!stereo)return level|(level<<16);
    /* 65535^2 + 32767 fits unsigned 32-bit on ARM. */
    l=((balance&65535u)*level+peak/2)/peak;
    r=((balance>>16)*level+peak/2)/peak;
    return l|(r<<16);
}
static int C710SliderPercent(int x) {
    if(x<=16)return 0;
    if(x>=135)return 100;
    return ((x-16)*100+59)/119;
}
/* C710_AUDIO_MATH_END */

static RECT C710VolumeRect(const LauncherState *st) {
    int y=st->active_theme==THEME_WIN8?st->taskbar_height:SCREEN_H-st->taskbar_height-108;
    RECT r={SCREEN_W-152,y,SCREEN_W,y+108};
    return r;
}
static void C710AudioInvalidate(LauncherState *st,HWND hwnd) {
    RECT r=C710VolumeRect(st);
    InvalidateRect(hwnd,&r,FALSE);
}
static void C710AudioRemember(LauncherState *st,DWORD pair) {
    st->audio_pair=pair;
    st->muted=!C710Peak(pair,st->audio_stereo);
    if(!st->muted)st->saved_volume=pair;
}
#ifdef _WIN32_WCE
/* Device zero is the endpoint used by MioUtility. Do not copy headset or
 * secondary device levels to the system profile. 'Mute' is a separate mask.
 * The OEM zero-level path clears OriVolume too. Retain the last nonzero
 * balance instead, so a later launcher session can undo explicit mute. */
static const TCHAR *const c710VolNames[]={_T("OriVolume"),_T("Volume"),_T("MRSMute")};
typedef struct {DWORD v[3];int exists[3];} C710VolProfile;
static int C710VolProfileRead(HKEY key,C710VolProfile *p) {
    int i;
    ZeroMemory(p,sizeof(*p));
    for(i=0;i<3;i++) {
        DWORD t=0,n=sizeof(DWORD);
        LONG rc=RegQueryValueEx(key,c710VolNames[i],NULL,&t,(LPBYTE)&p->v[i],&n);
        if(rc==ERROR_FILE_NOT_FOUND&&i!=1)continue;
        if(rc!=ERROR_SUCCESS||t!=REG_DWORD||n!=sizeof(DWORD))return 0;
        p->exists[i]=1;
    }
    return p->v[2]<=1;
}
static void C710VolRecover(LauncherState *st) {
    HKEY key;
    C710VolProfile p;
    if(st->audio_device||!st->muted)return;
    if(RegOpenKeyEx(HKEY_CURRENT_USER,_T("ControlPanel\\Volume"),0,0,&key)!=ERROR_SUCCESS)return;
    if(C710VolProfileRead(key,&p)&&p.v[2]==1&&p.v[1]==0&&C710Peak(p.v[0],st->audio_stereo))
        st->saved_volume=p.v[0];
    RegCloseKey(key);
}
static int C710VolCommit(const LauncherState *st) {
    HKEY key;
    C710VolProfile p;
    DWORD next[3];
    int i,changed=0,ok=0;
    if(st->audio_device)return 1;
    if(RegOpenKeyEx(HKEY_CURRENT_USER,_T("ControlPanel\\Volume"),0,0,&key)!=ERROR_SUCCESS)return 0;
    if(!C710VolProfileRead(key,&p))goto end;
    next[0]=st->saved_volume;
    next[1]=st->muted?0:st->audio_pair;
    next[2]=st->muted?1:0;
    for(i=0;i<3;i++){
        if(p.exists[i]&&p.v[i]==next[i])continue;
        if(RegSetValueEx(key,c710VolNames[i],0,REG_DWORD,(LPBYTE)&next[i],sizeof(DWORD))!=ERROR_SUCCESS) {
            /* Best effort recovery, only for values changed by this update. */
            while(--i>=0)if(changed&(1<<i)){
                if(p.exists[i])RegSetValueEx(key,c710VolNames[i],0,REG_DWORD,(LPBYTE)&p.v[i],sizeof(DWORD));
                else RegDeleteValue(key,c710VolNames[i]);
            }
            goto end;
        }
        changed|=1<<i;
    }
    ok=1;
end:
    RegCloseKey(key);
    return ok;
}
/* One UI thread, one volume flyout. Only commit the final slider position. */
static int c710VolUnsaved,c710VolDirty;
static DWORD c710VolDragOrigin;
static void C710VolFinish(LauncherState *st) {
    if(!c710VolDirty)return;
    c710VolDirty=0;
    if(st->muted&&c710VolDragOrigin)st->saved_volume=c710VolDragOrigin;
    c710VolUnsaved=!st->audio_ready||!C710VolCommit(st);
}
#endif

static int C710AudioProbe(LauncherState *st) {
#ifdef _WIN32_WCE
    /* Fixed-width WAVEOUTCAPSW layout (32 UTF-16 device name units). */
    typedef struct {
        WORD manufacturer,product;
        DWORD version;
        WCHAR name[32];
        DWORD formats;
        WORD channels,reserved;
        DWORD support;
    } C710WaveCaps;
    typedef UINT (WINAPI *NumFn)(void);
    typedef UINT (WINAPI *CapsFn)(UINT,C710WaveCaps *,UINT);
    HMODULE h;
    NumFn count;
    CapsFn caps;
    UINT i,n;
    DWORD pair=0;
    st->audio_ready=0;
    if(!st->audio_lib)st->audio_lib=LoadLibrary(_T("coredll.dll"));
    h=st->audio_lib;
    if(!h)return 0;
    count=(NumFn)GetProcAddress(h,_T("waveOutGetNumDevs"));
    caps=(CapsFn)GetProcAddress(h,_T("waveOutGetDevCapsW"));
    if(!caps)caps=(CapsFn)GetProcAddress(h,_T("waveOutGetDevCaps"));
    st->wave_get=(PFN_WAVE_GET)GetProcAddress(h,_T("waveOutGetVolume"));
    st->wave_set=(PFN_WAVE_SET)GetProcAddress(h,_T("waveOutSetVolume"));
    if(!st->wave_get||!st->wave_set)return 0;
    n=count?count():1;
    for(i=0;i<n&&i<32;i++){
        C710WaveCaps c;
        int stereo;
        ZeroMemory(&c,sizeof(c));
        if(caps&&caps(i,&c,sizeof(c))==0){
            if(!(c.support&4u))continue; /* WAVECAPS_VOLUME */
            stereo=(c.support&8u)!=0; /* WAVECAPS_LRVOLUME */
            if(st->wave_get(i,&pair)!=0)continue;
        }else{
            /* Reduced ROMs may omit the caps export. Never test by writing. */
            if(st->wave_get(i,&pair)!=0)continue;
            stereo=(pair>>16)!=0;
        }
        if(st->audio_device!=i)st->saved_volume=0;
        st->audio_device=i;
        st->audio_stereo=stereo;
        C710AudioRemember(st,pair);
        C710VolRecover(st);
        st->audio_ready=1;
        break;
    }
#else
    if(!st->audio_ready){
        st->audio_stereo=1;
        C710AudioRemember(st,0x80008000u);
        st->audio_ready=1;
    }
#endif
    st->audio_balance=st->saved_volume;
    return st->audio_ready;
}
static void C710AudioOpen(LauncherState *st,HWND hwnd) {
    st->menu_open=st->submenu_open=st->tray_open=st->start_pressed=0;
    st->audio_open=1;
    st->audio_drag=0;
    st->audio_pressed=0;
    C710AudioProbe(st);
    InvalidateRect(hwnd,NULL,FALSE);
}
static void C710AudioClose(LauncherState *st,HWND hwnd) {
#ifdef _WIN32_WCE
    C710VolFinish(st);
#endif
    st->audio_open=st->audio_drag=st->audio_pressed=0;
    if(GetCapture()==hwnd)ReleaseCapture();
    C710AudioInvalidate(st,hwnd);
}
static void C710AudioWrite(LauncherState *st,HWND hwnd,DWORD pair) {
    if(!st->audio_ready||pair==st->audio_pair)return;
#ifdef _WIN32_WCE
    if(st->wave_set(st->audio_device,pair)!=0||
       st->wave_get(st->audio_device,&pair)!=0){
        st->audio_ready=0;
        C710AudioInvalidate(st,hwnd);
        return;
    }
#endif
    C710AudioRemember(st,pair);
#ifdef _WIN32_WCE
    if(st->audio_drag)c710VolDirty=1;
    else c710VolUnsaved=!C710VolCommit(st);
#endif
    C710AudioInvalidate(st,hwnd);
}
static void C710AudioAdjust(LauncherState *st,HWND hwnd,int pct) {
    C710AudioWrite(st,hwnd,C710VolumePair(pct,st->audio_balance,st->audio_stereo));
}
static void ToggleMute(LauncherState *st,HWND hwnd) {
    if(!st->audio_open)C710AudioOpen(st,hwnd);
    if(st->audio_ready){
        if(!st->muted)C710AudioWrite(st,hwnd,0);
        else if(st->saved_volume)C710AudioWrite(st,hwnd,st->saved_volume);
        else C710AudioAdjust(st,hwnd,15);
    }
}
static void C710AudioRead(LauncherState *st,HWND hwnd) {
#ifdef _WIN32_WCE
    DWORD pair;
    if(!st->audio_open||!st->audio_ready||st->audio_drag)return;
    C710VolFinish(st);
    if(st->wave_get(st->audio_device,&pair)!=0) {
        st->audio_ready=0;
        C710AudioInvalidate(st,hwnd);
    }else if(pair!=st->audio_pair){
        C710AudioRemember(st,pair);
        C710VolRecover(st);
        st->audio_balance=st->saved_volume;
        C710AudioInvalidate(st,hwnd);
    }
#else
    (void)st;(void)hwnd;
#endif
}
static void C710AudioPaint(LauncherState *st,HDC dc) {
    RECT r=C710VolumeRect(st);
    int x=r.left,y=r.top,pct=C710Percent(st->audio_pair,st->audio_stereo);
    int dot=x+16+(119*pct+50)/100;
    TCHAR line[32];
    C710FlatRect(dc,x,y,152,108,RGB(14,48,105));
    C710FlatRect(dc,x+1,y+1,150,106,RGB(236,243,255));
    DrawMultiStopGradientRect(dc,x+1,y+1,150,20,RGB(55,123,220),RGB(20,83,196),RGB(17,63,149),1);
    SelectObject(dc,st->hUiFontBold);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
#ifdef _WIN32_WCE
    DrawEllipsizedText(dc,x+7,y+4,94,c710VolUnsaved?_T("Not saved"):_T("Volume"));
#else
    DrawEllipsizedText(dc,x+7,y+4,94,_T("Preview"));
#endif
    if(st->audio_ready){
        _sntprintf(line,31,_T("%d%%"),pct);line[31]=0;
        DrawEllipsizedText(dc,x+103,y+4,46,line);
        C710FlatRect(dc,x+16,y+33,120,6,RGB(163,181,212));
        C710FlatRect(dc,x+16,y+33,dot-x-15,6,RGB(24,92,195));
        C710FlatRect(dc,dot-8,y+26,16,20,RGB(35,70,122));
        C710FlatRect(dc,dot-7,y+27,14,18,RGB(249,252,255));
        C710FlatRect(dc,dot-1,y+31,2,10,RGB(35,70,122));
        CompactButton(dc,st,SplitRect(x+5,x+147,y+51,24,0,2),_T("- 5%"));
        CompactButton(dc,st,SplitRect(x+5,x+147,y+51,24,1,2),_T("+ 5%"));
        CompactButton(dc,st,SplitRect(x+5,x+147,y+78,24,0,2),st->muted?_T("Unmute"):_T("Mute"));
    }else{
        SelectObject(dc,st->hUiFont);SetTextColor(dc,RGB(16,39,69));
        DrawEllipsizedText(dc,x+8,y+30,136,_T("Volume unavailable"));
        DrawEllipsizedText(dc,x+8,y+50,136,_T("Check audio driver"));
        CompactButton(dc,st,SplitRect(x+5,x+147,y+78,24,0,2),_T("Retry"));
    }
    CompactButton(dc,st,SplitRect(x+5,x+147,y+78,24,1,2),_T("Close"));
}
static int C710AudioHit(int x,int y) {
    if(x<0||x>=152||y<0||y>=108)return 5;
    if(y>=22&&y<50&&x>=5&&x<147)return 1;
    if(x>=5&&x<147){
        if(y>=51&&y<75)return x<76?2:3;
        if(y>=78&&y<102)return x<76?4:5;
    }
    return 0;
}
static void C710AudioPointer(LauncherState *st,HWND hwnd,UINT msg,int x,int y) {
    RECT r=C710VolumeRect(st);
    int hit,pct=C710Percent(st->audio_pair,st->audio_stereo);
    x-=r.left;y-=r.top;
    hit=C710AudioHit(x,y);
    if(msg==WM_LBUTTONDOWN){
        st->audio_pressed=hit;
        st->audio_drag=hit==1&&st->audio_ready;
#ifdef _WIN32_WCE
        if(st->audio_drag)c710VolDragOrigin=st->saved_volume;
#endif
        SetCapture(hwnd);
    }
    if(st->audio_drag)C710AudioAdjust(st,hwnd,C710SliderPercent(x));
    if(msg==WM_LBUTTONUP){
        int pressed=st->audio_pressed;
#ifdef _WIN32_WCE
        if(c710VolDirty){C710VolFinish(st);C710AudioInvalidate(st,hwnd);}
#endif
        st->audio_drag=st->audio_pressed=0;
        if(GetCapture()==hwnd)ReleaseCapture();
        if(hit!=pressed)return;
        if(hit==5)C710AudioClose(st,hwnd);
        else if(hit==4){
            if(st->audio_ready)ToggleMute(st,hwnd);
            else C710AudioOpen(st,hwnd);
        }else if(hit==2||hit==3)C710AudioAdjust(st,hwnd,pct+(hit==2?-5:5));
    }
}
#endif

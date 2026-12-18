#ifndef C710_HANDHELD_H
#define C710_HANDHELD_H
/* One instance per launcher window. Touch lock only consumes input directed
   to this launcher. No global interception, power overrides or event waits. */

static struct {
    int page, pressed, original, level, pending, slide, remaining;
    DWORD since;
    TCHAR status[48], power[48], link[48];
} hh;
static void HhStatus(const TCHAR *s) {
    _tcsncpy(hh.status,s,47);hh.status[47]=0;
}
static void HhConnect(void) {
    C710PowerText(hh.power,48);
    C710UsbText(hh.link,48);
}
static void HhOpen(LauncherState *st,HWND wnd,int page) {
    ZeroMemory(&hh,sizeof(hh));
    st->task_overflow=st->tray_open=st->menu_open=st->submenu_open=0;
    st->desk_edit=st->start_pressed=0;
    hh.page=page;
    if(page==HH_LIGHT) {
        hh.original=hh.level=C710LightRead();
        HhStatus(hh.level?_T("Choose a level to preview"):_T("No verified backlight readback"));
    }else HhConnect();
    InvalidateRect(wnd,NULL,FALSE);
}
static int HhUndo(void) {
    if(!hh.pending)return 1;
    if(!C710LightPreview(hh.original))return 0;
    hh.level=hh.original;hh.pending=0;
    return 1;
}
static void HhDismiss(HWND wnd) {
    if(!HhUndo()){
        HhStatus(_T("Restore failed. Tap Undo to retry."));
        hh.remaining=0;
    }else hh.page=HH_NONE;
    hh.pressed=hh.slide=0;
    if(GetCapture()==wnd)ReleaseCapture();
    InvalidateRect(wnd,NULL,FALSE);
}
static void HhTry(int level) {
    if(level<1||level>8||!hh.original)return;
    if(!C710LightPreview(level)){
        HhStatus(_T("Could not verify light level"));
        return;
    }
    hh.level=level;hh.pending=level!=hh.original;
    hh.since=GetTickCount();hh.remaining=10;
    HhStatus(hh.pending?_T("Preview only"):_T("Original level restored"));
}
static void HhKeep(void) {
    int result;
    if(!hh.pending||!hh.remaining)return;
    if(!C710LightCommit(hh.level)){
        HhStatus(HhUndo()?_T("Could not save. Level restored."):_T("Save failed. Tap Undo to retry."));
        return;
    }
    result=C710PersistLight(hh.level);
    if(result<0){
        int regOk=C710LightRestoreReg();
        int lightOk=HhUndo();
        HhStatus(!regOk||!lightOk?_T("Check brightness in Mio Settings"):_T("File error. Level restored."));
        return;
    }
    hh.original=hh.level;hh.pending=0;
    HhStatus(result?_T("Saved to registry and Setting.dat"):_T("Registry only. File unchanged."));
}
static int HhHit(int page,int x,int y){
    if(x<34||x>=286||y<36||y>=204)return 20;
    if(page==HH_LIGHT){
        if(y>=84&&y<116&&x>=44&&x<276)return 1+(x-44)/29;
        if(y>=122&&y<150&&x>=44&&x<276)return 9+(x-44)/58;
        if(y>=163&&y<193&&x>=44&&x<276)return x<160?13:14;
    }else if(page==HH_USB&&x>=44&&x<276){
        if(y>=124&&y<154)return 15;
        if(y>=163&&y<193)return x<160?16:20;
    }
    return 0;
}
static void HhAction(LauncherState *st,HWND wnd,int action) {
    if(action==20)HhDismiss(wnd);
    else if(action==16){hh.page=0;OpenThemedModal(st,wnd,MODAL_SYS_STATUS);}
    else if(action==15){C710RequestSync(wnd);HhConnect();}
    else if(action==14){
        if(!hh.original)HhOpen(st,wnd,HH_LIGHT);
        else if(hh.pending&&!hh.remaining)hh.page=HH_NONE;
        else if(hh.pending)HhKeep();
        else HhDismiss(wnd);
    }else if(action==13)HhDismiss(wnd);
    else if(action>0&&action<=12){
        static const int presets[]={1,3,5,8};
        HhTry(action<=8?action:presets[action-9]);
    }
    InvalidateRect(wnd,NULL,FALSE);
}
static int HhExpired(DWORD now) {
    DWORD elapsed=now-hh.since;
    if(!hh.pending||!hh.remaining)return 0;
    if(elapsed<10000u){hh.remaining=10-(int)(elapsed/1000);return 0;}
    hh.remaining=0;
    HhStatus(HhUndo()?_T("Timed out. Level restored."):_T("Restore failed. Tap Undo to retry."));
    hh.pressed=0;
    return 1;
}
static int HhEvent(LauncherState *st,HWND wnd,UINT msg,WPARAM wp,LPARAM lp) {
    int x=(short)LOWORD(lp),y=(short)HIWORD(lp),hit;
    if(!hh.page)return 0;
    if(msg==WM_DESTROY||msg==WM_CLOSE){HhUndo();return 0;}
    if(msg==WM_CANCELMODE || (msg==WM_ACTIVATE&&LOWORD(wp)==WA_INACTIVE)){
        hh.pressed=hh.slide=0;
        if(hh.pending)HhDismiss(wnd);
        return 0;
    }
#ifdef WM_CAPTURECHANGED
    if(msg==WM_CAPTURECHANGED)hh.pressed=hh.slide=0;
#endif
    if(msg==WM_TIMER&&wp==TIMER_CLOCK_ID){
        if(hh.page==HH_USB)HhConnect();
        if(hh.pending||hh.page==HH_USB){
            HhExpired(GetTickCount());
            InvalidateRect(wnd,NULL,FALSE);
        }
        if(hh.page==HH_LOCK){
            SYSTEMTIME tm;GetLocalTime(&tm);
            if(tm.wMinute!=st->last_minute)HhConnect();
        }
        return 0;
    }
    if(msg==WM_KEYDOWN){
        if(wp==VK_ESCAPE&&hh.page!=HH_LOCK)HhDismiss(wnd);
        return 1;
    }
    if(msg==WM_KEYUP||msg==WM_CHAR||msg==WM_LBUTTONDBLCLK)return 1;
    if(msg!=WM_LBUTTONDOWN&&msg!=WM_LBUTTONUP&&msg!=WM_MOUSEMOVE)return 0;
    if(hh.page==HH_LOCK){
        if(msg==WM_LBUTTONDOWN&&x>=32&&x<94&&y>=145&&y<199){
            hh.slide=64;SetCapture(wnd);
        }
        if(hh.slide){
            int previous=hh.slide;
            if(y<122||y>=222)hh.slide=0;
            else hh.slide=x<64?64:x>256?256:x;
            if(hh.slide!=previous)InvalidateRect(wnd,NULL,FALSE);
        }
        if(msg==WM_LBUTTONUP){
            int unlock=hh.slide>=236;
            hh.slide=0;if(GetCapture()==wnd)ReleaseCapture();
            if(unlock)HhDismiss(wnd);
            InvalidateRect(wnd,NULL,FALSE);
        }
        return 1;
    }
    hit=HhHit(hh.page,x,y);
    if(msg==WM_LBUTTONDOWN){hh.pressed=hit;SetCapture(wnd);}
    if(msg==WM_LBUTTONUP){
        int pressed=hh.pressed;hh.pressed=0;
        if(GetCapture()==wnd)ReleaseCapture();
        if(!HhExpired(GetTickCount())&&hit==pressed)HhAction(st,wnd,hit);
        else InvalidateRect(wnd,NULL,FALSE);
    }
    return 1;
}
static void HhPaint(LauncherState *st,HDC dc){
    int i;TCHAR line[48];
    SetBkMode(dc,TRANSPARENT);SelectObject(dc,st->hUiFontBold);
    if(hh.page==HH_LOCK){
        SYSTEMTIME tm;int x=hh.slide?hh.slide:64;
        GetLocalTime(&tm);
        C710FlatRect(dc,0,0,320,240,RGB(7,20,37));
        SetTextColor(dc,RGB(130,206,255));
        DrawEllipsizedText(dc,40,36,240,_T("POCKET LOCK"));
        _sntprintf(line,47,_T("%02d:%02d     %02d/%02d/%04d"),tm.wHour,tm.wMinute,tm.wDay,tm.wMonth,tm.wYear);
        SetTextColor(dc,RGB(255,255,255));DrawEllipsizedText(dc,40,64,240,line);
        DrawEllipsizedText(dc,40,87,240,hh.power);
        C710FlatRect(dc,32,145,256,54,RGB(24,52,79));
        DrawEllipsizedText(dc,104,165,165,_T("Slide right to unlock"));
        C710FlatRect(dc,x-27,149,54,46,RGB(23,105,193));
        DrawEllipsizedText(dc,x-10,165,36,_T(">>"));
        return;
    }
    C710FlatRect(dc,34,36,252,168,RGB(17,58,125));
    C710FlatRect(dc,35,37,250,166,RGB(235,242,252));
    DrawMultiStopGradientRect(dc,35,37,250,26,RGB(55,123,220),RGB(20,83,196),RGB(17,63,149),1);
    SetTextColor(dc,RGB(255,255,255));
    DrawEllipsizedText(dc,45,43,228,hh.page==HH_LIGHT?_T("Screen brightness"):_T("USB and power"));
    SelectObject(dc,st->hUiFont);SetTextColor(dc,RGB(16,39,69));
    if(hh.page==HH_USB){
        DrawEllipsizedText(dc,45,70,230,hh.power);
        DrawEllipsizedText(dc,45,87,230,hh.link);
        DrawEllipsizedText(dc,45,104,230,_T("Link status does not verify file sync."));
        CompactButton(dc,st,SplitRect(44,276,124,30,0,1),_T("Request ActiveSync"));
        CompactButton(dc,st,SplitRect(44,276,163,30,0,2),_T("System tools"));
        CompactButton(dc,st,SplitRect(44,276,163,30,1,2),_T("Close"));
    }else{
        static const TCHAR *const quick[]={_T("Night"),_T("Indoor"),_T("Day"),_T("Sun")};
        if(hh.pending&&hh.remaining){
            _sntprintf(line,47,_T("Level %d of 8    Undo in %d s"),hh.level,hh.remaining);
            DrawEllipsizedText(dc,45,67,230,line);
        }else DrawEllipsizedText(dc,45,67,230,hh.status);
        for(i=0;i<8;i++){
            int x=44+i*29;
            C710FlatRect(dc,x,84,28,32,hh.level==i+1?RGB(24,93,187):RGB(201,215,234));
            SetTextColor(dc,hh.level==i+1?RGB(255,255,255):RGB(13,40,80));
            line[0]=(TCHAR)('1'+i);line[1]=0;
            DrawEllipsizedText(dc,x+10,93,16,line);
        }
        for(i=0;i<4;i++)CompactButton(dc,st,SplitRect(44,276,122,28,i,4),quick[i]);
        CompactButton(dc,st,SplitRect(44,276,163,30,0,2),hh.pending?_T("Undo"):_T("Cancel"));
        CompactButton(dc,st,SplitRect(44,276,163,30,1,2),!hh.original?_T("Retry"):hh.pending?(hh.remaining?_T("Keep"):_T("Close")):_T("Done"));
    }
}
#endif

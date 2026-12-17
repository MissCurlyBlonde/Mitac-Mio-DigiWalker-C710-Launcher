/* Task ownership: only non-detached programs started by the launcher are tracked.
   No forced process termination. The original Home button becomes Show Desktop. */
static int C710TaskIndex(LauncherState *st,HANDLE process){int i;for(i=0;i<st->task_count;i++)if(st->tasks[i].process==process)return i;return -1;}
static void C710RemoveTask(LauncherState *st,int i){HANDLE p;if(i<0||i>=st->task_count)return;p=st->tasks[i].process;if(st->child_process==p)st->child_process=NULL;if(p)CloseHandle(p);memmove(st->tasks+i,st->tasks+i+1,(st->task_count-i-1)*sizeof(C710Task));st->task_count--;ZeroMemory(st->tasks+st->task_count,sizeof(C710Task));if(st->task_page>=st->task_count)st->task_page=0;}
static int C710ReapTasks(LauncherState *st){int i,changed=0;for(i=st->task_count-1;i>=0;i--)if(st->tasks[i].process!=st->child_process&&WaitForSingleObject(st->tasks[i].process,0)==WAIT_OBJECT_0){C710RemoveTask(st,i);changed=1;}return changed;}
typedef struct {DWORD pid;HWND found;HWND visible;} C710FindWindow;
static BOOL CALLBACK C710EnumWindow(HWND h,LPARAM lp){C710FindWindow *f=(C710FindWindow*)lp;DWORD pid=0;GetWindowThreadProcessId(h,&pid);if(pid==f->pid){if(!f->found)f->found=h;if(IsWindowVisible(h)&&!f->visible)f->visible=h;}return TRUE;}
static HWND C710TaskWindow(C710Task *t){DWORD pid=0;C710FindWindow f;
    if(t->window&&IsWindow(t->window)){GetWindowThreadProcessId(t->window,&pid);if(pid==t->pid)return t->window;}
    ZeroMemory(&f,sizeof(f));f.pid=t->pid;EnumWindows(C710EnumWindow,(LPARAM)&f);t->window=f.visible?f.visible:f.found;return t->window;
}
static void C710ShowDesktop(LauncherState *st,HWND hwnd){int i=C710TaskIndex(st,st->child_process);HWND w=i>=0?C710TaskWindow(&st->tasks[i]):NULL;st->child_process=NULL;if(w)ShowWindow(w,SW_HIDE);st->child_terminating=0;st->suspended_for_child=0;st->menu_open=st->submenu_open=0;st->active_modal=MODAL_NONE;ShowWindow(hwnd,SW_SHOW);SetForegroundWindow(hwnd);InvalidateRect(hwnd,NULL,FALSE);SyncHomeTimer(st,hwnd);}
static int C710RestoreTask(LauncherState *st,HWND hwnd,int i){HWND w;if(i<0||i>=st->task_count)return 0;if(WaitForSingleObject(st->tasks[i].process,0)==WAIT_OBJECT_0){C710RemoveTask(st,i);InvalidateRect(hwnd,NULL,FALSE);return 0;}w=C710TaskWindow(&st->tasks[i]);if(!w){MessageBox(hwnd,_T("This program has no restorable top-level window yet."),_T("Running program"),MB_OK);return 0;}st->child_process=st->tasks[i].process;st->child_terminating=0;st->suspended_for_child=1;st->menu_open=st->submenu_open=0;st->active_modal=MODAL_NONE;SetWindowPos(hwnd,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
#ifdef _WIN32_WCE
    ShowWindow(w,SW_SHOW);
#else
    if(IsIconic(w))ShowWindow(w,SW_RESTORE);else ShowWindow(w,SW_SHOW);
#endif
    SetForegroundWindow(w);SyncHomeTimer(st,hwnd);return 1;}
static const TCHAR *C710BaseName(const TCHAR *p){const TCHAR *n=_tcsrchr(p,_T('\\'));return n?n+1:p;}

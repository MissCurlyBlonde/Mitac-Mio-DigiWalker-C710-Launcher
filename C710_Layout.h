#ifndef C710_LAYOUT_H
#define C710_LAYOUT_H
/* The taskbar height is the single persisted scale selector. Older themes
   snap to the nearest supported height. All rectangles are half-open. */
#define DEFAULT_TASKBAR_H 27
static int ClampTaskbarHeight(int h) {
    return h <= 0 ? DEFAULT_TASKBAR_H : h < 26 ? 24 : h < 29 ? 27 : 30;
}
static int C710StartW(int h) { return (98*h+15)/30; }
static int C710TrayW(int h) { return (93*h+15)/30; }
static int C710AppSize(int h) { return (20*h+14)/28; }
static int C710ScalePct(int h) { return (100*h+13)/27; }
#endif

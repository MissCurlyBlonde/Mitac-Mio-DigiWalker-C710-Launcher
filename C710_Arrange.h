#ifndef C710_ARRANGE_H
#define C710_ARRANGE_H
/* Row-major slots 0..19, -1 hidden. Legacy slots 0..14 keep their row and column.
   Items 0..7 are shortcuts. Items 8..10 are two-column widgets. */
#define C710_DESK_N 11
#define C710_DESK_COLS 5
#define C710_DESK_ROWS 4
#define C710_DESK_SLOTS (C710_DESK_COLS*C710_DESK_ROWS)
#define C710_CELL_W 64
#define C710_CELL_H 52

static unsigned C710DeskBits(int id,int slot){
    if(slot<0||slot>=C710_DESK_SLOTS||(id>=8&&slot%5==4))return 0;
    return (id>=8?3u:1u)<<slot;
}
static int C710DeskNearest(int id,int target,unsigned used){
    int s,best=-1,dist=C710_DESK_SLOTS;
    if(target<0||target>=C710_DESK_SLOTS)target=0;
    for(s=0;s<C710_DESK_SLOTS;s++){
        unsigned b=C710DeskBits(id,s);
        int dx=s%5-target%5,dy=s/5-target/5,d=(dx<0?-dx:dx)+(dy<0?-dy:dy);
        if(b&&!(b&used)&&d<dist){best=s;dist=d;}
    }
    return best;
}
/* Prioritize the drop, then reserve intact widgets before shortcuts.
   Within each group, only move displaced items. Equal-size drops swap.
   Commit only after every visible item fits. */
static int C710DeskPlace(int p[11],int moved,int target){
    int next[11],i,s,group,pass,first,end,old=-1;
    unsigned used=0;
    for(i=0;i<11;i++)next[i]=-1;
    if(moved>=0&&moved<11){
        used=C710DeskBits(moved,target);
        if(target< -1||(target>=0&&!used))return 0;
        old=p[moved];next[moved]=target;
    }
    for(group=0;group<2;group++){
        first=group?0:8;end=group?8:11;
        for(pass=0;pass<2;pass++)for(i=first;i<end;i++){
            unsigned b;
            if(i==moved||p[i]<0||next[i]>=0)continue;
            s=p[i];b=C710DeskBits(i,s);
            if(!b||(b&used)){
                if(!pass)continue;
                if(old>=0&&s==target&&((i>=8)==(moved>=8))&&
                    C710DeskBits(i,old)&&!(C710DeskBits(i,old)&used))s=old;
                else s=C710DeskNearest(i,s,used);
                if(s<0)return 0;
                b=C710DeskBits(i,s);
            }
            next[i]=s;used|=b;
        }
    }
    for(i=0;i<11;i++)p[i]=next[i];
    return 1;
}
static void C710DeskDefaults(int p[11],int widgets){
    int i;
    for(i=0;i<8;i++)p[i]=i;
    for(i=8;i<11;i++)p[i]=(widgets&(1<<(i-8)))?3+5*(i-8):-1;
    C710DeskPlace(p,-1,-1);
}
/* Right/bottom are exclusive. Leave the odd extra pixel below the grid. */
static int C710DeskOrigin(int top,int bottom){
    return top+(bottom-top-C710_DESK_ROWS*C710_CELL_H)/2;
}
static void C710DeskRect(int id,int slot,int top,int bottom,int r[4]){
    r[0]=(slot%5)*C710_CELL_W;
    r[1]=C710DeskOrigin(top,bottom)+(slot/5)*C710_CELL_H;
    r[2]=r[0]+(id>=8?2:1)*C710_CELL_W;
    r[3]=r[1]+C710_CELL_H;
}
static int C710DeskSlot(int id,int x,int y,int top,int bottom){
    int c;
    y-=C710DeskOrigin(top,bottom);
    if(x<0||x>=C710_CELL_W*C710_DESK_COLS||y<0||y>=C710_CELL_H*C710_DESK_ROWS)return -1;
    c=x/C710_CELL_W;
    if(id>=8&&c==4)c=3;
    return (y/C710_CELL_H)*5+c;
}
#endif

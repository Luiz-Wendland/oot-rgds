"""ROM-free first-run UI, matching the simplified SM64 layout.
Reference: sm64ex-bananaos 9eed9f31e732f7a97cab19e51ce6faf6c83171d5,
tools/firstboot_loading.c. Same 320x240 metrics, rounded cards, type
sizes and bar. Zelda cover on the upper panel when the lower panel is
confirmed visible, progress on the upper panel as a conservative fallback.
"""
from dataclasses import dataclass, replace
from functools import lru_cache
from prep_font import HEIGHT as FONT_H, WIDTHS, OFFSETS, ALPHA

WIDTH, HEIGHT = 320, 240
BG = (17, 23, 16)
PANEL = (26, 35, 25)
GOLD = (218, 190, 117)
MUTED = (169, 182, 163)
WHITE = (236, 233, 219)
GREEN = (145, 197, 135)
RED = (237, 148, 140)
LINE = (77, 82, 59)
INNER = (20, 28, 20)
TRACK = LINE
BUTTONS = ((20,170,136,32),(164,170,136,32))
BAR = (28,137,264,13)

@dataclass(frozen=True)
class State:
    step: int = 0
    detail: str = "Checking local files"
    done: int = 0
    total: int = 0
    unit: str = ""
    reused: tuple = ()
    ready: bool = False
    error: tuple = ()

    @property
    def percent(self):
        return min(100, max(0, self.done * 100 // self.total)) if self.total > 0 else None



def fit(rect):
    x,y,w,h = rect
    fw,fh = min(w,h*4//3),min(h,w*3//4)
    return x+(w-fw)//2,y+(h-fh)//2,fw,fh


def panel_rects(w,h,stack):
    """Top-left drawable coordinates; odd heights have no gap or overlap."""
    if w<=0 or h<=0:
        return ()
    if stack and h*4>=w*5:
        split=h//2
        return (fit((0,0,w,split)),fit((0,split,w,h-split)))
    return (fit((0,0,w,h)),)


def hit_button(x,y,rect):
    px,py,w,h=rect
    if not (w>0 and h>0 and px<=x<px+w and py<=y<py+h):
        return None
    lx,ly=(x-px)*WIDTH/w,(y-py)*HEIGHT/h
    for action,(bx,by,bw,bh) in zip(("retry","exit"),BUTTONS):
        if bx<=lx<bx+bw and by<=ly<by+bh:
            return action
    return None



_MARKS={
    "à":("a","grave"),"á":("a","acute"),"â":("a","circ"),"ã":("a","tilde"),
    "ç":("c","cedilla"),"é":("e","acute"),"ê":("e","circ"),"í":("i","acute"),
    "ó":("o","acute"),"ô":("o","circ"),"õ":("o","tilde"),"ú":("u","acute"),
}
def glyph(ch):
    base,mark=_MARKS.get(ch,(ch,""))
    return (ord(base)-32 if 32<=ord(base)<=126 else ord("?")-32,mark)

def width(text,scale=1):
    return sum(WIDTHS[glyph(ch)[0]] for ch in str(text))*scale

def accent_alpha(mark,index,w,x,y,a):
    # Same small Portuguese marks as Mario's firstboot glyph decoder.
    dx=x-w//2
    if mark=="acute" and index==ord("i")-32 and 2<=y<=4:a=0
    v=0
    if mark=="acute" and ((y==1 and dx==0) or (y==2 and dx==-1)):v=230
    elif mark=="grave" and ((y==1 and dx==-1) or (y==2 and dx==0)):v=230
    elif mark=="tilde" and ((y==1 and dx in (-2,-1,1)) or (y==2 and dx in (-2,0,1))):v=220
    elif mark=="circ" and ((y==1 and dx==0) or (y==2 and dx in (-1,1))):v=230
    elif mark=="cedilla" and ((y==11 and dx==0) or (y==12 and dx in (-1,0))):v=230
    return max(v,a)

def wrap(value,max_width):
    lines=[];line=""
    for word in str(value).split():
        if line and width(line+" "+word)>max_width:
            lines.append(line);line=""
        while width(word)>max_width:
            cut=1
            while cut<len(word) and width(word[:cut+1])<=max_width:cut+=1
            lines.append(word[:cut]);word=word[cut:]
        if word:line=(line+" "+word).strip()
    if line:lines.append(line)
    return lines or [""]

class Canvas:
    def __init__(self):
        self.data=bytearray(bytes((*BG,255))*(WIDTH*HEIGHT))
    def rect(self,x,y,w,h,color):
        x0,y0=max(0,x),max(0,y)
        x1,y1=min(WIDTH,x+w),min(HEIGHT,y+h)
        if x1<=x0 or y1<=y0:return
        row=bytes((*color,255))*(x1-x0)
        for py in range(y0,y1):
            pos=(py*WIDTH+x0)*4
            self.data[pos:pos+len(row)]=row
    def roundrect(self,x,y,w,h,r,color):
        for i in range(r):
            dx=0;dy=r-i-1
            while dx<r and (r-dx)**2+dy**2>r*r:dx+=1
            self.rect(x+dx,y+i,w-2*dx,1,color)
            self.rect(x+dx,y+h-i-1,w-2*dx,1,color)
        self.rect(x,y+r,w,h-2*r,color)
    def text(self,x,y,value,scale=1,color=WHITE,align="left"):
        value=str(value)
        if align=="center":x-=width(value,scale)//2
        elif align=="right":x-=width(value,scale)
        for ch in value:
            idx,mark=glyph(ch);w=WIDTHS[idx];off=OFFSETS[idx]
            for j in range(FONT_H):
                for i in range(w):
                    a=ALPHA[off+j*w+i]
                    if mark:a=accent_alpha(mark,idx,w,i,j,a)
                    if not a:continue
                    for dy in range(scale):
                        for dx in range(scale):
                            xx=x+i*scale+dx;yy=y+j*scale+dy
                            if not (0<=xx<WIDTH and 0<=yy<HEIGHT):continue
                            pos=(yy*WIDTH+xx)*4
                            for k in range(3):
                                self.data[pos+k]=(color[k]*a+self.data[pos+k]*(255-a)+127)//255
            x+=w*scale
    def centered_fit(self,y,value,color,max_width=260):
        self.text(160,y,value,2 if width(value,2)<=max_width else 1,color,"center")
    def triangle(self,cx,y,size,color):
        for row in range(size):
            half=row//2
            self.rect(cx-half,y+row,half*2+1,1,color)
    def finish(self):return bytes(self.data)

def base(c,edge):
    c.roundrect(10,10,300,220,8,PANEL)
    c.rect(20,10,280,2,edge)

def error_panel(state):
    c=Canvas();base(c,RED)
    title,first,second=state.error
    c.text(20,18,title,2 if width(title,2)<=280 else 1,RED)
    c.rect(20,48,280,1,LINE)
    for i,line in enumerate(wrap(first,280)[:3]):
        c.text(20,60+i*15,line,1,WHITE)
    for i,line in enumerate(wrap(second,280)[:3]):
        c.text(20,106+i*15,line,1,MUTED)
    c.text(20,151,"Fix the problem and try again.",1,MUTED)
    for (x,y,w,h),label,color,ink in zip(BUTTONS,("A Retry","B Back"),(GOLD,TRACK),(BG,WHITE)):
        c.roundrect(x,y,w,h,6,color)
        c.text(x+w//2,y+9,label,1,ink,"center")
    c.text(160,210,"Details in launch.log",1,MUTED,"center")
    return c.finish()

# Keep the public setup screen English; worker details and exact counters
# remain unchanged in launch.log. Unknown internal steps use safe labels.
_ACTIONS={
    "Checking local files":("Checking","local files"),
    "Checking local files and storage":("Checking","files and storage"),
    "Recovering interrupted preparation":("Recovering","game data"),
    "Verifying ROM cache":("Verifying","ROM cache"),
    "Verifying reconstructed assets":("Verifying","game data"),
    "Preparing missing or outdated game data":("Preparing","game data"),
    "Checking available SD card space":("Checking","SD card space"),
    "Verifying USA 1.0 ROM":("Verifying","USA 1.0 ROM"),
    "Reading verified ROM":("Reading","ROM"),
    "Decompressing ROM segments":("Decompressing","ROM segments"),
    "Saving verified ROM cache":("Saving","ROM cache"),
    "Preparing verified reconstruction recipe":("Preparing","game data"),
    "Reconstructing and checking assets":("Rebuilding","game assets"),
    "Saving verified game data":("Saving","game data"),
    "Finishing local preparation":("Finishing","preparation"),
}
def action(state):
    if state.ready:return ("Ready","Starting game")
    if state.detail in _ACTIONS:return _ACTIONS[state.detail]
    return (("Checking","files"),("Preparing","ROM"),
            ("Rebuilding","game data"),("Verifying","and saving"))[state.step]

@lru_cache(maxsize=2)
def cover_panel(ready=False):
    """Same cover layout as the pinned Mario, with Zelda identity."""
    c=Canvas();base(c,GOLD)
    c.roundrect(134,25,52,52,26,GOLD)
    c.triangle(160,31,12,BG)
    c.triangle(152,46,12,BG);c.triangle(168,46,12,BG)
    c.text(160,87,"OCARINA OF TIME",2,WHITE,"center")
    c.rect(43,122,234,1,LINE)
    c.centered_fit(139,"Ready" if ready else "First launch",GOLD)
    c.text(160,177,"Starting game..." if ready else "Follow progress below.",1,MUTED,"center")
    c.text(160,203,"Keep the device powered on.",1,MUTED,"center")
    return c.finish()


def progress_panel(state,activity,upper):
    if state.error:return error_panel(state)
    c=Canvas();base(c,GOLD)
    if upper:
        c.roundrect(21,20,30,30,15,GOLD)
        c.triangle(36,24,7,BG);c.triangle(32,32,7,BG);c.triangle(40,32,7,BG)
        c.text(61,22,"OCARINA OF TIME",2,WHITE)
    else:c.text(160,22,"Preparation",2,WHITE,"center")
    c.rect(20,55,280,1,LINE)
    c.roundrect(20,66,280,148,8,INNER)
    ink=GREEN if state.ready else WHITE
    first,second=action(state)
    c.centered_fit(77,first,ink)
    c.centered_fit(105,second,ink)
    x,y,w,h=BAR
    c.rect(x,y,w,h,TRACK)
    if state.ready:
        c.rect(x,y,w,h,GREEN)
        c.centered_fit(158,"Game data ready",GREEN,264)
    elif state.total:
        fill=w*max(0,min(state.done,state.total))//state.total
        c.rect(x,y,fill,h,GOLD)
        unit={"segments":"segments","blocks":"blocks"}.get(state.unit,state.unit)
        c.centered_fit(156,f"{state.done} of {state.total} {unit}",WHITE,264)
    else:
        n=w//5;p=(activity*5)%(2*(w-n))
        if p>w-n:p=2*(w-n)-p
        c.rect(x+p,y,n,h,GOLD)
        c.text(160,160,"Working...",1,MUTED,"center")
    if not state.ready:
        # Independent heartbeat, not a percentage. Even a measured
        # counter that pauses for a long operation keeps visible activity.
        if state.total:
            c.text(160,190,"Finishing this step..." if state.done==state.total
                   else "Working...",1,MUTED,"center")
        for dot in range(4):c.rect(144+dot*9,205,4,4,GOLD if dot==activity%4 else TRACK)
    return c.finish()

@lru_cache(maxsize=2)
def _panel(state,activity,upper):
    return progress_panel(state,activity,upper)

def top_panel(state,activity=0,elapsed=0):
    return _panel(state,0 if state.ready or state.error else activity,True)

def bottom_panel(state,elapsed=0,activity=0,single=False):
    return _panel(state,0 if state.ready or state.error else activity,single)

def panels(state,elapsed,activity,stack,lower_visible=None):
    # A stacked drawable alone does not prove the lower panel is lit.
    # Errors are deliberately available on both panels, including Retry/Back.
    if not stack:return (top_panel(state,activity),)
    upper=(cover_panel(state.ready) if lower_visible is True and not state.error
           else top_panel(state,activity))
    return (upper,bottom_panel(state,activity=activity))

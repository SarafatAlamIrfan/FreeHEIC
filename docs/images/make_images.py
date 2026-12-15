# Regenerates banner.png and before-after.png: pip install cairocffi; python docs/images/make_images.py
# (needs the Inter font installed)
import cairocffi as cairo, math, random
def rr(c,x,y,w,h,r):
    c.new_sub_path(); c.arc(x+w-r,y+r,r,-math.pi/2,0); c.arc(x+w-r,y+h-r,r,0,math.pi/2)
    c.arc(x+r,y+h-r,r,math.pi/2,math.pi); c.arc(x+r,y+r,r,math.pi,1.5*math.pi); c.close_path()
def hexc(h,a=1): h=h.lstrip('#'); return tuple(int(h[i:i+2],16)/255 for i in (0,2,4))+(a,)
def font(c,w='Inter',bold=False,size=20):
    c.select_font_face(w,cairo.FONT_SLANT_NORMAL,cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL); c.set_font_size(size)
SCENES=[("#7dd3fc","#e0f2fe","#fbbf24","#0f766e","#14b8a6","sea"),
        ("#fb923c","#fde68a","#fff7ed","#7c2d12","#c2410c","dunes"),
        ("#818cf8","#c7d2fe","#f8fafc","#1e3a8a","#334155","peaks"),
        ("#f472b6","#fbcfe8","#fde047","#166534","#22c55e","hills"),
        ("#0ea5e9","#bae6fd","#ffffff","#475569","#94a3b8","peaks"),
        ("#a78bfa","#fbcfe8","#fef08a","#0f766e","#2dd4bf","sea")]
def scene(c,x,y,w,h,s,seed):
    sky1,sky2,sun,far,near,kind=s; rnd=random.Random(seed)
    c.save(); rr(c,x,y,w,h,10); c.clip()
    g=cairo.LinearGradient(0,y,0,y+h); g.add_color_stop_rgba(0,*hexc(sky1)); g.add_color_stop_rgba(1,*hexc(sky2)); c.set_source(g); c.paint()
    c.set_source_rgba(*hexc(sun)); c.arc(x+w*rnd.uniform(.6,.8),y+h*.3,h*.11,0,2*math.pi); c.fill()
    for col,base,amp in ((far,.62,.28),(near,.78,.18)):
        c.set_source_rgba(*hexc(col)); c.move_to(x,y+h)
        n=6
        for i in range(n+1):
            px=x+w*i/n; py=y+h*(base-(amp*rnd.uniform(.2,1) if (kind=="peaks" or i%2) else amp*.2)) if kind!="sea" else y+h*(base+.03*math.sin(i))
            if kind in("dunes","hills"): c.line_to(px,py) if i==0 else c.curve_to(px-w/n/2,py-h*.08,px-w/n/2,py,px,py)
            else: c.line_to(px,py)
        c.line_to(x+w,y+h); c.close_path(); c.fill()
    c.restore()
W,H=1600,800
s=cairo.ImageSurface(cairo.FORMAT_ARGB32,W,H); c=cairo.Context(s)
g=cairo.LinearGradient(0,0,W,H); g.add_color_stop_rgba(0,*hexc("#0b3b4a")); g.add_color_stop_rgba(1,*hexc("#0e7490")); c.set_source(g); c.paint()
# soft circles
for (cx,cy,r,a) in ((1450,90,260,.07),(120,760,300,.06),(900,820,200,.05)):
    c.set_source_rgba(1,1,1,a); c.arc(cx,cy,r,0,2*math.pi); c.fill()
# icon
ix,iy,isz=110,110,120
c.set_source_rgba(1,1,1,1); rr(c,ix,iy,isz,isz,28); c.fill()
c.set_source_rgba(*hexc("#0e7490")); rr(c,ix+20,iy+28,80,64,8); c.fill()
c.set_source_rgba(*hexc("#fbbf24")); c.arc(ix+82,iy+46,8,0,2*math.pi); c.fill()
c.set_source_rgba(*hexc("#34d399")); c.move_to(ix+24,iy+88); c.line_to(ix+50,iy+54); c.line_to(ix+72,iy+88); c.close_path(); c.fill()
c.set_source_rgba(*hexc("#10b981")); c.move_to(ix+56,iy+88); c.line_to(ix+76,iy+64); c.line_to(ix+97,iy+88); c.close_path(); c.fill()
# title
font(c,'Inter Display',True,104); c.set_source_rgba(1,1,1,1); c.move_to(108,350); c.show_text("FreeHEIC")
font(c,'Inter',False,36); c.set_source_rgba(1,1,1,.92)
for i,l in enumerate(["See and open iPhone photos","on Windows. Free and open source."]): c.move_to(112,420+i*50); c.show_text(l)
# chips
font(c,'Inter',True,25)
for row,items in enumerate((["Thumbnails","Open in apps"],["Convert to JPG","HEVC video"])):
    x=112; y=540+row*72
    for t in items:
        tw=c.text_extents(t)[4]; c.set_source_rgba(1,1,1,.14); rr(c,x,y,tw+44,54,27); c.fill()
        c.set_source_rgba(1,1,1,1); c.move_to(x+22,y+36); c.show_text(t); x+=tw+60
# explorer window illustration
wx,wy,ww,wh=900,140,600,500
c.set_source_rgba(0,0,0,.25); rr(c,wx+10,wy+16,ww,wh,22); c.fill()
c.set_source_rgba(*hexc("#f8fafc")); rr(c,wx,wy,ww,wh,22); c.fill()
c.save(); rr(c,wx,wy,ww,wh,22); c.clip(); c.set_source_rgba(*hexc("#e2e8f0")); c.rectangle(wx,wy,ww,62); c.fill(); c.restore()
# Windows-style caption buttons: minimise, maximise, close
c.set_source_rgba(*hexc("#475569")); c.set_line_width(2)
bx=wx+ww-150
c.move_to(bx,wy+31); c.line_to(bx+16,wy+31); c.stroke()
c.rectangle(bx+50,wy+23,16,16); c.stroke()
c.move_to(bx+100,wy+23); c.line_to(bx+116,wy+39); c.move_to(bx+116,wy+23); c.line_to(bx+100,wy+39); c.stroke()
# folder glyph + breadcrumb
c.set_source_rgba(*hexc("#f59e0b")); rr(c,wx+28,wy+21,30,22,4); c.fill()
font(c,'Inter',True,22); c.set_source_rgba(*hexc("#334155")); c.move_to(wx+72,wy+39); c.show_text("Pictures  ›  iPhone")
tw,th=164,130; gx,gy=wx+30,wy+92
names=["IMG_0412.HEIC","IMG_0413.HEIC","IMG_0420.HEIC","IMG_0431.HEIC","IMG_0437.HEIC","IMG_0440.HEIC"]
for k in range(6):
    r_,c_=divmod(k,3); x0=gx+c_*(tw+24); y0=gy+r_*(th+80)
    scene(c,x0,y0,tw,th,SCENES[k],k*7+3)
    font(c,'Inter',False,19); c.set_source_rgba(*hexc("#334155"))
    t=names[k]; ex=c.text_extents(t); c.move_to(x0+(tw-ex[4])/2,y0+th+32); c.show_text(t)
s.write_to_png('docs/images/banner.png')

# ---- before / after ----
W,H=1600,560
s=cairo.ImageSurface(cairo.FORMAT_ARGB32,W,H); c=cairo.Context(s)
c.set_source_rgba(*hexc("#f8fafc")); c.paint()
def generic(x,y,w,h):
    c.set_source_rgba(*hexc("#e2e8f0")); rr(c,x,y,w,h,10); c.fill()
    fx,fy,fw,fh=x+w/2-34,y+h/2-44,68,88
    c.set_source_rgba(1,1,1,1); c.move_to(fx,fy); c.line_to(fx+fw-20,fy); c.line_to(fx+fw,fy+20); c.line_to(fx+fw,fy+fh); c.line_to(fx,fy+fh); c.close_path(); c.fill_preserve()
    c.set_source_rgba(*hexc("#94a3b8")); c.set_line_width(3); c.stroke()
    font(c,'Inter',True,15); c.set_source_rgba(*hexc("#64748b")); e=c.text_extents("HEIC"); c.move_to(fx+(fw-e[4])/2,fy+fh-14); c.show_text("HEIC")
def panel(x,title,sub,good):
    c.set_source_rgba(1,1,1,1); rr(c,x,40,720,480,24); c.fill()
    c.set_source_rgba(*hexc("#e2e8f0")); c.set_line_width(2); rr(c,x,40,720,480,24); c.stroke()
    font(c,'Inter Display',True,36); c.set_source_rgba(*hexc("#0f172a")); c.move_to(x+40,104); c.show_text(title)
    font(c,'Inter',False,22); c.set_source_rgba(*hexc("#64748b")); c.move_to(x+40,140); c.show_text(sub)
    for k in range(6):
        r_,c_=divmod(k,3); x0=x+40+c_*216; y0=180+r_*166
        if good: scene(c,x0,y0,196,130,SCENES[k],k*7+3)
        else: generic(x0,y0,196,130)
        font(c,'Inter',False,16); c.set_source_rgba(*hexc("#475569")); t=names[k]; e=c.text_extents(t); c.move_to(x0+(196-e[4])/2,y0+152); c.show_text(t)
panel(60,"Without FreeHEIC","Blank icons, “HEVC Video Extension is required”",False)
panel(820,"With FreeHEIC","Thumbnails, preview pane, opens in your apps",True)
# arrow
c.set_source_rgba(*hexc("#0e7490")); c.arc(800,280,30,0,2*math.pi); c.fill()
c.set_source_rgba(1,1,1,1); c.set_line_width(5); c.move_to(788,280); c.line_to(812,280); c.stroke(); c.move_to(802,268); c.line_to(814,280); c.line_to(802,292); c.stroke()
s.write_to_png('docs/images/before-after.png')

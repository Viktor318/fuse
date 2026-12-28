#!/usr/bin/env python3
"""Draws the icon of the iPad edition: python3 ios/icon/icon.py

Needs cairocffi, Pillow and the Inter font (SIL Open Font License).
"""
import math
from pathlib import Path

import cairocffi as c
from PIL import Image

N=1024
RB=[(0xe0,0x20,0x20),(0xf4,0xdd,0x1e),(0x22,0xc0,0x32),(0x1f,0xb9,0xe2)]
rgb=lambda h:tuple(v/255 for v in h)
def grad(x,y0,y1,a,b,x1=None):
    g=c.LinearGradient(x,y0,x1 if x1 is not None else x,y1);g.add_color_stop_rgb(0,*rgb(a));g.add_color_stop_rgb(1,*rgb(b));return g
def rr(k,x,y,w,h,r):
    k.new_sub_path();k.arc(x+w-r,y+r,r,-math.pi/2,0);k.arc(x+w-r,y+h-r,r,0,math.pi/2);k.arc(x+r,y+h-r,r,math.pi/2,math.pi);k.arc(x+r,y+r,r,math.pi,1.5*math.pi);k.close_path()
def text(k,s,x,y,size,col,anchor='l'):
    k.select_font_face('Inter',c.FONT_SLANT_NORMAL,c.FONT_WEIGHT_BOLD);k.set_font_size(size);e=k.text_extents(s)
    k.move_to(x-e[0]-(e[2] if anchor=='r' else e[2]/2 if anchor=='m' else 0),y);k.set_source_rgb(*rgb(col));k.show_text(s)
def key(k,x,y,w,h,r,d,main=None,ms=0,word=None,ws=0,sign=None):
    for i in range(6): rr(k,x+4+i*3,y+d+4+i*4,w,h,r);k.set_source_rgba(0,0,0,.10);k.fill()
    rr(k,x,y+d*.2,w,h+d*.8,r);k.set_source(grad(0,y+h-d,y+h+d,(0x2c,0x42,0x49),(0x1a,0x28,0x2d)));k.fill()
    rr(k,x,y,w,h,r);k.set_source(grad(0,y,y+h,(0x62,0x86,0x90),(0x44,0x61,0x69)));k.fill()
    lw=max(1.5,w*.012);rr(k,x+lw,y+lw,w-2*lw,h-2*lw,r-lw);k.set_line_width(lw);k.set_source_rgba(1,1,1,.22);k.stroke()
    if main: text(k,main,x+w*.11,y+h*.12+ms*.727,ms,(255,255,255))
    if word: text(k,word,x+w*.9,y+h*.88,ws,(255,255,255),'r')
def stripes(k,x,y0,y1,w,slant):
    for i,q in enumerate(RB):
        k.move_to(x+i*w+slant,y0);k.line_to(x+(i+1)*w+slant,y0);k.line_to(x+(i+1)*w,y1);k.line_to(x+i*w,y1);k.close_path();k.set_source_rgb(*rgb(q));k.fill()
def tilt(k,a): k.translate(512,512);k.rotate(math.radians(a));k.translate(-512,-512)
def new():
    s=c.ImageSurface(c.FORMAT_ARGB32,N,N);return s,c.Context(s)
def v2():      # one key
    s,k=new();k.set_source(grad(0,0,N,(0x2b,0x2e,0x34),(0x0d,0x0e,0x11)));k.paint();k.save();stripes(k,520,0,N,96,430);k.restore();tilt(k,-9)
    key(k,190,196,640,600,84,62,'F',400,'FUSE',148);return s

assets = Path(__file__).resolve().parent.parent / "App/Assets.xcassets"
surface = v2()  # has to be kept while its data is read
icon = Image.frombuffer("RGBA", (N, N), bytes(surface.get_data()), "raw",
                        "BGRA", 0, 1).convert("RGB")
icon.save(assets / "AppIcon.appiconset/icon.png")
icon.resize((216, 216), Image.LANCZOS).save(assets / "Logo.imageset/logo.png")

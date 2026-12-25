#include "../src/art.h"
#include <chrono>
#include <cstdio>
using namespace tmx::ui;
int main() { auto t=[]{return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}; double a=t(); Picture b=paint(Art::backdrop,1280,720,0.67f,1); double c=t(); Picture p=paint(Art::panel,900,680,1,3); double d=t(); Picture r=paint(Art::bar_red,520,60,1,2), h=paint(Art::head,700,120,1,4), k=paint(Art::bar_dark,300,50,1,5); printf("%f %f %f\n",c-a,d-c,t()-d);
 save_png(L"b.png",b); save_png(L"p.png",p,true); save_png(L"r.png",r,true); save_png(L"h.png",h,true); save_png(L"k.png",k,true); Picture i(256+128+64+48+32+16,256); int x=0; for(int s:{256,128,64,48,32,16}){ Picture q=icon_picture(s); for(int y=0;y<s;y++) for(int z=0;z<s;z++) i.row(y)[x+z]=q.row(y)[z]; x+=s; } save_png(L"i.png",i,true); }

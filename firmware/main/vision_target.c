#include "vision_target.h"
#include <stddef.h>
#define GRID 40
#define CELLS (GRID*GRID)
/* One AI task owns this scratch area; it is not reentrant. */
static uint8_t mask[CELLS];
static uint16_t queue[CELLS];
rg_visual_target_t rg_find_red(const uint8_t *rgb, unsigned w, unsigned h)
{
    rg_visual_target_t result={0};
    if(!rgb || w<GRID || h<GRID || w>4096 || h>4096) return result;
    for(unsigned y=0;y<GRID;y++) for(unsigned x=0;x<GRID;x++) {
        size_t i=2*((size_t)(y*h/GRID)*w+x*w/GRID);
        /* Camera and ESP-DL use native little-endian RGB565. */
        unsigned v=rgb[i]|((unsigned)rgb[i+1]<<8);
        unsigned r=((v>>11)&31)*255/31,g=((v>>5)&63)*255/63,b=(v&31)*255/31;
        mask[y*GRID+x]=(r>=90 && r>g*3/2+20 && r>b*3/2+20);
    }
    unsigned best=0,bx=0,by=0;
    for(unsigned i=0;i<CELLS;i++) if(mask[i]) {
        unsigned head=0,tail=0,sx=0,sy=0;
        queue[tail++]=(uint16_t)i;mask[i]=0;
        while(head<tail) {
            unsigned at=queue[head++],x=at%GRID,y=at/GRID;sx+=x;sy+=y;
            unsigned neighbors[4]={x?at-1:at,x+1<GRID?at+1:at,y?at-GRID:at,y+1<GRID?at+GRID:at};
            for(int k=0;k<4;k++) if(mask[neighbors[k]]) {
                mask[neighbors[k]]=0;queue[tail++]=(uint16_t)neighbors[k];
            }
        }
        if(tail>best){best=tail;bx=sx;by=sy;}
     }
    /*// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c 
    if(best>=12 && best<=CELLS*3/5){result.found=true;result.x=(int)(bx*1000/(best*GRID));result.y=(int)(by*1000/(best*GRID));result.area=(int)(best*1000/CELLS);}
    return result;
}

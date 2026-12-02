#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vision_target.h"
static uint8_t image[80*80*2];
static void red(int x0,int y0,int n) {for(int y=y0;y<y0+n;y++)for(int x=x0;x<x0+n;x++){image[2*(y*80+x)]=0;image[2*(y*80+x)+1]=0xf8;}}
int main(void){
 assert(!rg_find_red(NULL,80,80).found);
 assert(!rg_find_red(image,80,80).found);
 red(20,30,20);rg_visual_target_t t=rg_find_red(image,80,80);assert(t.found&&t.x==362&&t.y==487&&t.area==62);
 red(60,60,8);t=rg_find_red(image,80,80);assert(t.x==362); /* largest connected object */
 memset(image,0,sizeof(image));red(0,0,80);assert(!rg_find_red(image,80,80).found);
 for(int i=0;i<80*80;i++){image[2*i]=0xe0;image[2*i+1]=0x07;}assert(!rg_find_red(image,80,80).found);
 puts("PASS: RGB565 red region, centroid/area, largest blob, empty/green/occlusion rejection");
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c

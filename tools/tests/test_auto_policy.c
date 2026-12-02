#include <assert.h>
#include <stdio.h>
#include "auto_photo_policy.h"
int main(void) {
 assert(!rg_auto_photo_due(false,0,0));
 assert(rg_auto_photo_due(true,0,0));
 int64_t completed=2000000;
 int64_t next=completed+RG_AUTO_PHOTO_INTERVAL_US;
 for (int64_t t=completed;t<next;t+=1000) assert(!rg_auto_photo_due(true,t,next));
 assert(rg_auto_photo_due(true,next,next));
 assert(!rg_auto_photo_due(false,next,next));
 assert(rg_auto_photo_due(true,next+100000000,next));
 puts("PASS: first detection, cooldown, boundary, absence, reappearance");
}
// Module: Hardware Integration & Vision System | Author: Alesar Alkateb
اليسار c++ و c

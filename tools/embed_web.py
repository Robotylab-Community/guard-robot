from pathlib import Path
import gzip, sys, json
root,out=map(Path,sys.argv[1:])
mimes={'.html':'text/html; charset=utf-8','.js':'application/javascript; charset=utf-8','.css':'text/css; charset=utf-8'}
files=sorted(p for p in root.iterdir() if p.suffix in mimes)
lines=['#include "web_assets.h"','#include <string.h>']
for i,p in enumerate(files):
 data=gzip.compress(p.read_bytes(),mtime=0)
 lines.append(f'static const unsigned char asset_{i}[]={{'+','.join(map(str,data))+'};')
lines.append('static const rg_asset_t assets[]={')
for i,p in enumerate(files):lines.append('{'+json.dumps('/'+p.name)+','+json.dumps(mimes[p.suffix])+f',asset_{i},sizeof(asset_{i})'+'},')
lines+=['};','const rg_asset_t *rg_asset_find(const char *path){for(size_t i=0;i<sizeof(assets)/sizeof(assets[0]);i++)if(!strcmp(path,assets[i].path))return &assets[i];return NULL;}']
out.write_text('\n'.join(lines))

# Module: Hardware Integration & Vision System | Author: Alesar Alkateb

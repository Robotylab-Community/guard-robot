"""Run once before build. Keep this header unchanged across wireless updates."""
from pathlib import Path
import secrets
p=Path(__file__).resolve().parents[1]/'firmware'/'main'/'robot_access.h'
if p.exists():
    print('Existing access key retained. Read main/robot_access.h locally to retrieve it.')
else:
    key=secrets.token_hex(24)
    p.write_text('#pragma once\n#define ROBOT_ACCESS_KEY "'+key+'"\n')
    print('Robot control / OTA key. Save this locally, do not share it:')
    print(key)
print('Do not regenerate the key when building your next OTA update.')

# Module: Hardware Integration & Vision System | Author: Alesar Alkateb

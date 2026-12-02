from pathlib import Path
import struct
root=Path(__file__).resolve().parents[1]
p=root/'firmware'/'build'/'robotguard_web_ota.bin'
data=p.read_bytes()
assert 288<=len(data)<=0x5e0000, 'Application does not fit BOTH OTA slots'
assert data[0]==0xe9, 'Not an ESP app image'
# esp_app_desc begins after image header (24) and segment header (8).
assert struct.unpack_from('<I',data,32)[0]==0xabcd5432, 'App descriptor missing'
name=data[80:112].split(b'\0')[0]
assert name==b'robotguard_web_ota', 'Wrong application project'
print('Ready for OTA upload:',p.name,'bytes:',len(data))
print('Upload this .bin only, not bootloader, partition table, ZIP or merged image.')

#Module: Hardware Integration & Vision System | Author: Alesar Alkateb

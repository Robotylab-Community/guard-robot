"""Write local Wi-Fi settings safely. Run before the first idf.py build."""
from pathlib import Path
import getpass
import json

def c_string(value):
    # Encode each UTF-8 byte separately: safe for quotes, slashes and non-ASCII.
    return '"' + ''.join('\\%03o' % b for b in value.encode('utf-8')) + '"'

def main():
    print('Robot Guard camera - Wi-Fi setup (2.4 GHz network)')
    ssid = input('Wi-Fi name (SSID): ')
    password = getpass.getpass('Wi-Fi password (hidden while typing): ')
    if not 1 <= len(ssid.encode('utf-8')) <= 32:
        raise ValueError('Wi-Fi name must be 1 to 32 UTF-8 bytes.')
    if password and not 8 <= len(password.encode('utf-8')) <= 63:
        raise ValueError('Use an 8 to 63 byte password, or blank for an open network.')
    root = Path(__file__).resolve().parents[1] / 'firmware'
    header = root / 'components/imx_wifi/include/wifi_credentials.h'
    if header.exists():
        if input('Replace existing local Wi-Fi settings? [y/N]: ').lower() != 'y':
            print('Unchanged.'); return
    header.write_text('#pragma once\n#define WIFI_STA_SSID '+c_string(ssid)+'\n#define WIFI_STA_PASSWORD '+c_string(password)+'\n', encoding='ascii')
    print('Wi-Fi settings saved locally. Password was not printed.')
    if (root / 'build').exists():
        print('Run idf.py fullclean before rebuilding because credentials changed.')
    print('Next: idf.py build')

if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, KeyboardInterrupt) as error:
        print('Setup stopped:', error)
        raise SystemExit(1)


# Module: Hardware Integration & Vision System | Author: Alesar Alkateb

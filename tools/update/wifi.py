#!/usr/bin/env python3
"""Prepare a private Pi 4B DATA volume from locally installed radio files."""
import argparse
import getpass
import hashlib
import os
from pathlib import Path
import subprocess


def configuration(ssid, password, country):
    encoded = ssid.encode('utf8')
    if not 1 <= len(encoded) <= 32 or not 8 <= len(password) <= 63 or any(ord(c) < 32 or ord(c) > 126 for c in password):
        raise ValueError('SSID must be 1..32 bytes; WPA passphrase must be 8..63 printable ASCII characters')
    country = country.upper()
    if len(country) != 2 or not country.isascii() or not country.isalpha():
        raise ValueError('Supply the actual two-letter regulatory country code')
    psk = hashlib.pbkdf2_hmac('sha1', password.encode('ascii'), encoded, 4096, 32).hex()
    return f'country={country}\nupdate_config=0\nnetwork={{\n ssid={encoded.hex()}\n psk={psk}\n key_mgmt=WPA-PSK\n}}\n'


def local_files(directory):
    prefix = 'brcmfmac43455-sdio'
    for suffix, source, maximum in (
        ('bin', 'bin', 2 * 1024 * 1024),
        ('txt', 'raspberrypi,4-model-b.txt', 8184),
        ('clm_blob', 'clm_blob', 256 * 1024),
    ):
        path = directory / f'{prefix}.{source}'
        if path.is_file():
            data = path.read_bytes()
        else:
            compressed = Path(str(path) + '.zst')
            if not compressed.is_file():
                raise FileNotFoundError(f'Missing {path} or {compressed}')
            data = subprocess.check_output(['zstd', '-dc', '--', str(compressed.resolve())])
        if not 0 < len(data) <= maximum:
            raise ValueError(f'Invalid size for {path}')
        yield f'{prefix}.{suffix}', data


def prepare(destination, directory, config):
    firmware = destination / 'FIRMWARE'
    if not destination.is_dir() or firmware.is_symlink():
        raise ValueError('Use a mounted private DATA volume')
    files = [(firmware / name, data) for name, data in local_files(directory)]
    files.append((destination / 'wpa_supplicant.conf', config.encode('ascii')))
    firmware.mkdir(exist_ok=True)
    created = []
    try:
        for path, data in files:
            fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            created.append(path)
            with os.fdopen(fd, 'wb') as output:
                output.write(data)
                output.flush()
                os.fsync(output.fileno())
    except BaseException:
        for path in reversed(created):
            path.unlink(missing_ok=True)
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path, help='private mounted DATA volume')
    parser.add_argument('--firmware-dir', type=Path, default=Path('/lib/firmware/brcm'))
    parser.add_argument('--ssid', required=True)
    parser.add_argument('--country', required=True)
    parser.add_argument('--password-file', type=Path)
    args = parser.parse_args()
    password = (args.password_file.read_text().rstrip('\r\n') if args.password_file
                else getpass.getpass('WPA2 passphrase: '))
    prepare(args.destination, args.firmware_dir, configuration(args.ssid, password, args.country))
    print('Private Pi 4B station prepared. Keep the DATA volume and its PSK private.')


if __name__ == '__main__':
    main()

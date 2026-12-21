"""Test local-only station provisioning with synthetic data."""
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tools/update'))
import wifi

with tempfile.TemporaryDirectory() as temp:
    volume = Path(temp)
    src = volume / 'source'
    src.mkdir()
    for suffix in ('bin', 'raspberrypi,4-model-b.txt', 'clm_blob'):
        (src / ('brcmfmac43455-sdio.' + suffix)).write_bytes(b'test=1')
    config = wifi.configuration('Test', 'sample-only', 'jp')
    assert 'sample-only' not in config
    private = volume / 'wpa_supplicant.conf'
    private.write_text('existing')
    try:
        wifi.prepare(volume, src, config)
    except FileExistsError:
        pass
    else:
        raise AssertionError('existing credentials overwritten')
    assert private.read_text() == 'existing' and not list((volume / 'FIRMWARE').iterdir())
    private.unlink()
    wifi.prepare(volume, src, config)
    assert private.read_text() == config and private.stat().st_mode & 0o077 == 0
    assert len(list((volume / 'FIRMWARE').iterdir())) == 3
for script in ('scripts/build-firmware.sh', 'scripts/build-firmware-pi5.sh', 'firmware/update-libs.mk', 'scripts/apply-circle-common.sh'):
    assert 'addon/wlan' not in (root / script).read_text()
assert 'wifi.py' not in (root / 'scripts/prepare-sd.sh').read_text()
print('Local station provisioning, rollback and build separation passed')

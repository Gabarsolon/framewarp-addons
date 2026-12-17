"""Package the release: loader, core, install notes. No NVIDIA file goes in."""
from pathlib import Path
import hashlib
import zipfile

project = Path(__file__).resolve().parents[1]
version = '0.1.0'
build = project / 'build/release'
loader, core = build / 'ds2fw.addon64', build / 'ds2fw_core.dll'
for binary in (loader, core):
    data = binary.read_bytes()
    for runtime in [b'ucrtbased', b'vcruntime140d', b'msvcp140d']:
        assert runtime not in data.lower(), (binary.name, runtime)
files = {
    'ds2fw.addon64': loader,
    'ds2fw_core.dll': core,
    'INSTALL.txt': project / 'INSTALL.txt',
    'README.md': project / 'README.md',
    'LICENSE': project.parent / 'LICENSE',
}
out = build / version
out.mkdir(exist_ok=True)
archive = out / f'DS2FrameWarp-{version}.zip'
with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as package:
    for name, path in files.items():
        package.write(path, name)
with zipfile.ZipFile(archive) as package:
    assert set(package.namelist()) == set(files)
    assert not [n for n in package.namelist() if n.lower().startswith(('nvngx', 'sl.'))]
for binary in (loader, core):
    (out / binary.name).write_bytes(binary.read_bytes())
artifacts = [archive, out / 'ds2fw.addon64', out / 'ds2fw_core.dll']
(out / 'SHA256SUMS.txt').write_text(
    ''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()} *{p.name}\n' for p in artifacts), encoding='ascii')
print(*artifacts, sep='\n')

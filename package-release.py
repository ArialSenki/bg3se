"""Validate the local x64 pair and stage both ZIP layouts without loading either DLL."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parent


def read_pe(image):
    """Read PE32+ exports and resources directly from the bytes going into the ZIP."""
    def fields(fmt, at):
        return struct.unpack_from('<' + fmt, image, at)

    def word(at):
        return fields('H', at)[0]

    def dword(at):
        return fields('I', at)[0]

    pe = dword(60)
    if (image[:2] != b'MZ' or image[pe:pe+4] != b'PE\0\0'
            or word(pe+4) != 0x8664 or word(pe+24) != 0x20b or not word(pe+22) & 0x2000):
        raise ValueError('Expected a Windows x64 DLL')
    table = pe + 24 + word(pe+20)
    sections = [fields('III', table + 40*i + 12) for i in range(word(pe+6))]

    def offset(rva):
        for addr, size, start in sections:
            if addr <= rva < addr + size:
                return start + rva - addr
        raise ValueError('Invalid PE section offset')

    directories = pe + 24 + 112
    exports = {}
    base, slots, count, funcs, strings, indexes = fields('6I', offset(dword(directories)) + 16)
    for i in range(count):
        index = word(offset(indexes) + 2*i)
        if index >= slots or not dword(offset(funcs) + 4*index):
            raise ValueError('Missing exported function')
        start = offset(dword(offset(strings) + 4*i))
        name = image[start:image.index(b'\0', start)].decode('ascii')
        exports[name] = base + index
    if len(exports) != count or count != sum(bool(dword(offset(funcs) + 4*i)) for i in range(slots)):
        raise ValueError('Duplicate or unnamed exports')

    resources = {}
    root = offset(dword(directories + 16))

    def visit(path, pos):
        if len(path) > 2:
            raise ValueError('Invalid resource hierarchy')
        for i in range(sum(fields('HH', pos + 12))):
            key, child = fields('II', pos + 16 + 8*i)
            if key & 0x80000000:
                p = root + (key & 0x7fffffff)
                key = image[p+2:p+2+2*word(p)].decode('utf-16le')
            if child & 0x80000000:
                visit(path + (key,), root + (child & 0x7fffffff))
            else:
                rva, size = fields('II', root + child)
                start = offset(rva)
                if start + size > len(image) or path in resources:
                    raise ValueError('Invalid or ambiguous resource')
                resources[path] = image[start:start+size]

    visit((), root)
    version, = (data for (kind, _), data in resources.items() if kind == 16)
    key = 'ProductVersion\0'.encode('utf-16le')
    start = (version.index(key) + len(key) + 3) & ~3
    product = version[start:].decode('utf-16le').split('\0', 1)[0]
    return product, exports, resources


def validate_dll(image, project, rc_file):
    directory = ROOT / project
    rc = (directory / rc_file).read_text(encoding='utf-16')
    expected, = re.findall(r'VALUE\s+"ProductVersion",\s*"([A-Za-z0-9._-]+)"', rc)
    version, exports, resources = read_pe(image)
    if version != expected:
        raise ValueError(f'{project} has Product version {version!r}, expected {expected!r}')
    spec = (directory / 'Exports.def').read_text(encoding='utf-8')
    symbols = {k: int(v) for k, v in re.findall(r'^\s*(\w+)\s*=\s*\w+\s+@(\d+)', spec, re.M)}
    if project == 'BG3Updater':
        # This one uses __declspec(dllexport) rather than the module definition file.
        symbols['SEUpdaterTakeGraphicsStartup'] = 2
    if exports != symbols:
        raise ValueError(f'{project} export names or ordinals differ from the expected API')
    if project == 'BG3Extender':
        if resources['SCRIPT_EXTENDER', 107] != (directory / 'GameHooks/BinaryMappings.xml').read_bytes():
            raise ValueError('Outdated BinaryMappings.xml')
        data = resources['SCRIPT_EXTENDER', 101]
        scripts = directory / 'LuaScripts'
        files = {f.relative_to(scripts).as_posix(): f.read_bytes() for f in scripts.rglob('*.lua')}
        pos = 0
        while pos < len(data):
            n, size = struct.unpack_from('<II', data, pos)
            pos += 8
            name = data[pos:pos+n].decode('utf-8')
            pos += n
            if files.pop(name, None) != data[pos:pos+size]:
                raise ValueError(f'Unexpected, duplicate or outdated Lua file {name}')
            pos += size
        if files or pos != len(data):
            raise ValueError('Incomplete Lua bundle')
    return version


def make_archive(folder, name, dlls, info, mo2):
    prefix = 'Root/bin/' if mo2 else 'bin/'
    how = ('MO2 Revamped: install as a root mod. Check both DLLs in Root/bin.' if mo2 else
           'Manual: copy both DLLs from bin into the game bin directory.')
    contents = {prefix + k: v for k, v in dlls.items()}
    sums = ''.join(f'{hashlib.sha256(data).hexdigest()}  {path}\n' for path, data in contents.items())
    contents['SHA256SUMS.txt'] = sums.encode()
    contents['README.txt'] = (info + how + '\n').encode()
    for doc in ('LICENSE', 'NOTICE.txt', 'THIRD-PARTY-NOTICES.txt', 'CHANGELOG.md'):
        contents['LICENSE.txt' if doc == 'LICENSE' else doc] = (ROOT / doc).read_bytes()

    archive = folder / (name + ('-MO2.zip' if mo2 else '.zip'))
    with zipfile.ZipFile(archive, 'x', zipfile.ZIP_DEFLATED) as out:
        for path, data in contents.items():
            out.writestr(path, data)
    with zipfile.ZipFile(archive) as check:
        if check.namelist() != list(contents) or any(check.read(k) != v for k, v in contents.items()):
            raise ValueError(f'Could not verify {archive.name}')
    print(hashlib.sha256(archive.read_bytes()).hexdigest(), archive.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True, help='New directory for both verified archives')
    parser.add_argument('--channel', choices=['Release', 'Devel', 'Nightly'], default='Release')
    parser.add_argument('--extender-dir', type=Path, default=Path('x64/Game Release'))
    parser.add_argument('--symbols', action='store_true', help='Keep PDBs outside the ZIP files')
    args = parser.parse_args()
    loader = ROOT / 'x64/Release/BG3Updater.dll'
    extender = ROOT / args.extender_dir / 'BG3ScriptExtender.dll'
    dlls = {'DWrite.dll': loader.read_bytes(), 'BG3ScriptExtender.dll': extender.read_bytes()}
    version = validate_dll(dlls['DWrite.dll'], 'BG3Updater', 'Resources.rc')
    if validate_dll(dlls['BG3ScriptExtender.dll'], 'BG3Extender', 'BG3Extender.rc') != version:
        raise ValueError('The two DLLs must belong to the same release')

    def git(*args):
        return subprocess.check_output(['git', *args], cwd=ROOT).decode('utf-8').strip()

    commit, tree = git('show', '-s', '--format=%H %T', 'HEAD').split()
    if git('status', '--porcelain'):
        raise ValueError('Build and package from a clean working tree so the source ID is accurate')
    info = (
        f'BG3 Script Extender - Unofficial fork {version} (Windows x64, {args.channel})\n'
        f'Source commit: {commit}\nSource tree: {tree}\n\n'
        'Close the game. Back up your profile, settings and both previous DLLs. Use a separate save for testing.\n'
        'Disable any previous installation. Keep your JSON settings. Install both DLLs together.\n'
        f'Both Product version fields should read {version}. This loader has no automatic updates.\n'
        'To roll back, remove both DLLs or disable the mod and restore your previous pair.\n'
    )
    name = 'BG3SE-Unofficial-Fork-' + version
    if args.channel != 'Release':
        name += '-' + args.channel
    dest = args.output.resolve()
    if dest.exists():
        raise FileExistsError(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        stage = Path(tmp) / 'packages'
        stage.mkdir()
        if args.symbols:
            (stage / 'PDB').mkdir()
            for binary in (loader, extender):
                shutil.copyfile(binary.with_suffix('.pdb'), stage / 'PDB' / binary.with_suffix('.pdb').name)
        for mo2 in (False, True):
            make_archive(stage, name, dlls, info, mo2)
        stage.rename(dest)


if __name__ == '__main__':
    main()

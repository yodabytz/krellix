#!/usr/bin/env python3
"""Bundle transitive Mach-O dependencies; reject unresolved external libraries."""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

app = Path(sys.argv[1]).resolve()
arch = sys.argv[2]
minimum = sys.argv[3]
frameworks = app / 'Contents/Frameworks'
frameworks.mkdir(parents=True, exist_ok=True)
executable_dir = app / 'Contents/MacOS'
queue = []
copied = {}

def output(*args):
    return subprocess.check_output(args, text=True)

def macho(path):
    return 'Mach-O' in output('/usr/bin/file', '-b', str(path))

def otool(flag, path):
    return output('/usr/bin/otool', '-arch', arch, flag, str(path))

def verify_arch(path):
    slices = output('/usr/bin/lipo', '-archs', str(path)).split()
    if arch not in slices:
        raise RuntimeError(f'Missing {arch} slice in {path}: {slices}')

def version_tuple(version):
    return tuple(int(v) for v in version.split('.')) + (0,) * (2 - version.count('.'))

def verify_minimum(path):
    commands = otool('-l', path)
    matches = re.findall(r'cmd LC_BUILD_VERSION\s+cmdsize \d+\s+platform \S+\s+minos ([\d.]+)', commands)
    matches += re.findall(r'cmd LC_VERSION_MIN_MACOSX\s+cmdsize \d+\s+version ([\d.]+)', commands)
    for version in matches:
        if version_tuple(version) > version_tuple(minimum):
            raise RuntimeError(f'{path} requires macOS {version}, target is {minimum}')

for folder in ('MacOS', 'PlugIns', 'Helpers'):
    for path in (app / 'Contents' / folder).rglob('*'):
        if path.is_file() and not path.is_symlink() and macho(path):
            queue.append((path, path))

def resolve(dep, source):
    if dep.startswith('@loader_path/'):
        return source.parent / dep[len('@loader_path/'):]
    if dep.startswith('@executable_path/'):
        return executable_dir / dep[len('@executable_path/'):]
    if dep.startswith('@rpath/'):
        suffix = dep[len('@rpath/'):]
        paths = re.findall(r'cmd LC_RPATH\s+cmdsize \d+\s+path (.+?) \(offset',
                           otool('-l', source))
        for raw in paths:
            base = raw.replace('@loader_path', str(source.parent)).replace('@executable_path', str(executable_dir))
            candidate = Path(base) / suffix
            if candidate.exists():
                return candidate
        candidate = Path(os.environ['KRELLIX_QT_PREFIX']) / 'lib' / suffix
        if candidate.exists():
            return candidate
        raise RuntimeError('Unresolved dependency: ' + dep + ' in ' + str(source))
    return Path(dep)

while queue:
    source, dest = queue.pop(0)
    verify_arch(source)
    # Read original load commands before modifying the staged copy.
    deps = [line.strip().split(' (compatibility version')[0]
            for line in otool('-L', source).splitlines()[1:]]
    ids = otool('-D', source).splitlines()[1:]
    for dep in deps:
        if dep in ids:
            continue
        if dep.startswith(('/usr/lib/', '/System/Library/')):
            continue
        resolved = resolve(dep, source).resolve()
        if resolved == source.resolve():  # dylib install name, not a dependency
            continue
        if not resolved.exists():
            raise RuntimeError('Missing dependency: ' + str(resolved))
        if '.framework/' in str(resolved):
            prefix, suffix = str(resolved).split('.framework/', 1)
            original = Path(prefix + '.framework')
            target_root = frameworks / original.name
            target = target_root / suffix
            key = str(original)
            if key not in copied:
                if target_root.exists():
                    raise RuntimeError('Framework name collision: ' + str(target_root))
                shutil.copytree(original, target_root, symlinks=True)
                copied[key] = target_root
                queue.append((resolved, target))
        else:
            target = frameworks / resolved.name
            key = str(resolved)
            if key not in copied:
                if target.exists():
                    raise RuntimeError('Library name collision: ' + str(target))
                shutil.copy2(resolved, target)
                copied[key] = target
                queue.append((resolved, target))
        dest.chmod(dest.stat().st_mode | 0o200)
        replacement = '@loader_path/' + os.path.relpath(target, dest.parent)
        subprocess.check_call(['/usr/bin/install_name_tool', '-change', dep, replacement, str(dest)])
    # Eliminate build-machine search paths; every external dependency now has
    # a relative loader path. Preserve system paths when present.
    paths = re.findall(r'cmd LC_RPATH\s+cmdsize \d+\s+path (.+?) \(offset',
                       otool('-l', dest))
    for path in set(paths):
        if path.startswith(('/usr/local/', '/opt/homebrew/', '/tmp/')):
            subprocess.check_call(['/usr/bin/install_name_tool', '-delete_rpath', path, str(dest)])

count = 0
for path in app.rglob('*'):
    if not path.is_file() or path.is_symlink() or not macho(path):
        continue
    verify_arch(path)
    verify_minimum(path)
    count += 1
    # The first load entry for dylibs can still be their install ID. Rewrite
    # that ID too, then enforce no Homebrew/build-machine linkage remains.
    if len(otool('-D', path).splitlines()) > 1:
        subprocess.check_call(['/usr/bin/install_name_tool', '-id', '@rpath/' + os.path.relpath(path, frameworks), str(path)])
    ids = otool('-D', path).splitlines()[1:]
    for line in otool('-L', path).splitlines()[1:]:
        dep = line.strip().split(' (compatibility version')[0]
        if dep in ids or dep.startswith(('/usr/lib/', '/System/Library/')):
            continue
        if not dep.startswith('@loader_path/'):
            raise RuntimeError(f'Nonportable dependency {dep} remains in {path}')
        resolved = (path.parent / dep[len('@loader_path/'):]).resolve()
        if app not in resolved.parents or not resolved.is_file():
            raise RuntimeError(f'Unbundled dependency {dep} remains in {path}')
print(f'Checked {count} {arch} binaries and {len(copied)} bundled dependencies (macOS {minimum}+).')

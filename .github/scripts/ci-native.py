"""Beatprint-specific gates; shared obs-plugin-ci owns SDK and packaging."""
import os
from pathlib import Path
import shutil
import subprocess

import native_caller as caller
import native_ctest
import standard_linux

MODULE = 'jkps-overlay'
SOURCE_PACKAGE = True
LINUX_BUILD_CONFIG = 'RelWithDebInfo'
NOTICES = ('LICENSE', 'LICENSE-JKPS-MIT', 'LICENSE-SYNAPSE-ARTWORK')


def test_inventory(root, target, version):
    if (target, version) != ('linux-x86_64', '32.2.0'):
        raise ValueError('Beatprint CI currently qualifies Linux OBS 32.2.0 only')
    return (root / '.github/scripts/ci-test-inventory.txt').read_text().splitlines()


def configure(root, work, target, version):
    test_inventory(root, target, version)
    return ['-DBUILD_TESTING=ON']


def stage(root, installed, destination, target, version):
    test_inventory(root, target, version)
    binary = installed / MODULE / 'bin/64bit' / (MODULE + '.so')
    data = installed / MODULE / 'data'
    workshop = installed / 'jkps-tools/jkps-workshop'
    expected = {binary, workshop, *(data / name for name in NOTICES)}
    entries = list(installed.rglob('*'))
    if any(p.is_symlink() for p in entries) or {p for p in entries if p.is_file()} != expected:
        raise ValueError('Unexpected Beatprint installation inventory')
    if not all(p.stat().st_size for p in expected) or not os.access(workshop, os.X_OK):
        raise ValueError('Missing or invalid Beatprint binary')
    assets = {name: (root / name).read_bytes() for name in NOTICES}
    for name, content in assets.items():
        if (data / name).read_bytes() != content:
            raise ValueError('Changed installed license: ' + name)
    # Shared CI test artifacts are module-only. The separately installed
    # Character Workshop is built and checked above, not bundled in CI.
    shutil.copytree(installed / MODULE, destination / MODULE)
    (destination / MODULE / 'LICENSE').write_bytes(assets['LICENSE'])
    return caller.verify_payload(destination, MODULE, target, version,
                                 assets, assets['LICENSE'])


def linux_test(root, work, build, binary, prefix, env, minimum, config):
    required = test_inventory(root, 'linux-x86_64', '32.2.0')
    evidence = work / 'ctest-evidence'
    native_ctest.run(build, evidence, config, minimum, required=required,
                     exact_required=True, env=env)
    native_ctest.verify(build, evidence, config, minimum)


def verify_archive(root, work, build, archive, version, env):
    binary, data = standard_linux.extract_archive_for_runtime(work, archive, MODULE, version)
    subprocess.run(['xvfb-run', '-a', str(build / 'obs/jkps-editor-test'),
                    str(binary), str(data)], cwd=work / 'archive-runtime',
                   env=env, timeout=60, check=True)

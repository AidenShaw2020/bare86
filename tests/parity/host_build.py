"""LLVM build helpers for the Windows hosted tests."""
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LLVM = Path('C:/Program Files/LLVM/bin')
SDK = Path('C:/Program Files (x86)/Windows Kits/10/Lib/10.0.19041.0/um')
ARCHES = {
    'ia32': ('x86', '--target=i686-w64-windows-gnu', '-march=i586', '-mno-sse', '-mno-sse2'),
    'x64': ('x64', '--target=x86_64-unknown-windows', '-mno-red-zone'),
}


def run(tool, *args, timeout=30):
    subprocess.run([LLVM / tool, *args], cwd=ROOT, check=True, timeout=timeout)


def compile(source, output, *flags):
    run('clang.exe', *flags, '-Wall', '-Wextra', '-Werror', '-c', source, '-o', output)
    return output

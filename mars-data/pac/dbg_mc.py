import sys, os, subprocess, tempfile
sys.path.insert(0, os.path.expanduser('~/pacwork/bin'))
import importlib.machinery, importlib.util
loader = importlib.machinery.SourceFileLoader('mc', os.path.expanduser('~/pacwork/bin/llvm-mc'))
spec = importlib.util.spec_from_loader('mc', loader)
mc = importlib.util.module_from_spec(spec); loader.exec_module(mc)
words = [0xd503201f, 0xd65f03c0, 0x14000000, 0xffffffff]
elf = mc.build_elf(words)
print('elf len', len(elf))
p = '/tmp/test_a64.o'
open(p,'wb').write(elf)
print('objdump exists', os.path.exists(mc.OBJDUMP), mc.OBJDUMP)
for flags in (['-h'], ['-D', '--triple=aarch64', '--mattr=+sve2', '--no-show-raw-insn'], ['-d', '-D', '--triple=aarch64', '--mattr=+sve2']):
    r = subprocess.run([mc.OBJDUMP] + flags + [p], capture_output=True, text=True)
    print('ARGS', flags, 'rc', r.returncode)
    print('OUT:', repr(r.stdout[:800]))
    print('ERR:', repr(r.stderr[:300]))

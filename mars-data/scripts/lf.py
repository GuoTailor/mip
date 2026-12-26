import os, subprocess
root = '/mnt/e/hackios/mars26/userland'
out = subprocess.check_output(['git', '-C', root, 'ls-files', '-z'])
n = 0
for f in out.split(b'\0'):
    if not f:
        continue
    p = os.path.join(root, f.decode())
    if not os.path.isfile(p):
        continue
    d = open(p, 'rb').read()
    if b'\0' in d[:4096]:
        continue
    if b'\r\n' in d:
        open(p, 'wb').write(d.replace(b'\r\n', b'\n'))
        n += 1
print('converted', n)

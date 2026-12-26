p = '/root/f2fsbuild/fsck/fsck.c'
s = open(p).read()
old = "#ifndef WITH_ANDROID\n\tif (nr_unref_nid && !c.ro) {"
if old not in s:
    raise SystemExit('pattern not found')
new = "#ifndef WITH_ANDROID\n\t/* hakios: never prompt on stdin during boot */\n\tif (0 && nr_unref_nid && !c.ro) {"
s = s.replace(old, new, 1)
open(p, 'w').write(s)
print('patched2')

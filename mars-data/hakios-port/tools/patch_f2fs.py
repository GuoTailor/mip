import sys

p = '/root/f2fsbuild/fsck/main.c'
s = open(p).read()
old = "\t\t\tcase 'a':\n\t\t\t\tc.auto_fix = 1;\n\t\t\t\tMSG(0, \"Info: Fix the reported corruption.\\n\");\n\t\t\t\tbreak;"
if old not in s:
    raise SystemExit('pattern not found')
new = ("\t\t\tcase 'a':\n\t\t\t\tc.auto_fix = 1;\n"
       "\t\t\t\t/* hakios repair: promote -a to full fix even without CP_FSCK_FLAG */\n"
       "\t\t\t\tc.fix_on = 1;\n\t\t\t\tc.force = 1;\n"
       "\t\t\t\tMSG(0, \"Info: Force to fix corruption (-a promoted).\\n\");\n"
       "\t\t\t\tbreak;")
s = s.replace(old, new, 1)
open(p, 'w').write(s)
print('patched')

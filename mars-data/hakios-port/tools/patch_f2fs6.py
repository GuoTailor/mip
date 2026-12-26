root = '/root/f2fsbuild'

mp = root + '/fsck/main.c'
s = open(mp).read()
old = '\t\tconst char *option_string = "d:fst:r:iV";\n'
new = '\t\tconst char *option_string = "d:fst:r:o:iV";\n'
assert old in s
s = s.replace(old, new, 1)

old = ("\t\t\tcase 'r':\n"
       "\t\t\t\tif (strncmp(optarg, \"0x\", 2))\n")
new = ("\t\t\tcase 'o':\n"
       "\t\t\t\tc.new_overprovision = atof(optarg);\n"
       "\t\t\t\tfprintf(stderr, \"hakios v12 resize -o %s -> %.3f\\n\", optarg, c.new_overprovision);\n"
       "\t\t\t\tbreak;\n"
       "\t\t\tcase 'r':\n"
       "\t\t\t\tif (strncmp(optarg, \"0x\", 2))\n")
assert old in s
s = s.replace(old, new, 1)
open(mp, 'w').write(s)

rp = root + '/fsck/resize.c'
s = open(rp).read()
old = "\tc.new_overprovision = get_best_overprovision(sb);\n"
new = ("\tif (c.new_overprovision <= 0)\n"
       "\t\tc.new_overprovision = get_best_overprovision(sb);\n"
       "\tfprintf(stderr, \"hakios v12 resize: new_overprovision=%.3f\\n\", c.new_overprovision);\n")
assert s.count(old) == 1
s = s.replace(old, new, 1)
open(rp, 'w').write(s)
print('patched ok')

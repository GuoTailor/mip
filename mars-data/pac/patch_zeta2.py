import os
p = os.path.expanduser('~/pacwork/zeta/rewrite-zeta-userland.py')
s = open(p, 'rb').read().decode()
old = "    require(page == 12 and limit == offset and code == -(-limit // 4096), 'code slots do not cover 4 KiB pages up to the signature')\n"
new = "    require(page in (12, 14) and limit == offset and code == -(-limit // (1 << page)), 'code slots do not cover pages up to the signature')\n"
assert old in s
s = s.replace(old, new)
old2 = "    return dict(at=at, length=length, version=version, flags=flags, hash_offset=hash_offset,\n                special_slots=special, code_slots=code, code_limit=limit, identifier=identifier)\n"
new2 = "    return dict(at=at, length=length, version=version, flags=flags, hash_offset=hash_offset,\n                special_slots=special, code_slots=code, code_limit=limit, identifier=identifier, page=page)\n"
assert old2 in s
s = s.replace(old2, new2)
old3 = """def resign(data, directory):
    for index in range(directory['code_slots']):
        page = data[index * 4096:min((index + 1) * 4096, directory['code_limit'])]
"""
new3 = """def resign(data, directory):
    pagesize = 1 << directory['page']
    for index in range(directory['code_slots']):
        page = data[index * pagesize:min((index + 1) * pagesize, directory['code_limit'])]
"""
assert old3 in s
s = s.replace(old3, new3)
old4 = "    owned.update(range(first, first + 32 * directory['code_slots']))\n"
new4 = old4
assert old4 in s
open(p, 'wb').write(s.encode())
print('patched zeta page shift')

import re, sys
src = open(sys.argv[1], encoding='utf-8', errors='replace').read()
blk = src.split('// ==WindhawkModSettings==')[1].split('// ==/WindhawkModSettings==')[0]
items = re.findall(r'^- (\w+): *(.*?)\s*$', blk, re.M)
with open(sys.argv[2], 'w', encoding='utf-8') as f:
    f.write('struct DefaultSetting { const wchar_t* key; const wchar_t* value; };\n')
    f.write('static const DefaultSetting g_defaults[] = {\n')
    for k, v in items:
        v = v.strip().strip('"').replace('\\', '\\\\')
        f.write('    {L"%s", L"%s"},\n' % (k, v))
    f.write('};\n')
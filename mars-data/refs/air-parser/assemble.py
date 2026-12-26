import io
src = open(r'E:/hackios/hakios-xnu-kernel/graphics/arcturus/tools/probe.cpp', 'r', encoding='utf-8').read()
code = open(r'E:/hackios/mars-data/tmp-parser/matrix_code.txt', 'r', encoding='utf-8').read()
marker = 'int main(int argc, char** argv) {'
assert src.count(marker) == 1
src = src.replace(marker, code + '\n' + marker)
old = '    bool recover = false, bisect = false, binTrace = false, msaaGmem = false;'
assert src.count(old) == 1
src = src.replace(old, '    bool recover = false, bisect = false, binTrace = false, msaaGmem = false, msaaMatrix = false;')
old = '        msaaGmem = msaaGmem || strcmp(argv[i], "--msaa-gmem") == 0;   // (that alone: msaaGmemProbe)'
assert src.count(old) == 1
src = src.replace(old, old + '\n        msaaMatrix = msaaMatrix || strcmp(argv[i], "--msaa-matrix") == 0;')
old = '''    if (msaaGmem) {
        msaaGmemProbe(gpu, *queue);
        msaaGmemProbe(gpu, *queue, true);
        std::printf("probe: %d failed\\n", failures);
        return failures != 0;
    }'''
assert src.count(old) == 1, src.count(old)
src = src.replace(old, old + '''
    if (msaaMatrix) {
        msaaMatrixProbe(gpu, *queue);
        std::printf("probe: %d failed\\n", failures);
        return failures != 0;
    }''')
open(r'E:/hackios/mars-data/tmp-parser/probe_msaa.cpp', 'w', encoding='utf-8', newline='\n').write(src)
print('ok', len(src))

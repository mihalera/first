# Generate a .def file from a DLL's export table (for llvm-dlltool stub libs).
import struct, sys

path = sys.argv[1]
data = open(path, 'rb').read()
e_lfanew = struct.unpack_from('<I', data, 0x3c)[0]
assert data[e_lfanew:e_lfanew + 4] == b'PE\x00\x00'
num_sections = struct.unpack_from('<H', data, e_lfanew + 6)[0]
opt_size = struct.unpack_from('<H', data, e_lfanew + 20)[0]
opt = e_lfanew + 24
magic = struct.unpack_from('<H', data, opt)[0]
dd_base = opt + (112 if magic == 0x20b else 96)
exp_rva, _exp_size = struct.unpack_from('<II', data, dd_base)
sections = []
for i in range(num_sections):
    off = opt + opt_size + i * 40
    vsize, vaddr, raw_size, raw_ptr = struct.unpack_from('<IIII', data, off + 8)
    sections.append((vaddr, max(vsize, raw_size), raw_ptr))

def rva2off(rva):
    for vaddr, span, raw_ptr in sections:
        if vaddr <= rva < vaddr + span:
            return raw_ptr + (rva - vaddr)
    raise ValueError('rva %#x not in any section' % rva)

exp = rva2off(exp_rva)
dll_name_rva = struct.unpack_from('<I', data, exp + 12)[0]
dll_name_off = rva2off(dll_name_rva)
dll_name = data[dll_name_off:data.index(b'\x00', dll_name_off)].decode()
_n_funcs, n_names = struct.unpack_from('<II', data, exp + 20)
names_rva = struct.unpack_from('<I', data, exp + 32)[0]
names = []
for i in range(n_names):
    nrva = struct.unpack_from('<I', data, rva2off(names_rva) + i * 4)[0]
    noff = rva2off(nrva)
    names.append(data[noff:data.index(b'\x00', noff)].decode())
sys.stdout.write('LIBRARY %s\nEXPORTS\n' % dll_name)
for n in sorted(names):
    sys.stdout.write('    %s\n' % n)

"""Does check_release.py notice a file of NVIDIA, Intel or AMD in a release?  python launcher/tests/makers_test.py [RELEASE] [FOLDER_WITH_REAL_ONES]
Made-up files, each with one thing that gives it away. RELEASE: nothing in a real one may be taken for theirs. The folder with real ones is only read, and their names are not used, so that signature and version text have to tell."""
import struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'packaging')); a = sys.argv[1:]; sys.argv = sys.argv[:1]; import check_release as c
def program(sign=b'', said=''):                                        # as much of a program file as the check reads
    b = bytearray(0x400); b[:2] = b'MZ'; struct.pack_into('<I', b, 60, 0x80); b[0x80:0x84] = b'PE\0\0'; struct.pack_into('<H', b, 0x80 + 24, 0x20B)
    if said: b += 'VS_VERSION_INFO'.encode('utf-16-le') + b'\0' * 60 + f'CompanyName\0\0{said}\0'.encode('utf-16-le')
    if sign: struct.pack_into('<II', b, 0x80 + 24 + 112 + 32, len(b), len(sign)); b += sign
    return bytes(b)
bad = n = 0
def want(ok, what):
    global bad, n; n += 1; bad += not ok; ok or print('WRONG:', what)
for name in ('nvngx_dlss.dll', 'NVNGX_DLSSG.DLL', 'nvsdk_ngx_s.lib', 'sl.interposer.dll', 'libxess.dll', 'libxess_dx11.dll', 'libxell.dll', 'amd_fidelityfx_vk.dll', 'amd_fidelityfx_upscaler_vk.dll', 'ffx_fsr3_x64.dll', 'amdxcffx64.dll'): want(c.maker(name, b'x'), name + ' is not known by its name')
for who in ('NVIDIA Corporation', 'Intel Corporation', 'Advanced Micro Devices, Inc.'):
    want('signed' in (c.maker('helper.dll', program(sign=b'0\x82' + who.encode())) or ''), who + ': the signature'); want('signed' in (c.maker('helper.dll', program(sign=who.encode('utf-16-be'))) or ''), who + ': the signature in wide letters'); want('version text' in (c.maker('data.bin', program(said=who)) or ''), who + ': the version text')
want(c.maker('small.lib', b'!<arch>\n' + b'x' * 99 + b'NVSDK_NGX_VULKAN_Init'), 'their library under another name')
for name, b in (('helper.dll', program(sign=b'Microsoft Corporation', said='Microsoft Corporation')), ('AMD-FSR-3.txt', b'Copyright (C) Advanced Micro Devices, Inc.'), ('avx512fintrin.h', b'Intel Corporation'), ('libshaderc_shared.dll', program()), ('slot.dll', program()), ('plain.dll', b'MZ')): want(not c.maker(name, b), name + ' is taken for theirs')
want(c.ngx_inside(b'...C:/dvs/p4/build/sw/devrel/libdev/NGX/core/x.cpp'), 'the linked library'); want(not c.ngx_inside(b'nvngx_dlss.dll NVSDK_NGX_VULKAN_Init(id, path)'), 'names in our own source text are not the library'); want(c.maker('dlss_connect-1.dll', program() + b'error: failed to load NGXCore: %d'), 'a DLL of ours with their library in it')
if a:
    for p in Path(a[0]).rglob('*'):
        if p.is_file(): m = c.maker(p.name, p.read_bytes()); want(not m, f'{p}: {m}')
if a[1:]:
    real = [p for p in Path(a[1]).rglob('*') if p.suffix.lower() == '.dll']; want(real, 'no real ones there')
    for p in real: m = c.maker('something.dll', p.read_bytes()); want(m, f'the real {p.name} under another name'); print(p.name, '->', m)
print(f'{n} cases, {bad} wrong'); sys.exit(bad > 0)

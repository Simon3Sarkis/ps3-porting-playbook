"""shader_test.py FOLDER OURS [THEIRS]     compiles shaders (GLSL text, .vs and .fs) as the game does, with our small library and with the system's shaderc: all have to go through; how many are the same bytes. Reads only"""
import ctypes as C, sys, time
from pathlib import Path
def lib(p):
    l = C.CDLL(p); v = C.c_void_p
    for n, r, a in (('compiler_initialize', v, []), ('compile_options_initialize', v, []), ('compile_options_set_optimization_level', None, [v, C.c_int]), ('compile_options_set_target_env', None, [v, C.c_int, C.c_uint32]), ('compile_options_set_target_spirv', None, [v, C.c_int]), ('compile_into_spv', v, [v, C.c_char_p, C.c_size_t, C.c_int, C.c_char_p, C.c_char_p, v]), ('result_release', None, [v]), ('result_get_length', C.c_size_t, [v]), ('result_get_compilation_status', C.c_int, [v]), ('result_get_bytes', v, [v]), ('result_get_error_message', C.c_char_p, [v])): f = getattr(l, 'shaderc_' + n); f.restype, f.argtypes = r, a
    c, o = l.shaderc_compiler_initialize(), l.shaderc_compile_options_initialize(); l.shaderc_compile_options_set_target_env(o, 0, 1 << 22 | 3 << 12); l.shaderc_compile_options_set_target_spirv(o, 0x10600); l.shaderc_compile_options_set_optimization_level(o, 0)
    def run(t, kind): r = l.shaderc_compile_into_spv(c, t, len(t), kind, b'fragment' if kind else b'vertex', b'main', o); s = l.shaderc_result_get_compilation_status(r); b = C.string_at(l.shaderc_result_get_bytes(r), l.shaderc_result_get_length(r)) if not s else l.shaderc_result_get_error_message(r); l.shaderc_result_release(r); return s, b
    return run
L = [lib(p) for p in sys.argv[2:]]; F = sorted(p for p in Path(sys.argv[1]).iterdir() if p.suffix in ('.vs', '.fs')); every = max(1, len(F) // 400); F = F[::every]; same = bad = 0; t = [0.] * len(L)
for p in F:
    b = p.read_bytes(); R = []
    for i, f in enumerate(L): s = time.time(); R.append(f(b, p.suffix == '.fs')); t[i] += time.time() - s
    if R[0][0]: bad += 1; bad < 4 and print('WRONG', p.name, R[0][1][:300])
    elif R[0][1][:4] != b'\3\2#\7': bad += 1
    if len(R) > 1: same += R[0][1][8:] == R[1][1][8:]; bad += R[1][0] != R[0][0]
s, m = L[0](b'nonsense', 1); bad += not s or not m; print(len(F), 'shaders,', bad, 'wrong,', same, 'the same, seconds', [round(x, 1) for x in t]); sys.exit(bool(bad))

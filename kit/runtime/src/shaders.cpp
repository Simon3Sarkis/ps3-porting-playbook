// Vertex and fragment programs of the console's graphics chip to GLSL, GLSL to SPIR-V, and a store of compiled shaders on disk.
//
// Every instruction has one small function that makes an expression for the components its write mask asks for; what is around it (conditions, scale, saturation, precision,
// several destinations) is the same for all. Sources of the facts: the specifications of NV_vertex_program2/3, NV_fragment_program and NV_fragment_program2, the register names of
// nouveau and envytools, and what the game's own programs and frames show. Where they leave a choice, the comment at the place says what was chosen.
//
// Registers are initialised with 0, outputs of a vertex program with (0, 0, 0, 1).
#include "moves.h"
#include "gpu.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <bitset>
#include <cstdio>
#include <intrin.h>

namespace tmx::rt::gpu {
std::atomic<u32> far_jump{ 0 };                                       // a jump behind place 512 was met (from << 16 | to): rsx.cpp says it in the log
namespace {
using std::string;
constexpr u32 kVersion = 1;                                           // of the store: raise it when the compiler or its settings change (other GLSL finds other files by itself)
string n(int x) { return std::to_string(x); }
const char* const kComponents = "xyzw";

struct Hash {                                                         // 64 bits by folded multiplication: fast, not meant to withstand an attacker
    u64 a; explicit Hash(u64 seed) : a(seed ^ 0x9E3779B97F4A7C15) {}
    static u64 mix(u64 x, u64 y) { u64 high, low = _umul128(x, y, &high); return low ^ high; }
    void add(u64 x) { a = mix(a ^ x, 0xE7037ED1A0B428DB) + 0x8EBC6AF09C88C6E3; }
    void add(u64 x, u64 y) { a = mix(a ^ x ^ 0xA0761D6478BD642F, std::rotl(a, 29) ^ y ^ 0xE7037ED1A0B428DB) + 0x589965CC75374CC3; }
    void words(const u32* w) { u64 x, y; memcpy(&x, w, 8); memcpy(&y, w + 2, 8); add(x, y); }
    void text(const string& s) { size_t i = 0; for (; i + 16 <= s.size(); i += 16) { u64 x, y; memcpy(&x, &s[i], 8); memcpy(&y, &s[i + 8], 8); add(x, y); } u64 t[2] = {}; memcpy(t, s.data() + i, s.size() - i); add(t[0], t[1]); add(s.size()); }
    u64 done() const { return mix(a, a ^ 0xD6E8FEB86659FD93); }
};

// ---- expressions
struct Source {                                                       // one operand: a vec4 expression and what is done to it
    string reg; u8 swizzle[4] = { 0, 1, 2, 3 }; bool negative = false, absolute = false; u32 limit = 0;            // limit: 1 = fp16, 2 = -2..2, 3 = -1..1, 4 = 0..1
    string take(const char* which) const {                            // the components `which` after the swizzle
        string x = reg + "."; for (const char* c = which; *c; c++) x += kComponents[swizzle[strchr(kComponents, *c) - kComponents]];
        if (limit == 1) x = "clamp(" + x + ", -65504.0, 65504.0)"; else if (limit == 2) x = "clamp(" + x + ", -2.0, 1.9990234375)"; else if (limit == 3) x = "clamp(" + x + ", -1.0, 1.0)"; else if (limit == 4) x = "clamp(" + x + ", 0.0, 1.0)";
        if (absolute) x = "abs(" + x + ")"; return negative ? "(-" + x + ")" : x;       // the limit comes first: the game's square root is |saturate(x)| / sqrt(saturate(x)), which has to be 0 below 0
    }
};
struct Args {                                                         // what an instruction's function gets
    Source s[3]; const char* mask; int count; bool vertex;            // mask: the components to make, e.g. "xz"; count: how many
    string type() const { return count == 1 ? "float" : "vec" + n(count); }
    string in(int k) const { return s[k].take(mask); }
    string in(int k, const char* which) const { return s[k].take(which); }
    string wide(const string& x) const { return count == 1 ? x : type() + "(" + x + ")"; }                    // one value for all components
    string pick(const string& x, const string& y, const string& z, const string& w) const { string r; for (const char* c = mask; *c; c++) r += (r.empty() ? "" : ", ") + (*c == 'x' ? x : *c == 'y' ? y : *c == 'z' ? z : w); return count == 1 ? r : type() + "(" + r + ")"; }
    string product(const string& x, const string& y) const { return vertex ? "mul0(" + x + ", " + y + ")" : x + " * " + y; }
    string dot(const char* a, const char* b) const { return vertex ? "dot0(" + in(0, a) + ", " + in(1, b) + ")" : "dot(" + in(0, a) + ", " + in(1, b) + ")"; }
    string compare(const char* op, const char* function) const { return count == 1 ? "float(" + in(0) + " " + op + " " + in(1) + ")" : type() + "(" + function + "(" + in(0) + ", " + in(1) + "))"; }
};
using Make = string (*)(const Args&);
// Used by both kinds of program
string MOV(const Args& a) { return a.in(0); }
string MUL(const Args& a) { return a.product(a.in(0), a.in(1)); }
string ADD(const Args& a) { return a.in(0) + " + " + a.in(1); }
string MAD(const Args& a) { return a.product(a.in(0), a.in(1)) + " + " + a.in(2); }
string DP2(const Args& a) { return a.wide(a.dot("xy", "xy")); }
string DP3(const Args& a) { return a.wide(a.dot("xyz", "xyz")); }
string DP4(const Args& a) { return a.wide(a.dot("xyzw", "xyzw")); }
string DST(const Args& a) { return a.pick("1.0", a.product(a.in(0, "y"), a.in(1, "y")), a.in(0, "z"), a.in(1, "w")); }
string MIN(const Args& a) { return "min(" + a.in(0) + ", " + a.in(1) + ")"; }                                 // the chip gives NaN when one side is NaN, GLSL leaves it open
string MAX(const Args& a) { return "max(" + a.in(0) + ", " + a.in(1) + ")"; }
string SLT(const Args& a) { return a.compare("<", "lessThan"); }      // comparisons with NaN are false, except "not equal": GLSL's operators do the same
string SGE(const Args& a) { return a.compare(">=", "greaterThanEqual"); }
string SLE(const Args& a) { return a.compare("<=", "lessThanEqual"); }
string SGT(const Args& a) { return a.compare(">", "greaterThan"); }
string SNE(const Args& a) { return a.compare("!=", "notEqual"); }
string SEQ(const Args& a) { return a.compare("==", "equal"); }
string STR(const Args& a) { return a.wide("1.0"); }
string SFL(const Args& a) { return a.wide("0.0"); }
string FRC(const Args& a) { return "fract(" + a.in(0) + ")"; }
string FLR(const Args& a) { return "floor(" + a.in(0) + ")"; }
// Vertex programs. ADD takes its second operand from the third place; scalar instructions take theirs from there as well (moved to s[0] by the caller)
string ADDv(const Args& a) { return a.in(0) + " + " + a.in(2); }
string DPH(const Args& a) { return a.wide(a.dot("xyz", "xyz") + " + " + a.in(1, "w")); }
string SSG(const Args& a) { return "sign(" + a.in(0) + ")"; }
string RCPv(const Args& a) { return a.wide("rcp(" + a.in(0, "x") + ")"); }                                   // 1/0 = infinity, with the sign
string RCC(const Args& a) { return a.wide("rcc(" + a.in(0, "x") + ")"); }
string RSQv(const Args& a) { return a.wide("rsq(" + a.in(0, "x") + ")"); }                                   // of the absolute value (ARB_vertex_program); of 0 = infinity
string EXPv(const Args& a) { string x = a.in(0, "x"); return a.pick("exp2(floor(" + x + "))", "fract(" + x + ")", "exp2(" + x + ")", "1.0"); }
string LOGv(const Args& a) { string x = "log_parts(" + a.in(0, "x") + ")"; return x + "." + a.mask; }
string LITv(const Args& a) { return "lit(" + a.in(0, "xyw") + ")." + a.mask; }
string LG2v(const Args& a) { return a.wide("log2(" + a.in(0, "x") + ")"); }
string EX2(const Args& a) { return a.wide("exp2(" + a.in(0, "x") + ")"); }
string SINv(const Args& a) { return a.wide("clamp(sin(" + a.in(0, "x") + "), -1.0, 1.0)"); }                       // of infinity: a number after all, a NaN would take the whole triangle away
string COSv(const Args& a) { return a.wide("clamp(cos(" + a.in(0, "x") + "), -1.0, 1.0)"); }
string SIN(const Args& a) { return a.wide("sin(" + a.in(0, "x") + ")"); }
string COS(const Args& a) { return a.wide("cos(" + a.in(0, "x") + ")"); }
// Fragment programs. Divisions, roots and logarithms of 0 give huge numbers instead of infinity, so that 0/0 and 0 times that stay 0: a NaN in a floating point target would spread over the whole picture.
string RCP(const Args& a) { return a.wide("1.0 / away(" + a.in(0, "x") + ")"); }
string RSQ(const Args& a) { return a.wide("root(" + a.in(0, "x") + ")"); }
string DIV(const Args& a) { return a.in(0) + " / away(" + a.in(1, "x") + ")"; }
string DIVSQ(const Args& a) { return a.in(0) + " * root(" + a.in(1, "x") + ")"; }
string NRM(const Args& a) { return "normal(" + a.in(0, "xyz") + ")." + a.mask; }                             // w is not defined; 0 here
string LG2(const Args& a) { return a.wide("logarithm(" + a.in(0, "x") + ")"); }
string POW(const Args& a) { return a.wide("exp2(logarithm(" + a.in(0, "x") + ") * " + a.in(1, "x") + ")"); }
string LIT(const Args& a) { return "lit(" + a.in(0, "xyw") + ")." + a.mask; }
string LIF(const Args& a) { string y = a.in(0, "y"); return a.pick("1.0", y, "(" + y + " > 0.0 ? exp2(" + a.in(0, "w") + ") : 0.0)", "1.0"); }                      // from memory of public notes, no program here uses it
string LRP(const Args& a) { return "mix(" + a.in(2) + ", " + a.in(1) + ", " + a.in(0) + ")"; }
string DP2A(const Args& a) { return a.wide(a.dot("xy", "xy") + " + " + a.in(2, "x")); }
string REFL(const Args& a) { return "reflected(" + a.in(0, "xyz") + ", " + a.in(1, "xyz") + ")." + a.mask; }
string BEM(const Args& a) { string m = a.in(2, "xyzw"), d = a.in(1, "xy"); return "displaced(" + a.in(0, "xy") + ", " + d + ", " + m + ")." + a.mask; }
string DDX(const Args& a) { return "dFdx(" + a.in(0) + ")"; }
string DDY(const Args& a) { return "dFdy(" + a.in(0) + ")"; }
// Packing: the 32 bits lie in a float register and are only ever moved
string PK4(const Args& a) { return a.wide("uintBitsToFloat(pack_signed(" + a.in(0, "xyzw") + "))"); }
string UP4(const Args& a) { return "unpack_signed(floatBitsToUint(" + a.in(0, "x") + "))." + a.mask; }
string PKB(const Args& a) { return a.wide("uintBitsToFloat(packUnorm4x8(" + a.in(0, "xyzw") + "))"); }
string UPB(const Args& a) { return "unpackUnorm4x8(floatBitsToUint(" + a.in(0, "x") + "))." + a.mask; }
string PKG(const Args& a) { return a.wide("uintBitsToFloat(packUnorm4x8(to_srgb(" + a.in(0, "xyzw") + ")))"); }
string UPG(const Args& a) { return "from_srgb(unpackUnorm4x8(floatBitsToUint(" + a.in(0, "x") + ")))." + a.mask; }       // the game's compiler uses PKB and then this to turn sRGB into linear light
string PK2(const Args& a) { return a.wide("uintBitsToFloat(packHalf2x16(" + a.in(0, "xy") + "))"); }
string UP2(const Args& a) { return "unpackHalf2x16(floatBitsToUint(" + a.in(0, "x") + ")).xyxy." + a.mask; }
string PK16(const Args& a) { return a.wide("uintBitsToFloat(packUnorm2x16(" + a.in(0, "xy") + "))"); }
string UP16(const Args& a) { return "unpackUnorm2x16(floatBitsToUint(" + a.in(0, "x") + ")).xyxy." + a.mask; }

// Functions the expressions call. Only those a shader uses are written into it; one may use those above it.
struct Helper { const char* name; const char* text; };
const Helper kHelpers[] = {
    { "mul0(",                                                        // vertex programs: 0 times anything is 0, also infinity and NaN
R"(float mul0(float a, float b) { precise float r = (b == 0.0 ? 0.0 : a) * (a == 0.0 ? 0.0 : b); return r; }
vec2 mul0(vec2 a, vec2 b) { precise vec2 r = mix(a, vec2(0.0), equal(b, vec2(0.0))) * mix(b, vec2(0.0), equal(a, vec2(0.0))); return r; }
vec3 mul0(vec3 a, vec3 b) { precise vec3 r = mix(a, vec3(0.0), equal(b, vec3(0.0))) * mix(b, vec3(0.0), equal(a, vec3(0.0))); return r; }
vec4 mul0(vec4 a, vec4 b) { precise vec4 r = mix(a, vec4(0.0), equal(b, vec4(0.0))) * mix(b, vec4(0.0), equal(a, vec4(0.0))); return r; }
)" },
    { "dot0(",
R"(float dot0(vec3 a, vec3 b) { precise vec3 p = mul0(a, b); precise float r = p.x + p.y + p.z; return r; }
float dot0(vec4 a, vec4 b) { precise vec4 p = mul0(a, b); precise float r = p.x + p.y + p.z + p.w; return r; }
)" },
    { "rcp(", "float rcp(float x) { return x == 0.0 ? uintBitsToFloat(0x7F800000u | floatBitsToUint(x) & 0x80000000u) : 1.0 / x; }\n" },
    { "held(", "float held(float depth, float way) { return way > 3.5 ? depth : clamp(depth, 0.0, 1.0); }\n" },
    { "rcc(", "float rcc(float x) { float a = clamp(1.0 / max(abs(x), 1.17549435e-38), 5.42101086e-20, 1.84467441e19); return (floatBitsToUint(x) & 0x80000000u) != 0u ? -a : a; }\n" },
    { "rsq(", "float rsq(float x) { return x == 0.0 ? uintBitsToFloat(0x7F800000u) : inversesqrt(abs(x)); }\n" },
    { "log_parts(", "vec4 log_parts(float x) { x = abs(x); if (x == 0.0) return vec4(uintBitsToFloat(0xFF800000u), 1.0, uintBitsToFloat(0xFF800000u), 1.0); float l = log2(x), e = floor(l); return vec4(e, x / exp2(e), l, 1.0); }\n" },
    { "away(", "float away(float x) { return abs(x) < 1e-37 ? (x < 0.0 ? -1e-37 : 1e-37) : x; }\n" },
    { "root(", "float root(float x) { return inversesqrt(max(x, 1e-37)); }\n" },
    { "normal(", "vec4 normal(vec3 v) { return vec4(v * inversesqrt(max(dot(v, v), 1e-37)), 0.0); }\n" },
    { "logarithm(", "float logarithm(float x) { return x > 0.0 ? max(log2(x), -1e37) : -1e37; }\n" },
    { "lit(", "vec4 lit(vec3 v) { return vec4(1.0, max(v.x, 0.0), v.x > 0.0 ? (v.y > 0.0 ? exp2(clamp(v.z, -127.9961, 127.9961) * log2(v.y)) : v.z == 0.0 ? 1.0 : 0.0) : 0.0, 1.0); }\n" },
    { "reflected(", "vec4 reflected(vec3 a, vec3 d) { return vec4(2.0 * dot(a, d) / max(dot(a, a), 1e-37) * a - d, 0.0); }\n" },
    { "displaced(", "vec4 displaced(vec2 a, vec2 d, vec4 m) { return (a + vec2(dot(d, m.xy), dot(d, m.zw))).xyxy; }\n" },
    { "pack_signed(", "uint pack_signed(vec4 v) { uvec4 b = uvec4(round(127.0 * clamp(v, -128.0 / 127.0, 1.0) + 128.0)); return b.x | b.y << 8 | b.z << 16 | b.w << 24; }\n" },
    { "unpack_signed(", "vec4 unpack_signed(uint x) { return (vec4(x & 255u, x >> 8 & 255u, x >> 16 & 255u, x >> 24) - 128.0) / 127.0; }\n" },
    { "to_srgb(", "vec4 to_srgb(vec4 c) { vec3 x = clamp(c.rgb, 0.0, 1.0); return vec4(mix(1.055 * pow(x, vec3(1.0 / 2.4)) - 0.055, x * 12.92, lessThanEqual(x, vec3(0.0031308))), c.a); }\n" },
    { "from_srgb(", "vec4 from_srgb(vec4 c) { return vec4(mix(pow((c.rgb + 0.055) / 1.055, vec3(2.4)), c.rgb / 12.92, lessThanEqual(c.rgb, vec3(0.04045))), c.a); }\n" },
    // vertex data: any address, the console's byte order
    { "bytes(", "uint bytes(int at) { uint w = data[at >> 2], s = uint(at & 3) * 8u; return s == 0u ? w : w >> s | data[(at >> 2) + 1] << (32u - s); }\n" },                       // the byte at `at` lowest
    { "bytes2(", "uint bytes2(int at) { uint w = data[at >> 2], s = uint(at & 3) * 8u; return (s < 24u ? w >> s : w >> 24 | data[(at >> 2) + 1] << 8) & 0xFFFFu; }\n" },          // never reads beyond them
    { "word(", "uint word(int at) { uint w = bytes(at); return w << 24 | (w & 0xFF00u) << 8 | w >> 8 & 0xFF00u | w >> 24; }\n" },
    { "half_word(", "uint half_word(int at) { uint w = bytes2(at); return (w & 255u) << 8 | w >> 8; }\n" },
    { "real(", "float real(int at) { return uintBitsToFloat(word(at)); }\n" },
    { "short_real(", "float short_real(int at) { return unpackHalf2x16(half_word(at)).x; }\n" },
    { "whole(", "float whole(int at) { return float(int(half_word(at) << 16) >> 16); }\n" },
    { "fraction(", "float fraction(int at) { return max(whole(at) / 32767.0, -1.0); }\n" },
    { "one_byte(", "float one_byte(int at) { return float(data[at >> 2] >> (uint(at & 3) * 8u) & 255u); }\n" },
    { "packed_normal(", "vec3 packed_normal(int at) { int w = int(word(at)); return max(vec3(w << 21 >> 21, w << 10 >> 21, w >> 22) / vec3(1023.0, 1023.0, 511.0), vec3(-1.0)); }\n" },
    // general shaders (gpu.h): what the others have in their text is a value here
    { "any_format(",                                                  // attribute k of any format: the same as VertexTranslator::fetch writes for one
R"(vec4 any_format(int k, int element) {
int f = stream[k].w, size = min(f >> 4 & 15, 4), type = f & 7; if (size == 0) return current[k];
if (stream[k].z > 0) element = (frequency_modulo >> k & 1u) != 0u ? element % stream[k].z : element / stream[k].z;
int at = stream[k].x + element * stream[k].y; if (type == 6) return vec4(packed_normal(at), 1.0); vec4 v = vec4(0.0, 0.0, 0.0, 1.0);
for (int j = 0; j < size; j++) v[j] = type == 1 ? fraction(at + j * 2) : type == 3 ? short_real(at + j * 2) : type == 5 ? whole(at + j * 2) : type == 4 ? one_byte(at + j) / 255.0 : type == 7 ? one_byte(at + j) : real(at + j * 4);
return v;
}
)" },
    { "converted(", "vec4 converted(vec4 t, int how) { if ((how & 2) != 0) t = t * 2.0 - 1.0; if ((how & 1) != 0) t = from_srgb(t); return t; }\n" },
    // equal or not equal, as the chip compares: a target without floats takes 0..1 in 255 steps, so "0.5 - opacity" is 0 for everything opaque
    { "alpha_equal(", "bool alpha_equal(float a) { return (modes & 2u) != 0u ? abs(clamp(a, 0.0, 1.0) - alpha_reference) < 0.5 / 255.0 : a == alpha_reference; }\n" },
    { "alpha_passes(", "bool alpha_passes(float a) { uint f = alpha_function; if (f == 2u || f == 5u) return ((modes & 2u) != 0u ? abs(clamp(a, 0.0, 1.0) - alpha_reference) < 0.5 / 255.0 : a == alpha_reference) == (f == 2u); return f == 7u || f == 5u && a != alpha_reference || (f == 1u || f == 3u) && a < alpha_reference || (f == 2u || f == 3u || f == 6u) && a == alpha_reference || (f == 4u || f == 6u) && a > alpha_reference; }\n" },
    { "stored(", "vec4 stored(vec4 c) { return (modes & 1u) != 0u ? to_srgb(c) : c; }\n" },
};
string helpers(const string& body) {                                  // finds uses at the start of a name only: "rcp(" is not part of "xrcp("
    auto uses = [](const string& s, const char* name) { for (size_t i = 0; (i = s.find(name, i)) != s.npos; i++) if (!i || !(isalnum((u8)s[i - 1]) || s[i - 1] == '_')) return true; return false; };
    string found; for (size_t i = std::size(kHelpers); i-- > 0;) if (uses(body, kHelpers[i].name) || uses(found, kHelpers[i].name)) found = kHelpers[i].text + found; return found;
}

// ---- conditions, the same in both kinds of program
enum { LT = 1, EQ = 2, GT = 4 };                                      // the test is a set of these: 0 = never, 7 = always
struct Condition { string cc; u32 test; u8 swizzle[4]; };
string condition(const Condition& c, const char* which) {             // bool or bvec for these components; "" = always
    static const char* const op[] = { "", "<", "==", "<=", ">", "!=", ">=" }; static const char* const function[] = { "", "lessThan", "equal", "lessThanEqual", "greaterThan", "notEqual", "greaterThanEqual" };
    if (c.test == 7) return ""; string s; bool same = true; for (const char* p = which; *p; p++) { s += kComponents[c.swizzle[strchr(kComponents, *p) - kComponents]]; same &= s.back() == s[0]; }
    if (!c.test) return "false"; if (same) return c.cc + "." + s[0] + " " + op[c.test] + " 0.0"; return string(function[c.test]) + "(" + c.cc + "." + s + ", vec" + n((int)s.size()) + "(0.0))";
}
string any(const Condition& c, const char* which = "xyzw") { string x = condition(c, which); return x.empty() ? "true" : x.find('(') == x.npos ? x : "any(" + x + ")"; }          // branches: one component is enough
string assign(const string& to, const char* mask, const string& value, const Condition& c) {
    string x = condition(c, mask), at = to + "." + mask; if (x.empty()) return at + " = " + value + ";"; if (x.find('(') == x.npos) return "if (" + x + ") " + at + " = " + value + ";";
    return at + " = mix(" + at + ", " + value + ", " + x + ");";
}
struct Mask { char c[5]; int count; };
Mask mask_of(u32 bits) { Mask m{}; for (u32 i = 0; i < 4; i++) if (bits >> i & 1) m.c[m.count++] = kComponents[i]; return m; }     // bit 0 = x

// ==== vertex programs
struct VertexOp { const char* name; Make make = nullptr; };
const VertexOp kVector[32] = { { "NOP", nullptr }, { "MOV", MOV }, { "MUL", MUL }, { "ADD", ADDv }, { "MAD", MAD }, { "DP3", DP3 }, { "DPH", DPH }, { "DP4", DP4 }, { "DST", DST }, { "MIN", MIN }, { "MAX", MAX }, { "SLT", SLT }, { "SGE", SGE },
    { "ARL", nullptr }, { "FRC", FRC }, { "FLR", FLR }, { "SEQ", SEQ }, { "SFL", SFL }, { "SGT", SGT }, { "SLE", SLE }, { "SNE", SNE }, { "STR", STR }, { "SSG", SSG }, { "ARR", nullptr }, { "ARA", nullptr }, { "TXL", nullptr } };
const VertexOp kScalar[32] = { { "NOP", nullptr }, { "MOV", MOV }, { "RCP", RCPv }, { "RCC", RCC }, { "RSQ", RSQv }, { "EXP", EXPv }, { "LOG", LOGv }, { "LIT", LITv }, { "BRA", nullptr }, { "BRI", nullptr }, { "CAL", nullptr }, { "CLI", nullptr },
    { "RET", nullptr }, { "LG2", LG2v }, { "EX2", EX2 }, { "SIN", SINv }, { "COS", COSv }, { "BRB", nullptr }, { "CLB", nullptr }, { "PSH", nullptr }, { "POP", nullptr } };
enum { V_ARL = 13, V_ARR = 23, V_ARA = 24, V_TXL = 25, S_BRA = 8, S_BRI = 9, S_CAL = 10, S_CLI = 11, S_RET = 12, S_BRB = 17, S_CLB = 18, S_PSH = 19, S_POP = 20 };
struct VertexWords {                                                  // one instruction of four words
    const u32* w;
    u32 bits(int word, int low, int count) const { return w[word] >> low & ((1u << count) - 1); }
    u32 vector() const { return bits(1, 22, 5); } u32 scalar() const { return bits(1, 27, 5); } bool end() const { return w[3] & 1; }
    u32 source(int k) const { return k == 0 ? (w[1] & 0xFF) << 9 | w[2] >> 23 : k == 1 ? w[2] >> 6 & 0x1FFFF : (w[2] & 63) << 11 | w[3] >> 21; }
    u32 target() const { return (bits(0, 23, 1) << 9 | bits(2, 0, 6) << 3 | bits(3, 29, 3)) % kProgram; }      // the tenth bit lies in the first word: without it a jump to 514 went to 2, and a light of 530 instructions ran in circles until its steps were used up
    bool jump() const { u32 s = scalar(); return s == S_BRA || s == S_BRI || s == S_BRB; } bool call() const { u32 s = scalar(); return s == S_CAL || s == S_CLI || s == S_CLB; }
    u32 test() const { return bits(0, 10, 3); }
};
// Vertex formats by the type field of register 0x1740
bool formatted(u32 format) { return format >> 4 & 15; }

struct VertexTranslator {
    const State& s; string body; std::bitset<64> temporaries; std::bitset<2> cc, address; u32 attributes = 0, textures = 0, outputs = 0; bool indexed_input = false, calls = false; int last = 0; std::bitset<kProgram> reached;
    const bool general = false;                                       // for all vertex formats and all outputs that are on: gpu.h
    explicit VertexTranslator(const State& state, bool g = false) : s(state), general(g) {}
    VertexWords at(u32 pc) const { return { s.step(pc % kProgram) }; }

    void reach() {                                                    // which instructions can run
        std::vector<u32> todo{ s.first_step() }; while (!todo.empty()) { u32 pc = todo.back(); todo.pop_back(); for (; pc < kProgram && !reached[pc]; pc++) { reached[pc] = true; last = std::max(last, (int)pc); VertexWords i = at(pc); bool always = i.test() == 7 && i.scalar() != S_BRB && i.scalar() != S_CLB;
            if (i.jump() || i.call()) { todo.push_back(i.target()); if (i.target() >= 512) far_jump = pc << 16 | i.target(); } calls |= i.call() || i.scalar() == S_RET; if (i.end() || (always && (i.jump() || i.scalar() == S_RET))) break; } }
    }
    Source operand(const VertexWords& i, int k) {
        u32 x = i.source(k), index = x >> 2 & 63; Source r; for (int j = 0; j < 4; j++) r.swizzle[j] = x >> (14 - 2 * j) & 3; r.negative = x >> 16 & 1; r.absolute = i.bits(0, 21 + k, 1); string a;
        bool relative = (x & 3) == 3 ? i.bits(3, 1, 1) : i.bits(0, 27, 1); if (relative && (x & 3) >= 2) { u32 which = i.bits(0, 24, 1); address[which] = true; a = "a" + n(which) + "." + kComponents[i.bits(0, 0, 2)]; }
        switch (x & 3) {
        case 2: { u32 v = i.bits(1, 8, 4); if (relative) { indexed_input = true; attributes = 0xFFFF; r.reg = "attribute_at(" + a + " + " + n(v) + ")"; } else { attributes |= 1u << v; r.reg = "v" + n(v); } break; }
        case 3: { u32 c = i.bits(1, 12, 10); r.reg = relative ? "c[(" + a + " + " + n(c) + ") & 511]" : "c[" + n(c & 511) + "]"; break; }
        default: temporaries[index] = true; r.reg = "r" + n(index);   // type 0 was never seen
        } return r;
    }
    string lookup(const VertexWords& i, const char* mask) {           // TXL: coordinates and level in operand 0, the unit where operand 1 has its register
        u32 unit = i.source(1) >> 2 & 3, format = s(0x904 + unit * 32); bool on = s(0x90C + unit * 32) >> 31; textures |= 1u << unit; Source c = operand(i, 0); u32 dimensions = on ? format >> 4 & 15 : 2; bool cube = on && format >> 2 & 1, whole = on && format >> 8 & 0x40;
        string t = "vertex_texture" + n(unit), at = cube || dimensions == 3 ? c.take("xyz") : dimensions == 1 ? c.take("x") : c.take("xy"); if (whole && !cube) at += " / " + string(dimensions == 3 ? "vec3" : dimensions == 1 ? "float" : "vec2") + "(textureSize(" + t + ", 0))";
        return "textureLod(" + t + ", " + at + ", " + c.take("w") + ")." + mask;
    }
    void one(u32 pc) {                                                // everything but jumps
        VertexWords i = at(pc); u32 v = i.vector(), sc = i.scalar(), vt = i.bits(0, 15, 6), st = i.bits(3, 7, 6), out = i.bits(3, 2, 5); bool to_output = i.bits(0, 30, 1), update = i.bits(0, 29, 1) || i.bits(0, 14, 1), saturate = i.bits(0, 26, 1); u32 ccs = i.bits(0, 25, 1);
        Condition c{ "cc" + n(ccs), i.bits(0, 13, 1) ? i.test() : 7, {} }; for (int j = 0; j < 4; j++) c.swizzle[j] = (u8)i.bits(0, 8 - 2 * j, 2); if (c.test != 7 && c.test) cc[ccs] = true;
        auto reverse = [](u32 m) { return (m >> 3 & 1) | (m >> 1 & 2) | (m << 1 & 4) | (m << 3 & 8); }; Mask vm = mask_of(reverse(i.bits(3, 13, 4))), sm = mask_of(reverse(i.bits(3, 17, 4)));
        struct Result { string value, type; std::vector<string> to; const char* mask; } results[2]; int count = 0;
        auto finish = [&](const string& value) { return saturate ? "clamp(" + value + ", 0.0, 1.0)" : value; };
        if (v == V_ARL || v == V_ARR || v == V_ARA) { if (vm.count) { string a = "a" + n(vt & 1), x = operand(i, 0).take(vm.c), type = vm.count == 1 ? "int" : "ivec" + n(vm.count); address[vt & 1] = true;
            string value = v == V_ARL ? type + "(floor(" + x + "))" : v == V_ARR ? type + "(roundEven(" + x + "))" : a + "." + vm.c + " + " + type + "(" + x + ")"; results[count++] = { value, type, { a }, vm.c }; } }
        else if (v == V_TXL || kVector[v].make) { Args a{ {}, vm.c, vm.count, true }; Result r{ "", a.type(), {}, vm.c };
            if (vt != 63) { r.to.push_back("r" + n(vt)); temporaries[vt] = true; } if (to_output && out != 31) { r.to.push_back("o" + n(out & 15)); outputs |= 1u << (out & 15); } if (update) { r.to.push_back("cc" + n(ccs)); cc[ccs] = true; }
            if (vm.count && !r.to.empty()) { if (v != V_TXL) for (int k = 0; k < 3; k++) a.s[k] = operand_if(i, k, v); r.value = finish(v == V_TXL ? lookup(i, vm.c) : kVector[v].make(a)); results[count++] = r; } }
        else if (v) body += "// unknown vector instruction " + n(v) + "\n";
        if (kScalar[sc].make) { Args a{ {}, sm.c, sm.count, true }; Result r{ "", a.type(), {}, sm.c };
            if (st != 63) { r.to.push_back("r" + n(st)); temporaries[st] = true; } else if (out != 31) { r.to.push_back("o" + n(out & 15)); outputs |= 1u << (out & 15); } if (update && !v) { r.to.push_back("cc" + n(ccs)); cc[ccs] = true; }
            if (sm.count && !r.to.empty()) { a.s[0] = operand(i, 2); r.value = finish(kScalar[sc].make(a)); results[count++] = r; } }
        else if (sc == S_PSH || sc == S_POP) { u32 w = i.bits(0, 24, 1); address[w] = true; calls = true; body += sc == S_PSH ? "address_stack[address_depth++ & 7] = a" + n(w) + ";\n" : "a" + n(w) + " = address_stack[--address_depth & 7];\n"; }
        else if (sc && !i.jump() && !i.call() && sc != S_RET) body += "// unknown scalar instruction " + n(sc) + "\n";
        bool plain = count == 1 && results[0].to.size() == 1 && results[0].value.find_first_of("(+") == string::npos; if (plain) { body += assign(results[0].to[0], results[0].mask, results[0].value, c) + "\n"; return; }
        if (!count) return; body += "{ ";                             // both halves read their operands before either writes. "precise" keeps a multiplication and an addition apart, so that all passes agree (glslang does not manage it on global variables)
        for (int k = 0; k < count; k++) body += "precise " + results[k].type + " t" + n(k) + " = " + results[k].value + "; ";
        for (int k = 0; k < count; k++) for (auto& t : results[k].to) if (t[0] != 'c') body += assign(t, results[k].mask, "t" + n(k), c) + " ";
        for (int k = 0; k < count; k++) for (auto& t : results[k].to) if (t[0] == 'c') body += assign(t, results[k].mask, "t" + n(k), c) + " "; body += "}\n";       // the condition codes last: both halves are tested against the old ones
    }
    Source operand_if(const VertexWords& i, int k, u32 v) { static const u8 use[32] = { 0, 1, 3, 5, 7, 3, 3, 3, 3, 3, 3, 3, 3, 1, 1, 1, 3, 0, 3, 3, 3, 0, 1, 1, 1, 1 }; return use[v] >> k & 1 ? operand(i, k) : Source{}; }
    string taken(const VertexWords& i) {                              // when does this jump, call or return happen? The condition counts for them even when the test bit (13) is off
        u32 sc = i.scalar(); if (sc == S_BRB || sc == S_CLB) return (s(0x1FF8) >> i.bits(3, 23, 5) & 1) == i.bits(3, 28, 1) ? "true" : "false";      // no program of this game does it, so general shaders keep it in their text
        Condition c{ "cc" + n(i.bits(0, 25, 1)), i.test(), {} }; for (int j = 0; j < 4; j++) c.swizzle[j] = (u8)i.bits(0, 8 - 2 * j, 2); if (c.test != 7 && c.test) cc[i.bits(0, 25, 1)] = true; return any(c);
    }
    // Jumps become if/else and loops when they are nested; all else goes through a list of numbered blocks.
    struct Region { u32 from, to, otherwise; bool loop; };            // [from, to); `otherwise`: where the else part starts
    bool regions(std::vector<Region>& out) {
        std::bitset<kProgram + 1> done; for (u32 j = 0; j <= (u32)last; j++) if (reached[j] && at(j).jump() && !done[j]) {
            u32 t = at(j).target(); if (t <= j) { out.push_back({ t, j + 1, 0, true }); continue; }
            Region r{ j, t, 0, false }; if (t - 1 > j && reached[t - 1] && at(t - 1).jump() && at(t - 1).target() >= t && taken(at(t - 1)) == "true") { r.otherwise = t; r.to = at(t - 1).target(); done[t - 1] = true; if (r.to == t) r.otherwise = 0; } out.push_back(r);
        }
        for (auto& a : out) for (auto& b : out) { if (&a == &b) continue; if (a.to > b.from && b.to > a.from && !(a.from <= b.from && b.to <= a.to) && !(b.from <= a.from && a.to <= b.to)) return false;     // overlap without nesting
            if (a.otherwise && b.from < a.otherwise && b.to > a.otherwise && b.from > a.from) return false; if (!a.loop && b.loop && b.from == a.from) return false; }
        return true;
    }
    void structured(const std::vector<Region>& all) {
        struct Open { u32 end, otherwise; bool loop; }; std::vector<Open> open;
        for (u32 pc = s.first_step(); pc <= (u32)last + 1; pc++) {
            while (!open.empty() && open.back().end == pc) { body += open.back().loop ? "break; }\n" : "}\n"; open.pop_back(); } if (pc > (u32)last) break;
            for (auto& o : open) if (o.otherwise == pc) body += "} else {\n";
            std::vector<u32> loops; for (auto& r : all) if (r.loop && r.from == pc) loops.push_back(r.to); std::sort(loops.rbegin(), loops.rend()); for (u32 e : loops) { body += "for (;;) {\n"; open.push_back({ e, 0, true }); }
            if (!reached[pc]) continue; VertexWords i = at(pc); one(pc);
            if (i.jump()) { u32 t = i.target(); if (t <= pc) body += "if (" + taken(i) + ") continue;\n"; else for (auto& r : all) if (!r.loop && r.from == pc) { body += "if (!(" + taken(i) + ")) {\n"; open.push_back({ r.to, r.otherwise, false }); } }        // a jump to an else part's end has no region of its own
            if (i.end() && pc != (u32)last) body += "return;\n";
        }
    }
    void numbered() {
        std::bitset<kProgram + 1> start; u32 first = s.first_step(); start[first] = true; for (u32 pc = 0; pc < kProgram; pc++) if (reached[pc]) { VertexWords i = at(pc); if (i.jump() || i.call()) start[i.target()] = start[pc + 1] = true; else if (i.scalar() == S_RET || i.end()) start[pc + 1] = true; }
        body += "int next = " + n(first) + ", stack[8], depth = 0;\nfor (int steps = 0; steps < 65536; steps++) switch (next) {\n"; bool open = false;                        // the chip ends programs that run too long
        for (u32 pc = 0; pc <= (u32)last; pc++) { if (!reached[pc]) { if (open) body += "return;\n"; open = false; continue; } if (start[pc] || !open) body += "case " + n(pc) + ":\n"; open = true; VertexWords i = at(pc); one(pc);
            if (i.jump()) body += "if (" + taken(i) + ") { next = " + n(i.target()) + "; continue; }\n"; else if (i.call()) body += "if (" + taken(i) + " && depth < 8) { stack[depth++] = " + n(pc + 1) + "; next = " + n(i.target()) + "; continue; }\n";
            else if (i.scalar() == S_RET) body += "if (" + taken(i) + ") { if (depth == 0) return; next = stack[--depth]; continue; }\n"; if (i.end()) body += "return;\n"; }
        body += "default: return;\n}\n";
    }
    string fetch(u32 k) {                                             // attribute k as vec4: missing parts are 0, 0, 0, 1
        if (general) return "any_format(" + n(k) + ", element)"; u32 f = s(0x1740 + k * 4), type = f & 7, size = std::min(f >> 4 & 15, 4u); if (!size) return "current[" + n(k) + "]"; string at = "at" + n(k), r;
        r = "int e" + n(k) + " = element; "; if (f >> 16) r += "if (stream[" + n(k) + "].z > 0) e" + n(k) + " = (frequency_modulo >> " + n(k) + " & 1u) != 0u ? e" + n(k) + " % stream[" + n(k) + "].z : e" + n(k) + " / stream[" + n(k) + "].z; ";
        r += "int " + at + " = stream[" + n(k) + "].x + e" + n(k) + " * stream[" + n(k) + "].y; v" + n(k) + " = "; body_fetch += r;
        if (type == 6) return "vec4(packed_normal(" + at + "), 1.0)"; string v = "vec4("; static const struct { const char* name; int bytes; const char* after; } kinds[8] = { { "real", 4, "" }, { "fraction", 2, "" }, { "real", 4, "" }, { "short_real", 2, "" }, { "one_byte", 1, " / 255.0" }, { "whole", 2, "" }, {}, { "one_byte", 1, "" } };
        auto& kind = kinds[type]; for (u32 j = 0; j < 4; j++) v += (j ? ", " : "") + (j < size ? string(kind.name) + "(" + at + (j ? " + " + n(j * kind.bytes) : "") + ")" + kind.after : j == 3 ? "1.0" : "0.0"); return v + ")";
    }
    string body_fetch;
    VertexShader run() {
        reach(); std::vector<Region> all; if (!calls && regions(all)) structured(all); else { calls = true; numbered(); }
        string g = "#version 450\n// vertex program\nlayout(std140, set = 0, binding = 0) uniform VertexBlock { vec4 c[512]; ivec4 stream[16]; vec4 current[16]; vec4 clip_scale, clip_offset; int first_index, base_index; uint frequency_modulo, outputs_on; float point_size; };\n"
            "layout(std430, set = 0, binding = 2) readonly restrict buffer Vertices { uint data[]; };\n";
        for (u32 t = 0; t < 4; t++) if (textures >> t & 1) { u32 f = s(0x904 + t * 32), d = s(0x90C + t * 32) >> 31 ? f >> 4 & 15 : 2; g += "layout(set = 0, binding = " + n(19 + t) + ") uniform sampler" + (d != 2 || !(f >> 2 & 1) || !(s(0x90C + t * 32) >> 31) ? d == 3 ? "3D" : d == 1 ? "1D" : "2D" : "Cube") + " vertex_texture" + n(t) + ";\n"; }
        // what the fragment program may read, always all of it, so that every pair of shaders fits: 0 and 1 colours, 2 and 3 colours of the back, 4 fog, 5..14 texture coordinates
        for (int l = 0; l < 15; l++) g += "layout(location = " + n(l) + ") out vec4 to" + n(l) + ";\n";
        u32 planes = 0; for (u32 p = 0; p < 6; p++) if (s(0x1478) >> (p * 4) & 3) planes = p + 1; g += "invariant gl_Position;\n"; if (planes) g += "out float gl_ClipDistance[" + n(planes) + "];\n";      // equal programs must give equal positions in every pass
        for (u32 r = 0; r < 64; r++) if (temporaries[r]) g += "vec4 r" + n(r) + " = vec4(0.0);\n"; for (u32 r = 0; r < 2; r++) { if (cc[r]) g += "vec4 cc" + n(r) + " = vec4(0.0);\n"; if (address[r]) g += "ivec4 a" + n(r) + " = ivec4(0);\n"; }
        for (u32 r = 0; r < 16; r++) { g += "vec4 o" + n(r) + " = vec4(0.0, 0.0, 0.0, 1.0);\n"; if (attributes >> r & 1) g += "vec4 v" + n(r) + ";\n"; }
        string load; for (u32 k = 0; k < 16; k++) if (attributes >> k & 1) { body_fetch.clear(); string v = fetch(k); load += (body_fetch.empty() ? "v" + n(k) + " = " : body_fetch) + v + ";\n"; }
        string text = "void program() {\n" + body + "}\nvoid main() {\nint element = first_index + gl_VertexIndex;\n" + load + "program();\n"; if (body.find("address_stack") != body.npos) g += "ivec4 address_stack[8]; int address_depth = 0;\n";
        if (indexed_input) { g += "vec4 attribute_at(int i) { vec4 all[16] = vec4[16]("; for (int k = 0; k < 16; k++) g += (k ? ", v" : "v") + n(k); g += "); return all[i & 15]; }\n"; }
        text += "gl_Position = vec4(o0.xyz * clip_scale.xyz + o0.w * clip_offset.xyz, o0.w);\n";
        static const struct { u8 bit, reg; } outs[15] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 14, 7 }, { 15, 8 }, { 16, 9 }, { 17, 10 }, { 18, 11 }, { 19, 12 }, { 20, 13 }, { 21, 14 }, { 12, 15 }, { 13, 6 } };     // bit of register 0x1FF4, output register
        u32 enabled = s(0x1FF4), written = 0; for (int l = 0; l < 15; l++) { bool on = enabled >> outs[l].bit & 1; if (on && outputs >> outs[l].reg & 1) written |= 1u << outs[l].bit; text += "to" + n(l) + " = " + (general && outputs >> outs[l].reg & 1 ? "(outputs_on >> " + n(outs[l].bit) + " & 1u) != 0u ? o" + n(outs[l].reg) + " : vec4(0.0, 0.0, 0.0, 1.0)" : on ? "o" + n(outs[l].reg) : "vec4(0.0, 0.0, 0.0, 1.0)") + ";\n"; }
        bool sized = enabled >> 5 & 1 && outputs >> 6 & 1; if (sized) written |= 32; text += string("gl_PointSize = ") + (general && outputs >> 6 & 1 ? "(outputs_on & 32u) != 0u ? o6.x : point_size" : sized ? "o6.x" : "point_size") + ";\n";
        for (u32 p = 0; p < planes; p++) { u32 mode = s(0x1478) >> (p * 4) & 3; string x = string(p < 3 ? "o5." : "o6.") + "yzw"[p % 3]; if (mode && outputs >> (p < 3 ? 5 : 6) & 1) written |= 64u << p; text += "gl_ClipDistance[" + n(p) + "] = " + (mode == 0 ? "1.0" : mode == 1 ? "-" + x : x) + ";\n"; }     // 1: what is below 0 is kept, 2: what is not. Seen in the game: with 1 everything on the screen is below 0
        g += helpers(text) + text + "}\n"; return { g, attributes, textures, written };
    }
};
// All that decides the GLSL, quickly: a superset of what matters, so equal numbers mean equal GLSL but not the other way round
u64 vertex_raw(const State& s) {
    Hash h(1); u32 start = s.first_step(), far_end = start, attributes = 0, units = 0; bool low = false, bits = false, relative = false;
    auto one = [&](const u32* w) { VertexWords i{ w }; h.words(w); if (i.jump() || i.call()) { u32 t = i.target(); far_end = std::max(far_end, t); low |= t < start; bits |= i.scalar() >= S_BRB; } for (int k = 0; k < 3; k++) if ((i.source(k) & 3) == 2) attributes |= 1u << i.bits(1, 8, 4); if (i.vector() == V_TXL) units |= 1u << (i.source(1) >> 2 & 3); relative |= i.bits(0, 27, 1); return i.end() || (i.scalar() == S_RET && i.test() == 7); };
    for (u32 pc = start; pc < kProgram; pc++) if (one(s.step(pc)) && pc >= far_end) break; if (low) for (u32 pc = 0; pc < start; pc++) one(s.step(pc));
    h.add(start, (u64)s(0x1478) << 32 | s(0x1FF4)); if (bits) h.add(s(0x1FF8)); if (relative) attributes = 0xFFFF;
    for (u32 k = 0; k < 16; k++) if (attributes >> k & 1) { u32 f = s(0x1740 + k * 4); h.add(k << 16 | (formatted(f) ? f & 0xFF : 0) | (f >> 16 ? 0x100 : 0)); }
    for (u32 t = 0; t < 4; t++) if (units >> t & 1) h.add(t << 16 | (s(0x90C + t * 32) >> 31 ? 0x10000000 | (s(0x904 + t * 32) & 0x40F4) : 0)); return h.done();
}

// ==== fragment programs
struct FragmentOp { const char* name = nullptr; Make make = nullptr; const char* reads[3] = {}; bool bounded = false; };                       // reads: the components of each operand it uses ("m": those of the write mask); bounded: the result cannot exceed what a half register holds
const FragmentOp* fragment_op(u32 op) {
    static FragmentOp t[0x40]; static const bool filled = [] {
        t[0x00] = { "NOP" }; t[0x01] = { "MOV", MOV, { "m" } }; t[0x02] = { "MUL", MUL, { "m", "m" } }; t[0x03] = { "ADD", ADD, { "m", "m" } }; t[0x04] = { "MAD", MAD, { "m", "m", "m" } }; t[0x05] = { "DP3", DP3, { "xyz", "xyz" } }; t[0x06] = { "DP4", DP4, { "xyzw", "xyzw" } }; t[0x07] = { "DST", DST, { "yz", "yw" } };
        t[0x08] = { "MIN", MIN, { "m", "m" } }; t[0x09] = { "MAX", MAX, { "m", "m" } }; t[0x0A] = { "SLT", SLT, { "m", "m" }, true }; t[0x0B] = { "SGE", SGE, { "m", "m" }, true }; t[0x0C] = { "SLE", SLE, { "m", "m" }, true }; t[0x0D] = { "SGT", SGT, { "m", "m" }, true }; t[0x0E] = { "SNE", SNE, { "m", "m" }, true }; t[0x0F] = { "SEQ", SEQ, { "m", "m" }, true };
        t[0x10] = { "FRC", FRC, { "m" }, true }; t[0x11] = { "FLR", FLR, { "m" } }; t[0x12] = { "KIL" }; t[0x13] = { "PK4", PK4, { "xyzw" }, true }; t[0x14] = { "UP4", UP4, { "x" }, true }; t[0x15] = { "DDX", DDX, { "m" } }; t[0x16] = { "DDY", DDY, { "m" } };
        t[0x17] = { "TEX", nullptr, {}, true }; t[0x18] = { "TXP", nullptr, {}, true }; t[0x19] = { "TXD", nullptr, {}, true }; t[0x1A] = { "RCP", RCP, { "x" } }; t[0x1B] = { "RSQ", RSQ, { "x" } }; t[0x1C] = { "EX2", EX2, { "x" } }; t[0x1D] = { "LG2", LG2, { "x" } }; t[0x1E] = { "LIT", LIT, { "xyw" } }; t[0x1F] = { "LRP", LRP, { "m", "m", "m" } };
        t[0x20] = { "STR", STR, {}, true }; t[0x21] = { "SFL", SFL, {}, true }; t[0x22] = { "COS", COS, { "x" }, true }; t[0x23] = { "SIN", SIN, { "x" }, true }; t[0x24] = { "PK2", PK2, { "xy" }, true }; t[0x25] = { "UP2", UP2, { "x" }, true }; t[0x26] = { "POW", POW, { "x", "x" } }; t[0x27] = { "PKB", PKB, { "xyzw" }, true }; t[0x28] = { "UPB", UPB, { "x" }, true };
        t[0x29] = { "PK16", PK16, { "xy" }, true }; t[0x2A] = { "UP16", UP16, { "x" }, true }; t[0x2B] = { "BEM", BEM, { "xy", "xy", "xyzw" } }; t[0x2C] = { "PKG", PKG, { "xyzw" }, true }; t[0x2D] = { "UPG", UPG, { "x" }, true }; t[0x2E] = { "DP2A", DP2A, { "xy", "xy", "x" } }; t[0x2F] = { "TXL", nullptr, {}, true }; t[0x31] = { "TXB", nullptr, {}, true };
        t[0x36] = { "REFL", REFL, { "xyz", "xyz" } }; t[0x38] = { "DP2", DP2, { "xy", "xy" } }; t[0x39] = { "NRM", NRM, { "xyz" }, true }; t[0x3A] = { "DIV", DIV, { "m", "x" } }; t[0x3B] = { "DIVSQ", DIVSQ, { "m", "x" } }; t[0x3C] = { "LIF", LIF, { "yw" } }; t[0x3D] = { "FENCT" }; t[0x3E] = { "FENCB" }; return true; }(); (void)filled;
    return op < 0x40 && t[op].name ? &t[op] : nullptr;
}
enum { F_KIL = 0x12, F_TEX = 0x17, F_TXP = 0x18, F_TXD = 0x19, F_TXL = 0x2F, F_TXB = 0x31, F_BRK = 0x40, F_CAL = 0x41, F_IF = 0x42, F_LOOP = 0x43, F_REP = 0x44, F_RET = 0x45 };
using s16 = int16_t;
struct FragmentWords {
    u32 w[4]; u16 slot; s16 constant;                                 // slot: place in the program text in units of 16 bytes, constant: number of the constant embedded after it, or -1
    u32 bits(int word, int low, int count) const { return w[word] >> low & ((1u << count) - 1); }
    u32 op() const { return bits(0, 24, 6) | w[2] >> 31 << 6; } bool lookup() const { u32 o = op(); return o == F_TEX || o == F_TXP || o == F_TXD || o == F_TXL || o == F_TXB; } bool end() const { return w[0] & 1; }
    bool has_constant() const { return !(w[2] >> 31) && ((w[1] & 3) == 2 || (w[2] & 3) == 2 || (w[3] & 3) == 2); } u32 unit() const { return bits(0, 17, 4); } u32 input() const { return bits(0, 13, 4); }
    bool reads_input() const { return !(w[2] >> 31) && ((w[1] & 3) == 1 || (w[2] & 3) == 1 || (w[3] & 3) == 1); }
    u32 else_slot() const { return (w[2] & 0x7FFFFFFF) >> 2; } u32 end_slot() const { return (w[3] & 0x7FFFFFFF) >> 2; }         // jumps are given in words from the start of the program
};
constexpr u32 kLongest = 1024;                                        // instructions and constants, 16 bytes each

struct ProgramText {                                                  // the program in the console's memory: big-endian words with their halves exchanged
    const u8* p; u8 copy[kLongest * 16];
    explicit ProgramText(const State& s) { u32 a = s(0x8E4); Space space = (a & 3) == 2 ? MAIN : LOCAL; a &= ~3u; p = s.memory->at(space, a, sizeof copy); if (p) return; p = copy;
        for (u32 k = 0; k < sizeof copy; k += 64) { const u8* q = s.memory->at(space, a + k, 64); if (q) memcpy(copy + k, q, 64); else s.memory->read(space, a + k, copy + k, 64); }      // close to the end of what is mapped, or not in one piece: what is not mapped reads as 0
    }
    void get(u32 slot, u32 w[4]) const { __m128i x = _mm_loadu_si128((const __m128i*)(p + slot * 16)); _mm_storeu_si128((__m128i*)w, _mm_shuffle_epi8(x, _mm_set_epi8(14, 15, 12, 13, 10, 11, 8, 9, 6, 7, 4, 5, 2, 3, 0, 1))); }
};
// The places after `at` that can still run although the program's end was reached before them: subroutines
u32 farthest(const FragmentWords& i) { switch (i.op()) { case F_CAL: return i.else_slot(); case F_IF: return std::max(i.else_slot(), i.end_slot()); case F_LOOP: case F_REP: return i.end_slot(); default: return 0; } }

// Register 0x1FEC, bit 0: colours leave the program as linear light and are stored with the curve of sRGB, before blending. Only for half results (so in public descriptions) and targets without floats.
bool into_light(const State& s) { return light_target || s(0x1FEC) & 0x10000; }      // the second: a pipeline that is prepared from the list of an earlier start (curve_of)
bool stores_curve(const State& s) { u32 format = s(0x208) & 31; return s(0x1FEC) & 1 && !(s(0x1D60) & 0x40) && !(format >= 11 && format <= 13); }
constexpr TextureKind kGeneralKinds[5] = { { VK_IMAGE_VIEW_TYPE_2D, false, false, false }, { VK_IMAGE_VIEW_TYPE_1D, false, false, false }, { VK_IMAGE_VIEW_TYPE_3D, false, false, false }, { VK_IMAGE_VIEW_TYPE_CUBE, false, false, false }, { VK_IMAGE_VIEW_TYPE_2D, true, false, false } };      // what general shaders can look at; the place in this list is told in texture_scale.w
int general_kind(const TextureKind& t) { for (int k = 0; k < 5; k++) if (kGeneralKinds[k].type == t.type && kGeneralKinds[k].compare == t.compare) return k; return -1; }
bool body_uses(const string& a, const string& b, const string& name) { return (a.find(name + ",") != a.npos) || (b.find(name + ",") != b.npos); }
struct FragmentTranslator {
    const State& s; std::span<const TextureKind, kTextures> kinds; string body; std::vector<FragmentWords> code; std::vector<u16> places; int index_of[kLongest + 1]; string error;
    std::bitset<64> full, half; std::bitset<2> cc; u32 textures = 0, inputs = 0, straight = 0; bool kills = false, calls = false, indexed_input = false; std::vector<int> subroutines; std::bitset<256> shared;     // straight: inputs read without perspective correction
    const bool general = false;
    FragmentTranslator(const State& state, std::span<const TextureKind, kTextures> k, bool g = false) : s(state), kinds(k), general(g) { std::fill(std::begin(index_of), std::end(index_of), -1); }

    void decode() {
        ProgramText t(s); u32 far_end = 0; for (u32 slot = 0;;) {
            if (slot >= kLongest - 1) { error = "the fragment program has no end"; return; } FragmentWords i{}; t.get(slot, i.w); i.slot = (u16)slot; i.constant = -1; index_of[slot++] = (int)code.size(); if (i.has_constant()) { i.constant = (s16)places.size(); places.push_back((u16)slot++); }
            far_end = std::max(far_end, farthest(i)); if (i.op() == F_CAL) calls = true; code.push_back(i); bool stop = i.end() || (i.op() == F_RET && i.bits(1, 18, 3) == 7); if (stop && slot > far_end) break;
        }
        if (places.size() > 512) error = "more than 512 constants in a fragment program";
    }
    // ---- half and full registers share their bits: r0 = h0 and h1. They are separate variables here; where one is read after the other was written (`shared`, in units of half registers), every write changes both.
    static u32 lane(u32 reg, u32 component) { return reg * 4 + component; }
    const char* texture_reads(const FragmentWords& i, int k, char* to) const {     // components of operand k a lookup reads
        const TextureKind& t = kinds[i.unit()]; bool deep = general || t.type == VK_IMAGE_VIEW_TYPE_3D || t.type == VK_IMAGE_VIEW_TYPE_CUBE; u32 o = i.op(); *to = 0;
        if (k == 0) { strcpy(to, deep || t.compare ? "xyz" : t.type == VK_IMAGE_VIEW_TYPE_1D ? "x" : "xy"); if (o == F_TXP) strcat(to, "w"); } else if (k == 1 && (o == F_TXB || o == F_TXL)) strcpy(to, "x"); else if (o == F_TXD) strcpy(to, deep ? "xyz" : t.type == VK_IMAGE_VIEW_TYPE_1D ? "x" : "xy"); return to;
    }
    void mark(std::bitset<256>& in_full, std::bitset<256>& in_half, u32 reg, bool is_half, u32 component) const { if (is_half) in_half[lane(reg, component)] = true; else if (reg < 32) { u32 h = lane(reg * 2 + component / 2, component % 2 * 2); in_full[h] = in_full[h + 1] = true; } }
    // The game's compiler copies full registers onto themselves right after their halves were written. That changes no bit, but would look like a mixed use here
    static bool idle(const FragmentWords& i) {
        u32 x = i.w[1]; if (i.op() != 1 || x & 3 || (x >> 2 & 0x7F) != i.bits(0, 1, 7) || x >> 17 & 1 || i.bits(1, 29, 1) || i.bits(0, 8, 1) || i.bits(0, 31, 1) || i.bits(0, 30, 1) || i.bits(2, 28, 3) || i.bits(2, 19, 3) || i.bits(0, 22, 2) > 1) return false;
        for (u32 c = 0; c < 4; c++) if (i.bits(0, 9 + c, 1) && (x >> (9 + 2 * c) & 3) != c) return false; return true;
    }
    void reads(const FragmentWords& i, std::bitset<256>& by_full, std::bitset<256>& by_half) const {
        const FragmentOp* o = fragment_op(i.op()); if (!o || idle(i)) return; Mask m = mask_of(i.bits(0, 9, 4)); char buffer[8];
        for (int k = 0; k < 3; k++) { u32 x = i.w[k + 1]; if (x & 3) continue; const char* c = i.lookup() ? texture_reads(i, k, buffer) : o->reads[k]; if (!c) continue; if (*c == 'm') c = m.c; for (; *c; c++) mark(by_full, by_half, x >> 2 & 63, x >> 8 & 1, x >> (9 + 2 * (strchr(kComponents, *c) - kComponents)) & 3); }
    }
    u32 result_register(u32 target) const { return s(0x1D60) & 0x40 ? target ? target + 1 : 0 : target ? target * 2 + 2 : 0; }       // r0 r2 r3 r4 or h0 h4 h6 h8 (r1 is for the depth)
    // Which targets are on (register 0x220) and get something. With only the second one on (2), the program's first result goes there: the game clears it that way
    u32 results_used() const {
        u32 targets = general ? 0x1F : s(0x220), on = targets == 0x1F ? 15 : targets == 0x17 ? 7 : targets == 0x13 ? 3 : targets ? 1 : 0, r = 0; bool exact = s(0x1D60) & 0x40; std::bitset<64> written;
        for (auto& i : code) { const FragmentOp* o = fragment_op(i.op()); if (o && (o->make || i.lookup()) && !i.bits(0, 30, 1) && i.bits(0, 9, 4)) { u32 reg = i.bits(0, 1, 6); bool h = i.bits(0, 7, 1); if (h == !exact) written[reg] = true; else if (h) written[reg / 2] = true; else if (reg < 32) written[reg * 2] = written[reg * 2 + 1] = true; } }
        for (u32 t = 0; t < 4; t++) if (on >> t & 1 && written[result_register(t)]) r |= 1u << t; return r;
    }
    bool alpha_test() const { return general || (s(0x304) && s(0x308) != 0x207); }
    void results(std::bitset<256>& by_full, std::bitset<256>& by_half) const { u32 used = results_used(); for (u32 t = 0; t < 4; t++) if (used >> t & 1) for (u32 c = 0; c < 4; c++) mark(by_full, by_half, result_register(t), !(s(0x1D60) & 0x40), c); if (alpha_test()) mark(by_full, by_half, 0, !(s(0x1D60) & 0x40), 3); if (s(0x1D60) & 0xE) mark(by_full, by_half, 1, false, 2); }
    void find_shared() {
        std::vector<std::bitset<256>> full_in(code.size() + 1), half_in(code.size() + 1); std::bitset<256> all_full, all_half; bool flow = false;
        auto writes = [&](const FragmentWords& i, std::bitset<256>& by_full, std::bitset<256>& by_half) { const FragmentOp* o = fragment_op(i.op()); if (o && !idle(i) && !i.bits(0, 30, 1) && (o->make || i.lookup())) for (u32 c = 0; c < 4; c++) if (i.bits(0, 9 + c, 1)) mark(by_full, by_half, i.bits(0, 1, 6), i.bits(0, 7, 1), c); };
        for (auto& i : code) { std::bitset<256> f, h; writes(i, f, h); all_full |= f; all_half |= h; flow |= i.op() >= F_BRK; }
        // Reads that may see what was last written in the other form. Branches: every write may reach every read
        auto check = [&](const std::bitset<256>& f, const std::bitset<256>& h, const std::bitset<256>& rf, const std::bitset<256>& rh) { shared |= f & rh; shared |= h & rf; };
        if (flow) { std::bitset<256> rf, rh; for (auto& i : code) reads(i, rf, rh); results(rf, rh); check(all_full, all_half, rf, rh); }
        else { std::bitset<256> f, h, rf, rh; for (auto& i : code) { rf.reset(); rh.reset(); reads(i, rf, rh); check(f, h, rf, rh); std::bitset<256> wf, wh; writes(i, wf, wh); if (i.bits(1, 18, 3) == 7) { f &= ~wh; h &= ~wf; } f |= wf; h |= wh; } rf.reset(); rh.reset(); results(rf, rh); check(f, h, rf, rh); }
        for (u32 l = 0; l < 256; l += 2) if (shared[l] || shared[l + 1]) shared[l] = shared[l + 1] = true;       // whole components of the full register
    }
    string synchronise(u32 reg, bool is_half, const Mask& m) {        // after a write
        string r; for (const char* c = m.c; *c; c++) { u32 k = (u32)(strchr(kComponents, *c) - kComponents); if (is_half) { if (!shared[lane(reg, k)]) continue; if (c > m.c && (strchr(kComponents, c[-1]) - kComponents) / 2 == k / 2) continue; string part = string("r") + n(reg / 2) + "." + kComponents[(reg & 1) * 2 + k / 2]; full[reg / 2] = true; r += " " + part + " = uintBitsToFloat(packHalf2x16(h" + n(reg) + (k < 2 ? ".xy" : ".zw") + "));"; }
            else if (reg < 32 && shared[lane(reg * 2 + k / 2, k % 2 * 2)]) { half[reg * 2 + k / 2] = true; r += " h" + n(reg * 2 + k / 2) + (k % 2 ? ".zw" : ".xy") + " = unpackHalf2x16(floatBitsToUint(r" + n(reg) + "." + kComponents[k] + "));"; } } return r;
    }
    // ---- operands
    string input(const FragmentWords& i) {
        u32 a = i.input(); if (i.bits(3, 30, 1) && a >= 4 && a < 14) { indexed_input = true; inputs |= 0x3FF0; int shift = (int)(i.bits(3, 19, 11) << 21) >> 21; return "coordinate_at(loop_index + " + n(shift) + ")"; }     // assumed: the shift counts from texture coordinate 0. No program here does it
        inputs |= 1u << a; if (i.bits(3, 31, 1) && a <= 13) { straight |= 1u << a; return "g" + n(a); } return "f" + n(a);
    }
    Source operand(const FragmentWords& i, int k) {
        u32 x = i.w[k + 1]; Source r; for (int j = 0; j < 4; j++) r.swizzle[j] = x >> (9 + 2 * j) & 3; r.negative = x >> 17 & 1; r.absolute = k == 0 ? i.bits(1, 29, 1) : i.bits(k + 1, 18, 1);
        // Operands can be limited (4: to 0..1, seen as "saturate" all over the game's programs). 5 stands at every NRM and comparison with fp16 operands and changes nothing; without a mark, a fixed point instruction limits its operands to its own range
        u32 limit = i.bits(2, 19 + 3 * k, 3), precision = i.bits(0, 22, 2); r.limit = limit == 5 ? 0 : limit ? std::min(limit, 4u) : precision >= 2 ? precision : 0;
        switch (x & 3) { case 0: { u32 reg = x >> 2 & 63; bool h = x >> 8 & 1; (h ? half : full)[reg] = true; r.reg = (h ? "h" : "r") + n(reg); break; } case 1: r.reg = input(i); break; default: r.reg = i.constant >= 0 ? "c[" + n(i.constant) + "]" : "vec4(0.0)"; }
        return r;
    }
    Condition test(const FragmentWords& i) { u32 which = i.bits(1, 31, 1); Condition c{ "cc" + n(which), i.bits(1, 18, 3), {} }; for (int j = 0; j < 4; j++) c.swizzle[j] = (u8)i.bits(1, 21 + 2 * j, 2); if (c.test && c.test != 7) cc[which] = true; return c; }
    // ---- textures
    // General shaders do not know what kind of picture a unit has: they name the unit once for each kind and look at the one that is there. Only lookups with three different coordinates can mean a cube, a volume or a comparison
    static const char* kind_name(const TextureKind& t) { return t.compare ? "Shadow" : t.type == VK_IMAGE_VIEW_TYPE_1D ? "1D" : t.type == VK_IMAGE_VIEW_TYPE_3D ? "3D" : t.type == VK_IMAGE_VIEW_TYPE_CUBE ? "Cube" : ""; }
    int looks = 0; u32 flat_units = 0;                                // flat_units: some lookup of that unit has not three coordinates
    string any_lookup(const FragmentWords& i, const Mask& m, const string& type) {
        const Source c = operand(i, 0); bool three = c.swizzle[0] != c.swizzle[1] && c.swizzle[0] != c.swizzle[2] && c.swizzle[1] != c.swizzle[2]; if (!three) flat_units |= 1u << i.unit(); const string to = "look" + n(looks++); body += type + " " + to + "; switch (int(texture_scale[" + n(i.unit()) + "].w) >> 2) {\n";
        for (int k = 1; k < (three ? 5 : 2); k++) body += "case " + n(k) + ": " + to + " = " + lookup(i, m.c, kGeneralKinds[k]) + "; break;\n"; body += "default: " + to + " = " + lookup(i, m.c, kGeneralKinds[0]) + "; }\n"; return to;
    }
    string lookup(const FragmentWords& i, const char* mask, const TextureKind& t) {
        u32 u = i.unit(), o = i.op(); textures |= 1u << u; char which[8]; Source c = operand(i, 0); string name = "texture" + n(u) + (general ? kind_name(t) : ""), scale = "texture_scale[" + n(u) + "].", divide = o == F_TXP ? " / away(" + c.take("w") + ")" : "";
        bool cube = t.type == VK_IMAGE_VIEW_TYPE_CUBE, deep = t.type == VK_IMAGE_VIEW_TYPE_3D, line = t.type == VK_IMAGE_VIEW_TYPE_1D; string at;
        if (line) at = c.take("x") + divide + " * " + scale + "x"; else if (cube) at = c.take("xyz"); else at = c.take("xy") + divide + " * " + scale + "xy";
        // What is compared is held to 0..1: the chip's depth is a whole number of 24 or 16 bits and ends at 1, and Vulkan does the same for such pictures (D24, D16), but not for depth in floats, which AMD's cards need. A game's own depths in floats (formats 91 and 93) go above 1 and are left alone:
        // texture_scale.z is 4 higher for them. Without it everything behind the far end of a lamp lay in shade there, with straight edges on the screen where the lamp's tile ended (a Radeon 780M and the Steam Deck, 1 January 2027; right on NVIDIA)
        if (t.compare && !deep) { string depth = cube ? c.take("z") : "held(" + c.take("z") + divide + ", " + scale + "z)"; at = cube ? "vec4(" + at + ", 1.0)" : line ? "vec3(" + at + ", 0.0, " + depth + ")" : "vec3(" + at + ", " + depth + ")"; } else if (deep) at = "vec3(" + at + ", " + c.take("z") + divide + " * " + scale + "z)";     // a cube has no room for the depth: never compared by this game
        string r; if (o == F_TXB) r = "texture(" + name + ", " + at + ", " + operand(i, 1).take("x") + ")"; else if (o == F_TXL && !(t.compare && cube)) r = "textureLod(" + name + ", " + at + ", " + operand(i, 1).take("x") + ")";
        else if (o == F_TXD) { strcpy(which, cube || deep ? "xyz" : line ? "x" : "xy"); string dx = operand(i, 1).take(which), dy = operand(i, 2).take(which); if (line) { dx += " * " + scale + "x"; dy += " * " + scale + "x"; } else if (!cube) { dx += " * " + scale + which; dy += " * " + scale + which; } r = "textureGrad(" + name + ", " + at + ", " + dx + ", " + dy + ")"; }
        else r = "texture(" + name + ", " + at + ")";
        if (t.compare && !deep) return mask[1] ? "vec" + n((int)strlen(mask)) + "(" + r + ")" : r;               // 1 = the comparison is true, in every component
        if (general) return "converted(" + r + ", int(texture_scale[" + n(u) + "].w))." + mask; if (t.is_signed) r = "(" + r + " * 2.0 - 1.0)"; if (t.gamma) r = "from_srgb(" + r + ")"; return r + "." + mask;
    }
    // ---- one instruction, without branches
    void one(const FragmentWords& i) {
        u32 op = i.op(); const FragmentOp* o = fragment_op(op); if (!o) { body += "// unknown instruction " + n(op) + "\n"; error = "fragment instruction " + n(op) + " is not supported"; return; } Condition c = test(i); Mask m = mask_of(i.bits(0, 9, 4));
        if (op == F_KIL) { kills = true; body += "if (" + any(c) + ") demote;\n"; return; }      // its write mask is always xy and means nothing
        if ((!o->make && !i.lookup()) || idle(i)) return;           // NOP and the fences
        bool none = i.bits(0, 30, 1), update = i.bits(0, 8, 1), is_half = i.bits(0, 7, 1), saturate = i.bits(0, 31, 1); u32 reg = i.bits(0, 1, 6), scale = i.bits(2, 28, 3), precision = i.bits(0, 22, 2); if ((none && !update) || !m.count) return;
        Args a{ {}, m.c, m.count, false }; string value; if (i.lookup()) { value = general ? any_lookup(i, m, a.type()) : lookup(i, m.c, kinds[i.unit()]); if (i.bits(0, 21, 1)) value += " * 2.0 - 1.0"; } else { for (int k = 0; k < 3; k++) if (o->reads[k]) a.s[k] = operand(i, k); value = o->make(a); }
        static const char* const factors[8] = { "", "2.0", "4.0", "8.0", "", "0.5", "0.25", "0.125" }; if (*factors[scale]) value = "(" + value + ") * " + factors[scale];
        if (saturate) value = "clamp(" + value + ", 0.0, 1.0)"; else if (precision == 2) value = "clamp(" + value + ", -2.0, 1.9990234375)"; else if (precision == 3) value = "clamp(" + value + ", -1.0, 1.0)";
        else if ((precision == 1 || (is_half && !none)) && !(o->bounded && (!scale || scale > 4)) && !(op == 1 && !(i.w[1] & 3) && i.w[1] >> 8 & 1 && (!scale || scale > 4))) value = "clamp(" + value + ", -65504.0, 65504.0)";      // the largest half; NV_fragment_program lets fp16 overflow to infinity instead, which would only make NaNs here
        string to = (is_half ? "h" : "r") + n(reg); string sync; if (!none) { (is_half ? half : full)[reg] = true; sync = synchronise(reg, is_half, m); }
        if (!update && (sync.empty() || c.test == 7)) { body += assign(to, m.c, value, c) + sync + "\n"; return; }
        body += "{ " + a.type() + " t = " + value + "; "; u32 which = i.bits(1, 30, 1); string after;
        if (update) { cc[which] = true; if (none || c.test == 7 || c.cc != "cc" + n(which)) body += assign("cc" + n(which), m.c, "t", c) + " "; else after = assign("cc" + n(which), m.c, "t", c) + " "; }                // the test uses the condition from before
        if (!none) { if (sync.empty() || c.test == 7) { body += assign(to, m.c, "t", c) + sync + " "; }
            else for (int j = 0; j < m.count; j++) { char one_c[2] = { m.c[j], 0 }; body += "if (" + condition(c, one_c) + ") { " + to + "." + one_c + " = t" + (m.count == 1 ? "" : string(".") + kComponents[j]) + ";" + synchronise(reg, is_half, Mask{ { m.c[j] }, 1 }) + " } "; } }
        body += after + "}\n";
    }
    // ---- branches: nested by construction
    void block(int from, bool main) {
        struct Open { u32 end, otherwise; bool loop; }; std::vector<Open> open; int loops = 0;
        for (int k = from; k < (int)code.size(); k++) { const FragmentWords& i = code[k]; u32 op = i.op();
            while (!open.empty() && open.back().end <= i.slot) { body += "}\n"; loops -= open.back().loop; open.pop_back(); } if (!open.empty() && !open.back().loop && open.back().otherwise == i.slot) body += "} else {\n";
            string c = op >= F_BRK ? any(test(i)) : ""; int sub = op == F_CAL && i.else_slot() < kLongest ? index_of[i.else_slot()] : -1;
            switch (op) {
            case F_BRK: if (loops) body += "if (" + c + ") break;\n"; break;
            case F_CAL: if (sub < 0) { error = "a call into the middle of an instruction"; return; } if (std::find(subroutines.begin(), subroutines.end(), sub) == subroutines.end()) subroutines.push_back(sub); body += "if (" + c + ") sub" + n(sub) + "();\n"; break;
            case F_IF: body += "if (" + c + ") {\n"; open.push_back({ i.end_slot(), i.else_slot() < i.end_slot() ? i.else_slot() : ~0u, false }); break;
            case F_LOOP: case F_REP: { string x = n(k); body += "if (" + c + ") for (int count" + x + " = 0" + (op == F_LOOP ? ", loop_index = " + n(i.bits(2, 10, 8)) : "") + "; count" + x + " < " + n(i.bits(2, 2, 8)) + "; count" + x + "++" + (op == F_LOOP ? ", loop_index += " + n(i.bits(2, 19, 8)) : "") + ") {\n"; open.push_back({ i.end_slot(), ~0u, true }); loops++; break; }
            case F_RET: if (c == "true" && open.empty()) return; body += "if (" + c + ") return;\n"; break;
            default: if (op > F_RET) { error = "fragment instruction " + n(op) + " is not supported"; return; } one(i); }
            if (i.end()) { while (!open.empty() && open.back().end <= (u32)i.slot + 1 + (i.constant >= 0)) { body += "}\n"; open.pop_back(); } if (open.empty()) return; body += main ? "return;\n" : "ended = true; return;\n"; }
        }
        for (size_t k = 0; k < open.size(); k++) body += "}\n";
    }
    bool recursive(int sub, std::vector<int>& path) {
        if (std::find(path.begin(), path.end(), sub) != path.end()) return true; path.push_back(sub);
        for (int k = sub; k < (int)code.size(); k++) { if (code[k].op() == F_CAL && code[k].else_slot() < kLongest && index_of[code[k].else_slot()] >= 0 && recursive(index_of[code[k].else_slot()], path)) return true; if (code[k].end() || (code[k].op() == F_RET && code[k].bits(1, 18, 3) == 7)) break; } path.pop_back(); return false;
    }
    string input_text(u32 a) const {                                  // the value of input a as vec4
        u32 control = a >= 4 && a <= 13 ? s(0xB40 + (a - 4) * 4) : 0;
        switch (a) {
        case 0: return "vec4(gl_FragCoord.xy * position_scale.xy + position_scale.zw, gl_FragCoord.zw)";         // w is 1/w of the vertex: the game divides by it to get distances
        case 1: case 2: return s(0x142C) ? "gl_FrontFacing ? from" + n(a - 1) + " : from" + n(a + 1) : "from" + n(a - 1);
        case 3: return "vec4(from4.x, " + fog() + ", 0.0, 1.0)";
        case 14: return "vec4(gl_FrontFacing ? 1.0 : -1.0, 0.0, 0.0, 1.0)";
        case 15: return "vec4(0.0)";
        default: { u32 sprite = s(0x1EE8); if (s(0x1808) == 1 && sprite & 1 && sprite >> (a + 4) & 1) return "vec4(gl_PointCoord, 0.0, 1.0)"; if (general) return "(modes >> " + n(a) + " & 1u) != 0u ? vec4(from" + n(a + 1) + ".xy, 0.0, 1.0) : from" + n(a + 1); return control & 1 ? "vec4(from" + n(a + 1) + ".xy, 0.0, 1.0)" : "from" + n(a + 1); }
        }
    }
    string fog() const {                                              // fog.y and fog.z are registers 0x8D0 and 0x8D4; the constants undo the bias the libraries put into them
        string line = "(fog.z * from4.x + fog.y", far_line = "(fog.z * abs(from4.x) + fog.y"; auto limit = [](const string& x) { return "clamp(" + x + ", 0.0, 1.0)"; };
        switch (s(0x8CC)) { case 0x2601: return limit(line + " - 1.0)"); case 0x0804: return limit(far_line + " - 1.0)"); case 0x0800: return limit("exp(11.084 * " + line + " - 1.5))"); case 0x0802: return limit("exp(11.084 * " + far_line + " - 1.5))");
        case 0x0801: case 0x0803: { string x = "4.709 * " + (s(0x8CC) == 0x801 ? line : far_line) + " - 1.5)"; return limit("exp(-(" + x + ") * (" + x + "))"); } default: return "0.0"; }
    }
    FragmentShader run() {
        decode(); FragmentShader r{}; if (!error.empty()) { r.glsl = "#error " + error + "\n"; return r; } find_shared(); block(0, true); string functions, prototypes; string main_body = std::move(body);
        for (size_t k = 0; k < subroutines.size() && error.empty(); k++) { body.clear(); block(subroutines[k], false); prototypes += "void sub" + n(subroutines[k]) + "();\n"; functions += "void sub" + n(subroutines[k]) + "() {\n" + body + "}\n"; std::vector<int> path; if (recursive(subroutines[k], path)) error = "a fragment subroutine calls itself"; }
        if (!error.empty()) { r.glsl = "#error " + error + "\n"; return r; }
        u32 control = s(0x1D60), used = results_used(); bool exact = control & 0x40; string end, declared; auto& regs = exact ? full : half; const char letter = exact ? 'r' : 'h';
        if (alpha_test()) { u32 f = s(0x308) & 7; static const char* const pass[] = { "", "<", "==", "<=", ">", "!=", ">=" }; regs[0] = true; if (general) end += string("if (!alpha_passes(") + letter + "0.w)) discard;\n"; else if (f == 2 || f == 5) end += string("if (") + (f == 2 ? "!" : "") + "alpha_equal(" + letter + "0.w)) discard;\n"; else end += f ? string("if (!(") + letter + "0.w " + pass[f] + " alpha_reference)) discard;\n" : "discard;\n"; r.discards = true; }
        for (u32 t = 0; t < 4; t++) if (used >> t & 1) { const u32 to = t, reg = result_register(t);      /* target B alone is bound as the first one (bind in rsx.cpp) */ r.colours |= 1u << to; regs[reg] = true; declared += "layout(location = " + n(to) + ") out vec4 target" + n(to) + ";\n"; const char* curve = general && !exact ? "stored(" : !general && stores_curve(s) ? "to_srgb(" : ""; end += "target" + n(to) + " = " + curve + letter + n(reg) + (*curve ? ");\n" : ";\n"); }
        if (r.colours & 1 && (general ? scene_two_samples_ever || scene_two_samples : into_light(s))) end += string(general ? "if ((modes & 0x10000u) != 0u) " : "") + "target0 = vec4(max(target0.rgb, vec3(0.0)), clamp(target0.a, 0.0, 1.0));\n" + (scene_glow ? string(general ? "if ((modes & 0x10000u) != 0u) " : "") + "{ float glow_ = max(target0.r, max(target0.g, target0.b)) * (fog.w < 0.0 ? target0.a : 1.0); target0.rgb *= 1.0 + abs(fog.w) * glow_ * glow_; }\n" : string());      // light_scene.inc: a target with floats in place of 8 bits. Colours may be brighter than white in it, but what blends must not leave its range
        if (control & 0xE) { r.writes_depth = true; full[1] = true; end += "gl_FragDepth = r1.z;\n"; }
        if (end.empty() && !kills) { r.glsl = "#version 450\n// a fragment program without any result\nvoid main() {}\n"; return r; }        // depth only passes: one shader for all of them
        string g = "#version 450\n"; if (kills) g += "#extension GL_EXT_demote_to_helper_invocation : require\n"; g += "// fragment program, constants at"; for (u16 p : places) g += " " + n(p); g += "\n";                        // in the text, so that programs with constants at other places do not count as equal
        g += "layout(std140, set = 0, binding = 1) uniform FragmentBlock { vec4 c[512]; vec4 texture_scale[16]; vec4 position_scale; vec4 fog, fog_colour; float alpha_reference; uint stipple" + string(general || end.find("alpha_equal(") != string::npos ? ", alpha_function, modes" : "") + "; };\n";
        if (general) for (u32 u = 0; u < 16; u++) for (int k = 0; k < (textures >> u & 1 ? 5 : 0); k++) if (const string name = "texture" + n(u) + kind_name(kGeneralKinds[k]); body_uses(main_body, functions, name)) g += "layout(set = 0, binding = " + n(3 + u) + ") uniform sampler" + (k == 1 ? "1D" : k == 2 ? "3D" : k == 3 ? "Cube" : k == 4 ? "2DShadow" : "2D") + " " + name + ";\n";
        for (u32 u = 0; u < 16; u++) if (!general && textures >> u & 1) { const TextureKind& t = kinds[u]; bool cube = t.type == VK_IMAGE_VIEW_TYPE_CUBE, deep = t.type == VK_IMAGE_VIEW_TYPE_3D; g += "layout(set = 0, binding = " + n(3 + u) + ") uniform sampler" + (cube ? "Cube" : deep ? "3D" : t.type == VK_IMAGE_VIEW_TYPE_1D ? "1D" : "2D") + (t.compare && !deep ? "Shadow" : "") + " texture" + n(u) + ";\n"; }
        u32 from = 0; for (u32 a = 1; a <= 13; a++) if (inputs >> a & 1) { from |= a < 3 ? 1u << (a - 1) | (s(0x142C) ? 4u << (a - 1) : 0) : 1u << (a + 1); }
        for (u32 l = 0; l < 15; l++) if (from >> l & 1) { bool flat = l < 4 && s(0x368) == 0x1D00, centre = !general && l >= 5 && s(0xB40 + (l - 5) * 4) & 0x10; g += "layout(location = " + n(l) + ") " + (flat ? "flat " : centre ? "centroid " : "") + "in vec4 from" + n(l) + ";\n"; }
        g += declared; for (u32 k = 0; k < 64; k++) { if (full[k]) g += "vec4 r" + n(k) + " = vec4(0.0);\n"; if (half[k]) g += "vec4 h" + n(k) + " = vec4(0.0);\n"; } for (u32 k = 0; k < 2; k++) if (cc[k]) g += "vec4 cc" + n(k) + " = vec4(0.0);\n";
        string start; for (u32 a = 0; a < 16; a++) if (inputs >> a & 1) { g += "vec4 f" + n(a) + ";\n"; start += "f" + n(a) + " = " + input_text(a) + ";\n"; if (straight >> a & 1) { g += "vec4 g" + n(a) + ";\n"; start += "g" + n(a) + " = f" + n(a) + " * gl_FragCoord.w;\n"; } }       // without perspective correction: the value divided by w, good enough for directions
        bool ends_early = functions.find("ended = true") != functions.npos; if (ends_early) g += "bool ended = false;\n"; if (indexed_input) g += "vec4 coordinate_at(int i) { vec4 all[10] = vec4[10](f4, f5, f6, f7, f8, f9, f10, f11, f12, f13); return i >= 0 && i < 10 ? all[i] : vec4(0.0); }\n";
        if (ends_early) for (string* t : { &main_body, &functions }) for (size_t p = 0; (p = t->find("sub", p)) != t->npos; p++) if (p >= 2 && (*t)[p - 2] == ')') { size_t e = t->find(";", p); t->insert(p, "{ "); t->insert(e + 3, " if (ended) return; }"); p = e + 3; }
        string text = "void program() {\n" + main_body + "}\nvoid main() {\n" + start + "program();\n" + end + "}\n"; g += helpers(functions + text) + prototypes + functions + text; r.discards |= kills; r.textures = textures; for (const FragmentWords& i : code) if (i.lookup()) r.components[i.unit()] |= i.bits(0, 8, 1) || i.bits(0, 30, 1) || !i.bits(0, 9, 4) ? 15 : i.bits(0, 9, 4); r.flat_units = flat_units; r.glsl = std::move(g); r.constants = std::move(places); return r;
    }
};
u64 fragment_raw(const State& s, std::span<const TextureKind, kTextures> kinds) {
    ProgramText t(s); Hash h(2); u32 far_end = 0, units = 0, inputs = 0; bool relative = false;
    for (u32 slot = 0; slot < kLongest - 1;) { FragmentWords i; t.get(slot++, i.w); h.words(i.w); if (i.has_constant()) slot++; if (i.lookup()) units |= 1u << i.unit(); if (i.reads_input()) { inputs |= 1u << i.input(); relative |= i.w[3] >> 30 & 1; } far_end = std::max(far_end, farthest(i)); if ((i.end() || (i.op() == F_RET && i.bits(1, 18, 3) == 7)) && slot > far_end) break; }
    h.add((u64)(s(0x1D60) & 0x4E) << 32 | (u64)stores_curve(s) << 63 | (u64)into_light(s) << 62 | s(0x220), s(0x304) ? s(0x308) | 0x100000000 : 0); if (relative) inputs |= 0x3FF0;
    if (inputs & 6) h.add(s(0x142C) != 0, s(0x368) == 0x1D00); if (inputs & 8) h.add(s(0x8CC)); if (inputs & 0x3FF0) { u64 control = 0; for (u32 a = 4; a < 14; a++) if (inputs >> a & 1) { u64 c = s(0xB40 + (a - 4) * 4); control |= ((c & 1) | (c & 0x10) << 12) << (a - 4); } h.add(control, s(0x1808) == 1 ? s(0x1EE8) : 0); }
    for (u32 u = 0; u < 16; u++) if (units >> u & 1) { const TextureKind& k = kinds[u]; h.add((u64)u << 32 | (u32)k.type << 8 | (u32)k.compare << 2 | (u32)k.is_signed << 1 | (u32)k.gamma); } return h.done();
}

// The key is a hash of the GLSL itself, so that equal keys and equal GLSL are the same thing; the quick hash of the inputs remembers it.
template <class Shader> struct Known {
    SRWLOCK lock = SRWLOCK_INIT; std::unordered_map<u64, u64> keys; u64 last = 0; Shader shader; bool any = false;
    template <class Translate> u64 key(u64 raw, u64 seed, const Translate& translate) {
        static thread_local struct { u64 raw, key; } near_[512]; auto& n = near_[raw >> 55]; if (n.raw == raw && n.key) return n.key; const u64 k = search(raw, seed, translate); n = { raw, k }; return k;      // what a thread asked for lately; an answer never changes
    }
    template <class Translate> u64 search(u64 raw, u64 seed, const Translate& translate) {
        AcquireSRWLockShared(&lock); auto i = keys.find(raw); bool found = i != keys.end(); u64 k = found ? i->second : 0; ReleaseSRWLockShared(&lock); if (found) return k;
        Shader x = translate(); Hash h(seed); h.text(x.glsl); k = h.done(); AcquireSRWLockExclusive(&lock); keys[raw] = k; last = raw; shader = std::move(x); any = true; ReleaseSRWLockExclusive(&lock); return k;
    }
    template <class Translate> Shader get(u64 raw, const Translate& translate) {                             // usually asked for right after its key
        AcquireSRWLockShared(&lock); bool same = any && last == raw; Shader x; if (same) x = shader; ReleaseSRWLockShared(&lock); return same ? x : translate();
    }
};
Known<VertexShader> known_vertex; Known<FragmentShader> known_fragment;

// ==== the compiler: libshaderc_shared.dll through its C interface (it needs no other DLL)
struct Compiler {
    void* (*compiler_initialize)(); void* (*options_initialize)(); void (*options_optimise)(void*, int); void (*options_environment)(void*, int, u32); void (*options_spirv)(void*, int); void* (*into_spirv)(void*, const char*, size_t, int, const char*, const char*, void*);
    void (*result_release)(void*); size_t (*result_length)(void*); int (*result_status)(void*); const char* (*result_bytes)(void*); const char* (*result_error)(void*); void *compiler, *options; string trouble;
    Compiler() {
        wchar_t path[1024]; DWORD length = GetModuleFileNameW(nullptr, path, 900); while (length && path[length - 1] != L'\\') length--; wcscpy(path + length, L"libshaderc_shared.dll");
        HMODULE m = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); DWORD why = GetLastError(); if (!m && GetEnvironmentVariableW(L"TMX_SHADERC", path, 1000)) m = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!m) { trouble = "libshaderc_shared.dll cannot be loaded from the program's folder (Windows error " + std::to_string(why) + ")"; return; } bool all = true;
        auto get = [&](auto& f, const char* name) { f = (std::remove_reference_t<decltype(f)>)(void*)GetProcAddress(m, name); all &= f != nullptr; };
        get(compiler_initialize, "shaderc_compiler_initialize"); get(options_initialize, "shaderc_compile_options_initialize"); get(options_optimise, "shaderc_compile_options_set_optimization_level"); get(options_environment, "shaderc_compile_options_set_target_env"); get(options_spirv, "shaderc_compile_options_set_target_spirv");
        get(into_spirv, "shaderc_compile_into_spv"); get(result_release, "shaderc_result_release"); get(result_length, "shaderc_result_get_length"); get(result_status, "shaderc_result_get_compilation_status"); get(result_bytes, "shaderc_result_get_bytes"); get(result_error, "shaderc_result_get_error_message");
        if (!all) { trouble = "libshaderc_shared.dll lacks functions"; return; } compiler = compiler_initialize(); options = options_initialize(); if (!compiler || !options) { trouble = "the shader compiler does not start"; return; }
        options_environment(options, 0, 1u << 22 | 3u << 12); options_spirv(options, 0x010600); options_optimise(options, 0);                              // Vulkan 1.3, SPIR-V 1.6. Its optimiser stays off: measured with the game's shaders it takes 10 ms for each and saves the driver less than 5
    }
    std::vector<u32> run(const string& glsl, bool vertex, string* error) {                                   // the compiler and its options are only read here: any number of threads
        if (!trouble.empty()) { if (error) *error = trouble; return {}; } void* r = into_spirv(compiler, glsl.data(), glsl.size(), vertex ? 0 : 1, vertex ? "vertex" : "fragment", "main", options); if (!r) { if (error) *error = "the shader compiler has no memory"; return {}; }
        std::vector<u32> words; if (result_status(r) == 0) { words.resize(result_length(r) / 4); memcpy(words.data(), result_bytes(r), words.size() * 4); } else if (error) { *error = result_error(r); if (error->empty()) *error = "the shader compiler failed"; } result_release(r); return words;
    }
};

static Compiler& compiler() { static Compiler c; return c; }

// ==== the store: a file for every shader. A file is written under a name of its own and then renamed, so nobody ever sees half of one; whoever comes last wins, with the same contents.
struct FileHead { u32 magic, version; u64 key[2], check; u32 words, unused; }; constexpr u32 kMagic = 0x56535854;      // "TXSV"
SRWLOCK store_lock = SRWLOCK_INIT; string store_folder;
u64 check_words(const std::vector<u32>& w) { Hash h(3); for (size_t i = 0; i + 4 <= w.size(); i += 4) h.words(&w[i]); for (size_t i = w.size() & ~size_t(3); i < w.size(); i++) h.add(w[i]); h.add(w.size()); return h.done(); }
std::wstring wide_path(const string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
bool store_read(const string& name, const u64 key[2], std::vector<u32>& words) {
    HANDLE f = CreateFileW(wide_path(name).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false; FileHead h{}; DWORD got = 0; LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && ReadFile(f, &h, sizeof h, &got, nullptr) && got == sizeof h && h.magic == kMagic && h.version == kVersion && h.key[0] == key[0] && h.key[1] == key[1] && h.words && (u64)size.QuadPart == sizeof h + (u64)h.words * 4;
    if (ok) { words.resize(h.words); ok = ReadFile(f, words.data(), h.words * 4, &got, nullptr) && got == h.words * 4 && check_words(words) == h.check; } CloseHandle(f); if (!ok) words.clear(); return ok;
}
bool store_write(const string& name, const u64 key[2], const std::vector<u32>& words) {
    static std::atomic<u32> count{ 0 }; std::wstring to = wide_path(name), part = to + L"." + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(count++) + L".part"; HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
    FileHead h{ kMagic, kVersion, { key[0], key[1] }, check_words(words), (u32)words.size(), 0 }; DWORD a = 0, b = 0; bool ok = WriteFile(f, &h, sizeof h, &a, nullptr) && WriteFile(f, words.data(), (DWORD)words.size() * 4, &b, nullptr) && a == sizeof h && b == words.size() * 4; CloseHandle(f);
    if (ok && MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return true; const DWORD why = GetLastError(); DeleteFileW(part.c_str()); SetLastError(why); return false;       // a full disk, or somebody else has the same file open: a shader of theirs is as good
}
}

// ---- the interface
u64 vertex_key(const State& s) { return known_vertex.key(vertex_raw(s), 11, [&] { return VertexTranslator(s).run(); }); }
u64 fragment_key(const State& s, std::span<const TextureKind, kTextures> k) { return known_fragment.key(fragment_raw(s, k), 12, [&] { return FragmentTranslator(s, k).run(); }); }
// ---- general shaders, and programs without what their shaders depend on (gpu.h)
bool scene_marked = false, scene_halves = false, scene_glow = false; bool scene_two_samples = false, light_target = false;                 // the first: the game says so (game.cpp)
bool scene_two_samples_ever = false;                                  // one of the game's programs has such a scene: said by the game before main begins (a variable that is set at the start), so that the general shaders have one text for all programs and are prepared once for all of them
u32 curve_of(const State& s) { return (u32)stores_curve(s) | (u32)into_light(s) << 16; }
VertexShader general_vertex(const State& s) { return VertexTranslator(s, true).run(); }
FragmentShader general_fragment(const State& s) { static const TextureKind none[kTextures]{}; return FragmentTranslator(s, none, true).run(); }
void general_values(const State& s, std::span<const TextureKind, kTextures> k, VertexBlock& v, FragmentBlock& f) {
    for (u32 i = 0; i < kAttributes; i++) v.attribute[i][3] = s(0x1740 + i * 4) & 0xFF; v.outputs_on = s(0x1FF4); f.alpha_function = s(0x304) ? s(0x308) & 7 : 7; f.modes = (into_light(s) ? 0x10000u : 0u) | stores_curve(s) | ((s(0x208) & 31) < 11 || (s(0x208) & 31) > 13) << 1;
    for (u32 a = 4; a < 14; a++) f.modes |= (s(0xB40 + (a - 4) * 4) & 1) << a; for (u32 i = 0; i < kTextures; i++) f.texture_scale[i][3] = (float)(k[i].gamma | k[i].is_signed << 1 | std::max(0, general_kind(k[i])) << 2);
}
bool general_fits(const FragmentShader& g, std::span<const TextureKind, kTextures> k) { for (u32 u = 0; u < kTextures; u++) if (g.textures >> u & 1) { int x = general_kind(k[u]); if (x < 0 || (x > 1 && g.flat_units >> u & 1)) return false; } return true; }
u64 vertex_code(const State& s, u32& attributes, u32& units) {        // the same walk as vertex_raw
    Hash h(5); u32 start = s.first_step(), far_end = start; bool low = false, relative = false; attributes = units = 0;
    auto one = [&](const u32* w) { VertexWords i{ w }; h.words(w); if (i.jump() || i.call()) { u32 t = i.target(); far_end = std::max(far_end, t); low |= t < start; } for (int k = 0; k < 3; k++) if ((i.source(k) & 3) == 2) attributes |= 1u << i.bits(1, 8, 4); if (i.vector() == V_TXL) units |= 1u << (i.source(1) >> 2 & 3); relative |= i.bits(0, 27, 1); return i.end() || (i.scalar() == S_RET && i.test() == 7); };
    for (u32 pc = start; pc < kProgram; pc++) if (one(s.step(pc)) && pc >= far_end) break; if (low) for (u32 pc = 0; pc < start; pc++) one(s.step(pc)); if (relative) attributes = 0xFFFF; return h.done();
}
void vertex_constants(const State& s, std::vector<Span>& to) {         // the same walk again
    to.clear(); u32 start = s.first_step(), far_end = start; bool low = false, all = false; u64 used[8] = {};
    auto one = [&](const u32* w) { VertexWords i{ w }; if (i.jump() || i.call()) { u32 t = i.target(); far_end = std::max(far_end, t); low |= t < start; } for (int k = 0; k < 3; k++) if ((i.source(k) & 3) == 3) { u32 c = i.bits(1, 12, 10) & 511; used[c >> 6] |= 1ull << (c & 63); all |= i.bits(3, 1, 1); } return i.end() || (i.scalar() == S_RET && i.test() == 7); };
    for (u32 pc = start; pc < kProgram; pc++) if (one(s.step(pc)) && pc >= far_end) break; if (low) for (u32 pc = 0; pc < start; pc++) one(s.step(pc)); if (all) { to.push_back({ 0, 512 }); return; }
    for (u32 c = 0; c < 512; c++) if (used[c >> 6] >> (c & 63) & 1) { if (!to.empty() && c < to.back().to + 4) to.back().to = c + 1; else to.push_back({ c, c + 1 }); }
}
// Backwards through the program: what does output 0 depend on? With jumps nothing is ever settled and the walk is repeated until nothing is added
void vertex_place(const State& s, VertexPlace& to) {
    to = {}; to.known = true; u32 start = s.first_step(), last = start; bool jumps = false; for (u32 pc = start; pc < kProgram; pc++) { VertexWords i{ s.step(pc) }; jumps |= i.jump() || i.call() || i.scalar() == S_RET; if (i.jump() || i.call()) last = std::max(last, i.target()); if (i.end() && pc >= last) { last = pc; break; } last = std::max(last, pc); }
    u8 temporary[64] = {}, codes[2] = {}, counts[2] = {}, output = 15; auto turned = [](u32 m) { return (m >> 3 & 1) | (m >> 1 & 2) | (m << 1 & 4) | (m << 3 & 8); }; bool more = true;
    auto want = [&](const VertexWords& i, int k, u32 mask, bool each) {      // operand k is needed; mask: the parts of the result; each: every part of the result needs only its own part
        const u32 x = i.source(k); u32 parts = 0; for (u32 j = 0; j < 4; j++) if (!each || mask >> j & 1) parts |= 1u << (x >> (14 - 2 * j) & 3); const bool relative = (x & 3) == 3 ? i.bits(3, 1, 1) : i.bits(0, 27, 1); auto add = [&](u8& to, u32 m) { if (m & ~(u32)to) { to |= (u8)m; more = true; } };
        if ((x & 3) == 3) { const u32 c = i.bits(1, 12, 10) & 511; if (relative) to.indexed = true; else to.fixed[c >> 6] |= 1ull << (c & 63); } else if ((x & 3) != 2) add(temporary[x >> 2 & 63], parts); if (relative && (x & 3) >= 2) add(counts[i.bits(0, 24, 1)], 1u << i.bits(0, 0, 2)); };
    for (int round = 0; more && round < 32; round++) { more = false; for (u32 pc = last + 1; pc-- > start;) {
        VertexWords i{ s.step(pc) }; const u32 v = i.vector(), sc = i.scalar(), vt = i.bits(0, 15, 6), st = i.bits(3, 7, 6), out = i.bits(3, 2, 5), ccs = i.bits(0, 25, 1); const bool to_output = i.bits(0, 30, 1), update = i.bits(0, 29, 1) || i.bits(0, 14, 1), maybe = i.bits(0, 13, 1) && i.test() != 7; const u32 vm = turned(i.bits(3, 13, 4)), sm = turned(i.bits(3, 17, 4));
        u32 need_v = 0, need_s = 0; const bool address = v == V_ARL || v == V_ARR || v == V_ARA; if (address) need_v = counts[vt & 1] & vm; else if (v) { if (vt != 63) need_v |= temporary[vt] & vm; if (to_output && out == 0) need_v |= output & vm; if (update) need_v |= codes[ccs] & vm; }
        if (sc && !i.jump() && !i.call()) { if (st != 63) need_s |= temporary[st] & sm; else if (out == 0) need_s |= output & sm; if (update && !v) need_s |= codes[ccs] & sm; }
        if (!jumps && !maybe) { if (address) counts[vt & 1] &= ~vm; else if (v) { if (vt != 63) temporary[vt] &= ~vm; if (to_output && out == 0) output &= ~vm; } if (sc) { if (st != 63) temporary[st] &= ~sm; else if (out == 0) output &= ~sm; } }
        if (need_v) { static const u8 use[32] = { 0, 1, 3, 5, 7, 3, 3, 3, 3, 3, 3, 3, 3, 1, 1, 1, 3, 0, 3, 3, 3, 0, 1, 1, 1, 1 }; const bool each = (v >= 1 && v <= 4) || (v >= 9 && v <= 16) || (v >= 18 && v <= 20) || v >= 22; for (int k = 0; k < 3; k++) if (use[v] >> k & 1) want(i, k, need_v, each); }
        if (need_s) want(i, 2, need_s, false); if ((need_v || need_s) && maybe) codes[ccs] = 15; if (jumps) codes[0] = codes[1] = 15; } if (!jumps) break; }
}
u64 fragment_code(const State& s, u32& units, u32& inputs) {
    ProgramText t(s); Hash h(6); u32 far_end = 0; bool relative = false; units = inputs = 0;
    for (u32 slot = 0; slot < kLongest - 1;) { FragmentWords i; t.get(slot++, i.w); h.words(i.w); if (i.has_constant()) slot++; if (i.lookup()) units |= 1u << i.unit(); if (i.reads_input()) { inputs |= 1u << i.input(); relative |= i.w[3] >> 30 & 1; } far_end = std::max(far_end, farthest(i)); if ((i.end() || (i.op() == F_RET && i.bits(1, 18, 3) == 7)) && slot > far_end) break; }
    if (relative) inputs |= 0x3FF0; return h.done();
}
u64 bare_code(const u8* p, size_t bytes, bool fragment, size_t& length);
bool raw_program(const State& s, bool fragment, u64 code, std::vector<u8>& text) {      // the program that is set now, as it would stand in a file. code: its number, to be sure. false: it cannot be moved (it jumps, and does not begin at the first place)
    size_t n = 0; if (fragment) { ProgramText t(s); if (bare_code(t.p, sizeof t.copy, true, n) != code) return false; text.assign(t.p, t.p + n); return true; }
    const u32 start = s.first_step(); std::vector<u8> d((kProgram - start) * 16); for (u32 i = 0; i < (kProgram - start) * 4; i++) { const u32 w = s.step(start + i / 4)[i % 4]; for (u32 b = 0; b < 4; b++) d[i * 4 + b] = (u8)(w >> (24 - b * 8)); }
    if (bare_code(d.data(), d.size(), false, n) != code) return false; if (start) for (u32 i = 0; i < n / 16; i++) { VertexWords x{ s.step(start + i) }; if (x.jump() || x.call()) return false; } d.resize(n); text = std::move(d); return true;
}
u64 bare_code(const u8* p, size_t bytes, bool fragment, size_t& length) {      // the same walks over a file
    Hash h(fragment ? 6 : 5); u32 far_end = 0; const u32 slots = (u32)std::min<size_t>(bytes / 16, fragment ? kLongest - 1 : kProgram); length = 0;
    for (u32 slot = 0; slot < slots;) {
        __m128i x = _mm_loadu_si128((const __m128i*)(p + slot * 16)); if (_mm_testz_si128(x, x)) return 0; bool last;
        if (fragment) { FragmentWords i; _mm_storeu_si128((__m128i*)i.w, _mm_shuffle_epi8(x, _mm_set_epi8(14, 15, 12, 13, 10, 11, 8, 9, 6, 7, 4, 5, 2, 3, 0, 1))); slot++; h.words(i.w); if (i.has_constant()) slot++; far_end = std::max(far_end, farthest(i)); last = (i.end() || (i.op() == F_RET && i.bits(1, 18, 3) == 7)) && slot > far_end; }
        else { u32 w[4]; _mm_storeu_si128((__m128i*)w, _mm_shuffle_epi8(x, _mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3))); VertexWords i{ w }; h.words(w); if (i.jump() || i.call()) far_end = std::max(far_end, i.target()); last = (i.end() || (i.scalar() == S_RET && i.test() == 7)) && slot >= far_end; slot++; }
        if (last) { if (slot > bytes / 16) return 0; length = slot * 16; return h.done(); }
    }
    return 0;
}
VertexShader translate_vertex(const State& s) { return known_vertex.get(vertex_raw(s), [&] { return VertexTranslator(s).run(); }); }
FragmentShader translate_fragment(const State& s, std::span<const TextureKind, kTextures> k) { return known_fragment.get(fragment_raw(s, k), [&] { return FragmentTranslator(s, k).run(); }); }
void fragment_constants(const State& s, const FragmentShader& f, float (*to)[4]) {
    if (f.constants.empty()) return; u32 a = s(0x8E4), size = (f.constants.back() + 1u) * 16; Space space = (a & 3) == 2 ? MAIN : LOCAL; a &= ~3u; u8 copy[kLongest * 16]; const u8* p = s.memory->at(space, a, size); if (!p) { s.memory->read(space, a, copy, size); p = copy; }
    const __m128i order = _mm_set_epi8(14, 15, 12, 13, 10, 11, 8, 9, 6, 7, 4, 5, 2, 3, 0, 1); for (size_t i = 0; i < f.constants.size(); i++) _mm_storeu_si128((__m128i*)to[i], _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(p + f.constants[i] * 16)), order));
}
void shader_store(const char* folder) { AcquireSRWLockExclusive(&store_lock); store_folder = folder ? folder : ""; if (folder) { std::wstring w = wide_path(store_folder); for (size_t i = 3; i <= w.size(); i++) if (i == w.size() || w[i] == L'/' || w[i] == L'\\') CreateDirectoryW(w.substr(0, i).c_str(), nullptr); } ReleaseSRWLockExclusive(&store_lock); }
static string in_store(const char* name) { AcquireSRWLockShared(&store_lock); string f = store_folder; ReleaseSRWLockShared(&store_lock); return f.empty() ? f : f + "/" + name; }
static constexpr u64 kOtherFile[2] = { 0x54584D5400000001, 0 };
bool stored(const char* name, std::vector<u32>& words) { string f = in_store(name); return !f.empty() && store_read(f, kOtherFile, words); }
bool store(const char* name, const std::vector<u32>& words) { string f = in_store(name); if (f.empty() || words.empty()) return false; for (int i = 0; i < 40; i++) { if (store_write(f, kOtherFile, words)) return true; if (const DWORD e = GetLastError(); e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED && e != ERROR_LOCK_VIOLATION) return false; Sleep(50); } return false; }      // a virus scanner may still look at the last one: up to two seconds
bool store_has(const char* name) {
    HANDLE f = CreateFileW(wide_path(in_store(name)).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false; FileHead h{}; DWORD got = 0; LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && ReadFile(f, &h, sizeof h, &got, nullptr) && got == sizeof h && h.magic == kMagic && h.version == kVersion && (u64)size.QuadPart == sizeof h + (u64)h.words * 4; CloseHandle(f); return ok;
}
bool store_works() {
    string f = in_store("test"); if (f.empty()) return false; std::wstring folder = wide_path(in_store("")); WIN32_FIND_DATAW d; if (HANDLE h = FindFirstFileW((folder + L"*.part").c_str(), &d); h != INVALID_HANDLE_VALUE) { do DeleteFileW((folder + d.cFileName).c_str()); while (FindNextFileW(h, &d)); FindClose(h); }      // one that is just being written cannot be deleted
    bool ok = store_write(f, kOtherFile, std::vector<u32>(1024, 1)); DeleteFileW(wide_path(f).c_str()); return ok;
}
string shader_trouble() { return compiler().trouble; }
std::vector<u32> compile(const std::string& glsl, VkShaderStageFlagBits stage, std::string* error) {
    bool vertex = stage == VK_SHADER_STAGE_VERTEX_BIT; u64 key[2]; for (int i = 0; i < 2; i++) { Hash h(21 + i * 2 + vertex); h.add(kVersion); h.text(glsl); key[i] = h.done(); } std::vector<u32> words; if (error) error->clear();
    AcquireSRWLockShared(&store_lock); string name = store_folder; ReleaseSRWLockShared(&store_lock); if (!name.empty()) { char t[48]; snprintf(t, sizeof t, "/%016llX%016llX.%s", key[0], key[1], vertex ? "vs" : "fs"); name += t; if (store_read(name, key, words)) return words; }
    words = compiler().run(glsl, vertex, error); if (!words.empty() && !name.empty()) store_write(name, key, words); return words;
}
}

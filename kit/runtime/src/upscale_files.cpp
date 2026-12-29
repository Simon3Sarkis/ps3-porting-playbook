// See upscale_files.h. A file of a maker is only loaded when its length and its SHA-256 are the ones written here, those of the maker's release that this program was made for and tested with
#include "upscale_files.h"
#include "upscale_inner.h"
#include <cstring>
#include <mutex>
#ifdef _WIN32
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#else
#include <cmath>
#include <vector>
#endif
namespace tmx::rt::gpu::upscale {
std::string home = "user/upscalers"; bool (*finish)(const Pack&, const std::wstring&);
static const Far kAmd[] = { { "license.md", "GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/docs/license.md", 65681, "410f9c138e766e846acf2dc93db768198def0293a017d7e3296815b451688dbe" }, { "amd_fidelityfx_loader_vk.dll", "GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/signedbin/amd_fidelityfx_loader_vk.dll", 39184, "38a56a01fb3565c0757d9f5c1e4e69de4b65e5f2e5769b323b200dc1f142bab9" }, { "amd_fidelityfx_upscaler_vk.dll", "GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/signedbin/amd_fidelityfx_upscaler_vk.dll", 36135696, "4a7e895af6e0b615d40a84d59eb8c2b1054ad91cdd0c739567940270d51bdab7" } };
static const Far kNvidia[] = { { "LICENSE.txt", "NVIDIA/DLSS/v310.9.16/LICENSE.txt", 26620, "d4216e39ebef5f9b50a6712ebb37beeb5379862a67733a9999c651f21592aaf0" },
#ifdef _WIN32
    { "nvngx_dlss.dll", "NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/rel/nvngx_dlss.dll", 58956912, "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e" }, { "nvsdk_ngx_s.lib", "NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/x64/nvsdk_ngx_s.lib", 3782490, "7b9a5239c1145af5f645ab472aa066f9ea79db36ac819562312aae69d65f3765" },
#else
    { "libnvidia-ngx-dlss.so.310.9.16", "NVIDIA/DLSS/v310.9.16/lib/Linux_x86_64/rel/libnvidia-ngx-dlss.so.310.9.16", 59481944, "30982c937afed85c96b8d313323de9a650a2eec6de1bb0f714b21750f4ce98f6" }, { "libnvsdk_ngx.a", "NVIDIA/DLSS/v310.9.16/lib/Linux_x86_64/libnvsdk_ngx.a", 89002, "d3c50bb0d9624fc35e502a8e929b8fc1e2b505017ebdb84c0d5b627e11a235df" },
#endif
    { "nvsdk_ngx.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx.h", 40289, "dc38e7467cf415379c9d12ae1b6e4a494c453ed92720fb53e92aecb523e7b848" }, { "nvsdk_ngx_defs.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_defs.h", 44313, "ea23f33497cd274860d1c25a97644fce807dcb0037c594547203343103fad03e" }, { "nvsdk_ngx_defs_vk.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_defs_vk.h", 3196, "0a24d0861ace7d6b9362a67b7f08bea1b33ea123c5ce730b19133de8a891d031" }, { "nvsdk_ngx_params.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_params.h", 7744, "943bc8cc5cdae03b6303016fbad3183636f2335ae27a2d18776798c3b4efabbc" }, { "nvsdk_ngx_helpers.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_helpers.h", 5317, "5bcbadfe7478b802cf6d3aca4dc5ddd7d0889b99726e69c63f9e9bd555f44471" }, { "nvsdk_ngx_helpers_cuda.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_helpers_cuda.h", 3593, "f2851a76107bdf4fbcb7b261f3c35573c312d8ecb4bc18fb02d9e2cec7705042" }, { "nvsdk_ngx_helpers_d3d.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_helpers_d3d.h", 31976, "ec75224f36ed6580baaf250fa83620405ad81a1d98c2c436654a0c9cf6a6b8ba" }, { "nvsdk_ngx_helpers_vk.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_helpers_vk.h", 19720, "c192bff72138f12f770db48e12c1d8f712dfc81ea0e8e055ebb27d8dd1b31623" }, { "nvsdk_ngx_vk.h", "NVIDIA/DLSS/v310.9.16/include/nvsdk_ngx_vk.h", 38382, "2d364ce7132881eb669e9498fd570d74cba563b1fbebc82c235f8e1ad2dd8b6d" } };      // the library and the headers: for the connector that this PC makes (upscale_build.cpp)
static const Far kIntel[] = { { "LICENSE.txt", "intel/xess/v3.0.2/LICENSE.txt", 4194, "784be42c39a4a4d03cf85d88e15e59d75828fca773ce45b8dbfffbd7eaf208df" }, { "third-party-programs.txt", "intel/xess/v3.0.2/third-party-programs.txt", 35788, "e8d8899dbfc4de0e8ca25560be9358e03c1405d7c956d20a1838c3c709b9b51c" }, { "libxess.dll", "intel/xess/v3.0.2/bin/libxess.dll", 77795704, "251659dd84a3e84de67c886a4186e01f3eca49b00641906fe38bb6b807e5d5b7" } };
static constexpr uint64_t all(std::span<const Far> f) { uint64_t n = 0; for (auto& x : f) n += x.bytes; return n; }
#ifdef _WIN32
#define TMX_LIBRARY ".dll"
#else
#define TMX_LIBRARY ".so"
#endif
static const Pack kPacks[] = { { FSR4, "AMD FSR 4", "4.1.2", "fsr-4.1.2", "AMD", kAmd, "license.md", all(kAmd) }, { DLSS, "NVIDIA DLSS", "310.9.16", "dlss-310.9.16", "NVIDIA", kNvidia, "LICENSE.txt", all(kNvidia), "dlss_connect-2" TMX_LIBRARY }, { XESS, "Intel XeSS", "3.0.2", "xess-3.0.2", "Intel", kIntel, "LICENSE.txt", all(kIntel) } };
const Pack* pack(Maker m) { for (auto& p : kPacks) if (p.maker == m) return &p; return nullptr; }
static std::wstring wide(const char* s) { std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), (int)w.size()); w.pop_back(); return w; }
std::wstring upscaler_folder() { wchar_t full[MAX_PATH * 2]; const char* e = getenv("TMX_UPSCALERS"); const std::wstring w = e && *e ? wide(e) : wide(home.c_str()); const DWORD n = GetFullPathNameW(w.c_str(), (DWORD)std::size(full), full, nullptr); if (!n || n >= std::size(full)) return L""; std::wstring all = full; for (auto& c : all) if (c == L'/') c = L'\\'; return all + L"\\"; }      // \ on Linux too: this layer turns them
#ifdef _WIN32
static bool sum_of(const std::wstring& name, uint64_t bytes, char (&t)[65]) {      // SHA-256 of a file; bytes: only when it is that long, 0: whatever its length
    HANDLE h = CreateFileW(name.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr); if (h == INVALID_HANDLE_VALUE) return false; LARGE_INTEGER n; bool ok = GetFileSizeEx(h, &n) && (!bytes || (uint64_t)n.QuadPart == bytes); BCRYPT_ALG_HANDLE a{}; BCRYPT_HASH_HANDLE s{}; ok = ok && !BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) && !BCryptCreateHash(a, &s, nullptr, 0, nullptr, 0, 0);
    std::vector<UCHAR> b(1 << 20); for (DWORD got; ok;) { ok = ReadFile(h, b.data(), (DWORD)b.size(), &got, nullptr); if (!ok || !got) break; ok = !BCryptHashData(s, b.data(), got, 0); } UCHAR d[32]; ok = ok && !BCryptFinishHash(s, d, 32, 0); if (s) BCryptDestroyHash(s); if (a) BCryptCloseAlgorithmProvider(a, 0); CloseHandle(h); if (!ok) return false; for (int i = 0; i < 32; i++) snprintf(t + 2 * i, 3, "%02x", d[i]); return true;
}
#else
static bool sum_of(const std::wstring& name, uint64_t bytes, char (&t)[65]) {      // as above, for a system without bcrypt: SHA-256 as FIPS 180-4 describes it
    FILE* f = _wfopen(name.c_str(), L"rb"); if (!f) return false; uint32_t h[8] = { 0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A, 0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19 }; static uint32_t k[64];
    if (!k[63]) { uint32_t n = 0; for (uint32_t p = 2; n < 64; p++) { bool prime = true; for (uint32_t d = 2; d * d <= p; d++) prime &= p % d != 0; if (prime) { long double r = cbrtl((long double)p); r -= floorl(r); k[n++] = (uint32_t)(r * 4294967296.0L); } } }      // the first 32 bits behind the point of the cube roots of the first 64 primes
    auto turn = [](uint32_t x, int n) { return x >> n | x << (32 - n); }; auto block = [&](const uint8_t* p) {
        uint32_t w[64], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], g = h[5], i_ = h[6], j = h[7]; for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3]; for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (turn(w[i - 15], 7) ^ turn(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (turn(w[i - 2], 17) ^ turn(w[i - 2], 19) ^ w[i - 2] >> 10);
        for (int i = 0; i < 64; i++) { const uint32_t x = j + (turn(e, 6) ^ turn(e, 11) ^ turn(e, 25)) + ((e & g) ^ (~e & i_)) + k[i] + w[i], y = (turn(a, 2) ^ turn(a, 13) ^ turn(a, 22)) + ((a & b) ^ (a & c) ^ (b & c)); j = i_; i_ = g; g = e; e = d + x; d = c; c = b; b = a; a = x + y; } h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += g; h[6] += i_; h[7] += j; };
    std::vector<uint8_t> b(1 << 20); uint64_t all = 0; for (size_t n; (n = fread(b.data(), 1, b.size(), f)) > 0;) { all += n; const size_t whole = n & ~(size_t)63; for (size_t i = 0; i < whole; i += 64) block(&b[i]); if (n < b.size()) { uint8_t last[128] = {}; const size_t rest = n - whole; memcpy(last, &b[whole], rest); last[rest] = 0x80; const size_t end = rest < 56 ? 64 : 128; for (int i = 0; i < 8; i++) last[end - 1 - i] = (uint8_t)(all * 8 >> 8 * i); block(last); if (end == 128) block(last + 64); all |= 1ull << 63; break; } }
    const bool done = all >> 63; all &= ~(1ull << 63); const bool bad = ferror(f); fclose(f); if (!done && !bad) { uint8_t last[64] = { 0x80 }; for (int i = 0; i < 8; i++) last[63 - i] = (uint8_t)(all * 8 >> 8 * i); block(last); } if (bad || (bytes && all != bytes)) return false; for (int i = 0; i < 32; i++) snprintf(t + 2 * i, 3, "%02x", h[i / 4] >> (24 - 8 * (i % 4)) & 255); return true;
}
#endif
bool right(const std::wstring& name, const Far& f) { char t[65]; return sum_of(name, f.bytes, t) && !strcmp(t, f.sha256); }
std::wstring folder_of(const Pack& p) { return upscaler_folder() + wide(p.folder) + L"\\"; }
// The connectors of older versions of this program: "dlss_connect-2.dll" takes the place of "dlss_connect-1.dll". Left behind they would keep the folder from being removed
static void remove_older(const Pack& p, const std::wstring& d) {
    const std::wstring made = wide(p.made); const size_t k = made.rfind(L'-'); if (k == made.npos) return; for (int i = _wtoi(made.c_str() + k + 1) - 1; i > 0; i--) { const std::wstring old = made.substr(0, k + 1) + std::to_wstring(i) + wide(TMX_LIBRARY); DeleteFileW((d + old).c_str()); DeleteFileW((upscaler_folder() + old + L".sha256").c_str()); }
}
void remove_pack(const Pack& p, const std::wstring& d) { for (auto& f : p.files) { DeleteFileW((d + wide(f.name) + L".part").c_str()); DeleteFileW((d + wide(f.name)).c_str()); } if (p.made) { remove_older(p, d); DeleteFileW((d + wide(p.made)).c_str()); DeleteFileW((upscaler_folder() + wide(p.made) + L".sha256").c_str()); WIN32_FIND_DATAW x; if (HANDLE h = FindFirstFileW((d + L"logs\\*.log").c_str(), &x); h != INVALID_HANDLE_VALUE) { do DeleteFileW((d + L"logs\\" + x.cFileName).c_str()); while (FindNextFileW(h, &x)); FindClose(h); } RemoveDirectoryW((d + L"logs").c_str()); } DeleteFileW((d + kGoing).c_str()); DeleteFileW((d + kComing).c_str()); RemoveDirectoryW(d.c_str()); }
// The library that this PC made has no checksum of its maker, so its own is kept when it is made: not in its folder, but one above, in the player's folder of the port. Another file under its name is never loaded, it is made again
static std::wstring record_of(const Pack& p) { return upscaler_folder() + wide(p.made) + L".sha256"; }
static bool made_right(const Pack& p, const std::wstring& d) { char t[65], k[65] = {}; if (!sum_of(d + wide(p.made), 0, t)) return false; if (FILE* f = _wfopen(record_of(p).c_str(), L"rb")) { const size_t n = fread(k, 1, 64, f); fclose(f); return n == 64 && !strcmp(t, k); } return false; }
bool make_up(const Pack& p, const std::wstring& d) { if (!p.made) return true; char t[65]; DeleteFileW(record_of(p).c_str()); if (!finish || !finish(p, d) || !sum_of(d + wide(p.made), 0, t)) return false; FILE* f = _wfopen(record_of(p).c_str(), L"wb"); if (!f) return false; const bool ok = fwrite(t, 1, 64, f) == 64; if (fclose(f) || !ok) return false; remove_older(p, d); return true; }
std::wstring files_of(Maker m) {                                       // looked at once: what comes or goes while the program runs counts from the next start on
    static std::mutex one; std::lock_guard l(one); static int known[MAKERS]; const Pack* p = pack(m); if (!p) return L""; const std::wstring d = folder_of(*p); int& k = known[m];
    if (!k) { if (GetFileAttributesW((d + kGoing).c_str()) != INVALID_FILE_ATTRIBUTES) { remove_pack(*p, d); log("upscaling: %s was taken away, as the player wished", p->title); } if (GetFileAttributesW((d + kComing).c_str()) != INVALID_FILE_ATTRIBUTES) { remove_pack(*p, d); log("upscaling: the download of %s was not finished when the program ended: what there was of it is taken away", p->title); } k = 1; for (auto& f : p->files) if (!right(d + wide(f.name), f)) { k = 2; if (GetFileAttributesW((d + wide(f.name)).c_str()) != INVALID_FILE_ATTRIBUTES) log("upscaling: %s is there, but it is not the file of %s %s: it is not used", f.name, p->title, p->version); break; } if (k == 1 && p->made && !made_right(*p, d)) { if (GetFileAttributesW((d + wide(p->made)).c_str()) != INVALID_FILE_ATTRIBUTES) log("upscaling: %s is not the one that this PC made: it is made again", p->made); if (!make_up(*p, d)) k = 2; } }      // a newer program wants a newer connector, too
    return k == 1 ? d : L"";
}
}

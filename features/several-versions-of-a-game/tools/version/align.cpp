// The best way to lay two pieces of code beside each other (Gotoh, three layers). m[i] = place in b of instruction i of a, or -1.
// s: the word without addresses; two instructions with another operation never lie beside each other.
#include <cstdint>
#include <vector>
#include <algorithm>
#include <cstring>
using u32 = uint32_t; using u8 = uint8_t;
static u32 kind(u32 w) {                                              // operation without registers and numbers
    u32 op = w >> 26; switch (op) { case 31: case 63: return op << 26 | (w & 0x7FF); case 59: return op << 26 | (w & 0x3F); case 19: return op << 26 | (w & 0x7FF); case 4: return op << 26 | ((w & 0x20) ? w & 0x3F : w & 0x7FF); case 30: return op << 26 | (w & 0x1C); case 58: case 62: return op << 26 | (w & 3); case 18: return w & 0xFC000003; case 16: return w & 0xFFE00003; default: return op << 26; } }
static u32 noreg(u32 w) {                                             // without registers, with numbers
    u32 op = w >> 26; switch (op) { case 31: case 63: case 59: case 4: case 19: return kind(w); case 16: return kind(w); case 18: return w; case 30: return w & 0xFC00FFFF; case 20: case 21: case 23: return w & 0xFC00FFFF; default: return w & 0xFC00FFFF; } }
extern "C" __declspec(dllexport) int score_pair(u32 a, u32 b) { if (a == b) return 8; if (kind(a) != kind(b)) return -1000; return noreg(a) == noreg(b) ? 6 : 3; }
extern "C" __declspec(dllexport) int align(const u32* a, int n, const u32* b, int m, int* out) {
    const int OPEN = 7, EXT = 1, LOW = -100000000; std::vector<u32> ka(n), kb(m), ra(n), rb(m); for (int i = 0; i < n; i++) ka[i] = kind(a[i]), ra[i] = noreg(a[i]); for (int j = 0; j < m; j++) kb[j] = kind(b[j]), rb[j] = noreg(b[j]);
    int head = 0, tail = 0; while (head < n && head < m && a[head] == b[head]) out[head] = head, head++; while (tail < n - head && tail < m - head && a[n - 1 - tail] == b[m - 1 - tail]) out[n - 1 - tail] = m - 1 - tail, tail++;
    int N = n - head - tail, M = m - head - tail, total = 8 * (head + tail); if (!N || !M) { for (int i = 0; i < N; i++) out[head + i] = -1; return total - (N || M ? OPEN + EXT * (N + M) : 0); }
    std::vector<u8> t((size_t)(N + 1) * (M + 1)); std::vector<int> D(M + 1), X(M + 1); D[0] = 0; X[0] = LOW; for (int j = 1; j <= M; j++) D[j] = -OPEN - EXT * j, X[j] = LOW, t[j] = 2 | 8;     // bits 0,1: 0 beside, 1 only in a, 2 only in b; 4: the gap in a goes on, 8: the gap in b goes on
    for (int i = 1; i <= N; i++) { int diag = D[0]; D[0] = -OPEN - EXT * i; int Y = LOW; u8* r = &t[(size_t)i * (M + 1)]; r[0] = 1 | 4; u32 x = a[head + i - 1], kx = ka[head + i - 1], rx = ra[head + i - 1];
        for (int j = 1; j <= M; j++) { u8 f = 0; int o = D[j] - OPEN - EXT, e = X[j] - EXT; if (e > o) { f |= 4; X[j] = e; } else X[j] = o; o = D[j - 1] - OPEN - EXT; e = Y - EXT; if (e > o) { f |= 8; Y = e; } else Y = o;
            int J = head + j - 1, s = b[J] == x ? 8 : kb[J] != kx ? LOW : rb[J] == rx ? 6 : 3; int v = diag + s; diag = D[j]; if (X[j] > v) v = X[j], f |= 1; if (Y > v) v = Y, f = (f & 12) | 2; D[j] = v; r[j] = f; } }
    int i = N, j = M, at = 0; total += D[M];
    while (i || j) { u8 f = t[(size_t)i * (M + 1) + j]; if (!at) at = f & 3; if (at == 0) { out[head + i - 1] = head + j - 1; i--; j--; } else if (at == 1) { out[head + i - 1] = -1; if (!(f & 4) || !i) at = 0; i--; } else { if (!(f & 8) || !j) at = 0; j--; } }
    return total;
}
extern "C" __declspec(dllexport) void shapes(const u32* a, int n, u32* k, u32* r) { for (int i = 0; i < n; i++) k[i] = kind(a[i]), r[i] = noreg(a[i]); }

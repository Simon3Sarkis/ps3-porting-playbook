// Memory: address space, pages, and which pages were written since the last question (the renderer asks for the game's memory)
#include "host.h"
#include <algorithm>
#include <mutex>
#include <vector>
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/userfaultfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/uio.h>
using namespace tmx::host;
static constexpr size_t P = 4096;
namespace {
struct Range { char* at; size_t size; std::vector<unsigned char> page; bool watched; };   // page: 0 = reserved only, else the protection it has
std::mutex lock; std::vector<Range*> ranges = [] { std::vector<Range*> v; v.reserve(1 << 14); return v; }();      // it never moves: it is read without the lock (VirtualQuery, GetWriteWatch) while an SPU thread gets its memory
int fault_fd = -1, map_fd = -1;
Range* range_of(const void* p) { for (auto* r : ranges) if ((char*)p >= r->at && (char*)p < r->at + r->size) return r; return nullptr; }
int protection(DWORD p) { switch (p & 0xFF) { case PAGE_READONLY: return PROT_READ; case PAGE_READWRITE: return PROT_READ | PROT_WRITE; case PAGE_EXECUTE_READ: return PROT_READ | PROT_EXEC; } return PROT_NONE; }
bool watch_start(Range& r) {                                          // the kernel (6.7 or newer) notes writes by itself: "asynchronous" write protection, no handler, no fault of ours. TMX_WATCH=0: without
    if (const char* e = getenv("TMX_WATCH"); e && *e == '0') return false; if (fault_fd < 0) { fault_fd = (int)syscall(SYS_userfaultfd, O_CLOEXEC | O_NONBLOCK | UFFD_USER_MODE_ONLY); if (fault_fd < 0) return false; uffdio_api a{ UFFD_API, UFFD_FEATURE_WP_ASYNC | UFFD_FEATURE_WP_UNPOPULATED, 0 }; if (ioctl(fault_fd, UFFDIO_API, &a)) { close(fault_fd); fault_fd = -1; return false; } }
    if (map_fd < 0) map_fd = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC); uffdio_register g{ { (unsigned long long)r.at, r.size }, UFFDIO_REGISTER_MODE_WP, 0 }; return map_fd >= 0 && !ioctl(fault_fd, UFFDIO_REGISTER, &g);
}
}
LPVOID VirtualAlloc(LPVOID at, SIZE_T size, DWORD type, DWORD protect) {
    std::lock_guard l(lock); if (!at || type & MEM_RESERVE) {
        size = (size + P - 1) & ~(P - 1); void* p = mmap(at, size, type & MEM_COMMIT ? protection(protect) : PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (p == MAP_FAILED) { fail(ERROR_NOT_ENOUGH_MEMORY); return nullptr; } if (at && p != at) { munmap(p, size); fail(487); return nullptr; }
        auto* r = new Range{ (char*)p, size, std::vector<unsigned char>(size / P, type & MEM_COMMIT ? (unsigned char)protect : 0), false }; if (type & MEM_WRITE_WATCH) r->watched = watch_start(*r); ranges.push_back(r); return p;
    }
    Range* r = range_of(at); if (!r) { fail(487); return nullptr; } size_t a = (size_t)((char*)at - r->at) / P, b = ((size_t)((char*)at - r->at) + size + P - 1) / P; if (b > r->page.size()) { fail(ERROR_INVALID_PARAMETER); return nullptr; }
    if (mprotect(r->at + a * P, (b - a) * P, protection(protect))) { fail(ERROR_NOT_ENOUGH_MEMORY); return nullptr; } std::fill(r->page.begin() + (long)a, r->page.begin() + (long)b, (unsigned char)protect); return r->at + a * P;
}
BOOL VirtualFree(LPVOID at, SIZE_T size, DWORD type) {
    std::lock_guard l(lock); Range* r = range_of(at); if (!r) return fail(487); if (type & MEM_RELEASE) { munmap(r->at, r->size); std::erase(ranges, r); delete r; return TRUE; }
    size_t a = (size_t)((char*)at - r->at) / P, b = std::min(((size_t)((char*)at - r->at) + size + P - 1) / P, r->page.size()); madvise(r->at + a * P, (b - a) * P, MADV_DONTNEED); mprotect(r->at + a * P, (b - a) * P, PROT_NONE); std::fill(r->page.begin() + (long)a, r->page.begin() + (long)b, 0); return TRUE;
}
BOOL VirtualProtect(LPVOID at, SIZE_T size, DWORD protect, DWORD* old) {
    std::lock_guard l(lock); Range* r = range_of(at); char* from = (char*)((size_t)at & ~(P - 1)); size_t n = ((size_t)at + size - (size_t)from + P - 1) & ~(P - 1); if (old) *old = r ? r->page[(size_t)(from - r->at) / P] : PAGE_READWRITE;
    if (mprotect(from, n, protection(protect))) return fail(error_of(errno)); if (r) { size_t a = (size_t)(from - r->at) / P; std::fill(r->page.begin() + (long)a, r->page.begin() + (long)std::min(a + n / P, r->page.size()), (unsigned char)protect); } return TRUE;
}
// For our own ranges from the table, without a lock (one byte a page; the port asks for every address the game hands over). For the rest what the system says
SIZE_T VirtualQuery(LPCVOID p, MEMORY_BASIC_INFORMATION* i, SIZE_T) {
    *i = {}; char* at = (char*)((size_t)p & ~(P - 1)); if (Range* r = range_of(at)) { size_t a = (size_t)(at - r->at) / P; unsigned char v = r->page[a]; i->BaseAddress = at; i->AllocationBase = r->at; i->State = v ? MEM_COMMIT : MEM_RESERVE; i->Protect = v; i->RegionSize = P; return sizeof *i; }
    FILE* f = fopen("/proc/self/maps", "r"); if (!f) return 0; char line[512]; size_t end = 0; i->BaseAddress = at; i->State = MEM_FREE; i->Protect = PAGE_NOACCESS;
    while (fgets(line, sizeof line, f)) { size_t a, b; char m[8]; if (sscanf(line, "%zx-%zx %7s", &a, &b, m) != 3) continue; if ((size_t)at < a) { i->RegionSize = a - (size_t)at; break; } if ((size_t)at < b) { end = b; i->AllocationBase = (void*)a; i->State = MEM_COMMIT; i->RegionSize = b - (size_t)at; i->Protect = m[0] != 'r' ? PAGE_NOACCESS : m[1] == 'w' ? PAGE_READWRITE : m[2] == 'x' ? PAGE_EXECUTE_READ : PAGE_READONLY; break; } } fclose(f); (void)end; return sizeof *i;
}
BOOL ReadProcessMemory(HANDLE, LPCVOID from, LPVOID to, SIZE_T n, SIZE_T* done) { iovec a{ to, n }, b{ (void*)from, n }; ssize_t r = process_vm_readv(getpid(), &a, 1, &b, 1, 0); if (done) *done = r < 0 ? 0 : (SIZE_T)r; return r == (ssize_t)n ? TRUE : fail(299); }
BOOL VirtualLock(LPVOID p, SIZE_T n) { return mlock(p, n) ? fail(error_of(errno)) : TRUE; }
UINT GetWriteWatch(DWORD flags, PVOID at, SIZE_T size, PVOID* pages, ULONG_PTR* count, DWORD* page) {   // 0 = the answer holds
    Range* r = range_of(at); if (!r || !r->watched) return 1; ULONG_PTR most = *count, n = 0; *page = P; char *p = (char*)at, *end = p + ((size + P - 1) & ~(P - 1)); static thread_local page_region found[512];
    while (p < end && n < most) {
        pm_scan_arg a{}; a.size = sizeof a; a.flags = flags & WRITE_WATCH_FLAG_RESET ? PM_SCAN_WP_MATCHING | PM_SCAN_CHECK_WPASYNC : 0; a.start = (unsigned long long)p; a.end = (unsigned long long)end; a.vec = (unsigned long long)found; a.vec_len = 512; a.max_pages = most - n; a.category_mask = PAGE_IS_WRITTEN; a.return_mask = PAGE_IS_WRITTEN;
        long k = ioctl(map_fd, PAGEMAP_SCAN, &a); if (k < 0) return 1; for (long i = 0; i < k; i++) for (unsigned long long q = found[i].start; q < found[i].end && n < most; q += P) pages[n++] = (void*)q; if ((char*)a.walk_end <= p) break; p = (char*)a.walk_end;
    }
    *count = n; return 0;
}
// What was written since it was last forgotten, in runs of whole pages counted from `at`; nothing is forgotten
bool tmx::host::written_runs(void* at, size_t size, const std::function<void(unsigned from, unsigned to)>& tell) {
    Range* r = range_of(at); if (!r || !r->watched) return false; char *p = (char*)at, *end = p + ((size + P - 1) & ~(P - 1)); static thread_local page_region found[512];
    while (p < end) {
        pm_scan_arg a{}; a.size = sizeof a; a.start = (unsigned long long)p; a.end = (unsigned long long)end; a.vec = (unsigned long long)found; a.vec_len = 512; a.category_mask = PAGE_IS_WRITTEN; a.return_mask = PAGE_IS_WRITTEN;
        long k = ioctl(map_fd, PAGEMAP_SCAN, &a); if (k < 0) return false; for (long i = 0; i < k; i++) tell((unsigned)(found[i].start - (unsigned long long)at), (unsigned)(found[i].end - (unsigned long long)at)); if ((char*)a.walk_end <= p) break; p = (char*)a.walk_end;
    }
    return true;
}

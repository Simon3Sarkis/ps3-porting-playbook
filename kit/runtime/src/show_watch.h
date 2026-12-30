// Taken in by surfaces.cpp. TMX_SHOWN=FILE (tests, off for players): when each picture is handed to the window, when the card was done with it, and when the driver says that it was on the screen (VK_KHR_present_wait).
// Lines: call, back, done, screen, meant: microseconds; screen 0: the driver cannot tell; meant 0: shown as soon as it was ready. Then `given`: when the drawing thread was through with the picture. "ready" for the window is the later one of `call` and `done`. tools/pacing.py reads it.
static struct ShowWatch {
    struct One { u64 number, meant, given, call, back; VkSwapchainKHR chain; uint64_t id; }; FILE* file = nullptr; bool screen = false; std::mutex lock; std::condition_variable news; std::deque<One> told, handed, waited; std::deque<u64> sent; std::map<u64, u64> done, seen; bool over = false, busy = false, waiting = false; std::thread *thread = nullptr, *card = nullptr, *eye = nullptr; uint64_t id = 0; PFN_vkWaitForPresentKHR wait = nullptr;
} show_watch;
static u64 show_clock() { static const u64 each = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return (u64)f.QuadPart; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return (u64)((double)t.QuadPart * 1e6 / (double)each); }
static bool show_watched() { static const bool w = getenv("TMX_SHOWN"); return w; }
static VkResult show_through(PFN_vkQueuePresentKHR real, VkQueue q, const VkPresentInfoKHR* p) {      // whoever shows a picture comes through here (relay.h). The pictures come in the order in which show_expects heard of them
    ShowWatch& w = show_watch; ShowWatch::One o{}; { std::lock_guard l(w.lock); if (!w.told.empty()) { o = w.told.front(); w.told.pop_front(); } } VkPresentInfoKHR i = *p; VkPresentIdKHR id{ VK_STRUCTURE_TYPE_PRESENT_ID_KHR }; if (o.id) { id.pNext = i.pNext; id.swapchainCount = 1; id.pPresentIds = &o.id; i.pNext = &id; }
    o.call = show_clock();
    const VkResult r = real(q, &i); o.back = show_clock(); { std::lock_guard l(w.lock); if (w.handed.size() < 4096) w.handed.push_back(o); } w.news.notify_all(); return r;
}
static void show_expects(u64 number, double meant, VkSwapchainKHR chain) { if (!show_watched()) return; std::lock_guard l(show_watch.lock); ShowWatch& w = show_watch; ShowWatch::One o{ number, meant > 0 ? (u64)(meant * 1e6) : 0, show_clock() }; o.chain = chain; if (w.wait) o.id = ++w.id, w.waited.push_back(o); w.told.push_back(o); show_watch.sent.push_back(number); show_watch.news.notify_all(); }
static void show_card() {                                              // a thread of its own: whoever also waits for the screen comes too late to see when the card was done
    ShowWatch& w = show_watch; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); std::unique_lock l(w.lock); for (;;) {
        w.news.wait(l, [&] { return !w.sent.empty() || w.over; }); if (w.sent.empty()) return; const u64 n = w.sent.front(); w.sent.pop_front(); l.unlock(); VkSemaphoreWaitInfo s{ VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO }; s.semaphoreCount = 1; s.pSemaphores = &timeline; s.pValues = (const uint64_t*)&n;
        const u64 t = vkWaitSemaphores(device.device, &s, 1'000'000'000ull) == VK_SUCCESS ? show_clock() : 0; l.lock(); w.done[n] = t; w.news.notify_all(); }
}
static void show_eye() {                                               // waits for the screen, from before the picture is handed over: the call itself can last until the screen has it, and a wait that begins only then would say when the call came back
    ShowWatch& w = show_watch; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); std::unique_lock l(w.lock); for (;;) {
        w.waiting = false; w.news.notify_all(); w.news.wait(l, [&] { return !w.waited.empty() || w.over; }); if (w.waited.empty()) return; const ShowWatch::One o = w.waited.front(); w.waited.pop_front(); w.waiting = true; l.unlock();
        const u64 t = w.wait(device.device, o.chain, o.id, 3'000'000'000ull) == VK_SUCCESS ? show_clock() : 0; l.lock(); w.seen[o.id] = t; }
}
static void show_watching() {
    ShowWatch& w = show_watch; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); std::unique_lock l(w.lock); for (;;) {
        w.busy = false; w.news.notify_all(); w.news.wait(l, [&] { return !w.handed.empty() || w.over; }); if (w.handed.empty()) return; ShowWatch::One o = w.handed.front(); w.handed.pop_front(); w.busy = true; l.unlock();
        u64 done = 0, seen = 0; l.lock(); if (o.id) { w.news.wait(l, [&] { return w.seen.count(o.id) != 0; }); seen = w.seen[o.id]; w.seen.erase(o.id); } if (o.number) { w.news.wait(l, [&] { return w.done.count(o.number) != 0; }); done = w.done[o.number]; w.done.erase(o.number); } if (w.file) fprintf(w.file, "%llu %llu %llu %llu %llu %llu\n", (unsigned long long)o.call, (unsigned long long)o.back, (unsigned long long)done, (unsigned long long)seen, (unsigned long long)o.meant, (unsigned long long)o.given); }
}
static void show_watch_calm() { if (!show_watch.thread) return; std::unique_lock l(show_watch.lock); show_watch.news.wait(l, [] { return show_watch.handed.empty() && !show_watch.busy && show_watch.waited.empty() && !show_watch.waiting; }); }      // before a chain goes away
static void show_watch_start(bool screen) {
    if (!show_watched()) return; ShowWatch& w = show_watch; w.screen = screen; w.wait = screen ? (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(device.device, "vkWaitForPresentKHR") : nullptr; if (const char* e = getenv("TMX_SHOWN")) w.file = fopen(e, "w");
    w.over = false; w.told.clear(); w.handed.clear(); w.sent.clear(); w.done.clear(); w.waited.clear(); w.seen.clear(); show_by = show_through; w.thread = new std::thread(show_watching); w.card = new std::thread(show_card); w.eye = new std::thread(show_eye); log("graphics: the pictures' moments are written down%s", w.wait ? ", also when they reach the screen" : "");
}
static void show_watch_stop() { ShowWatch& w = show_watch; if (!w.thread) return; show_by = nullptr; { std::lock_guard l(w.lock); w.over = true; } w.news.notify_all(); w.thread->join(); w.card->join(); w.eye->join(); delete w.thread; delete w.card; delete w.eye; w.thread = w.card = w.eye = nullptr; if (w.file) fclose(w.file); w.file = nullptr; }

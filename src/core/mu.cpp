#include "core/mu.h"
#include <mutex>

namespace folio {
namespace {
std::mutex g_locks[FZ_LOCK_MAX];
void lockFn(void*, int i) { g_locks[i].lock(); }
void unlockFn(void*, int i) { g_locks[i].unlock(); }
fz_locks_context g_lockCtx{nullptr, lockFn, unlockFn};
} // namespace

fz_context* baseContext() {
    static fz_context* ctx = [] {
        fz_context* c = fz_new_context(nullptr, &g_lockCtx, 256u << 20);
        if (!c) throw std::runtime_error("cannot create MuPDF context");
        fz_try(c) { fz_register_document_handlers(c); }
        fz_catch(c) { throw std::runtime_error("cannot register MuPDF handlers"); }
        return c;
    }();
    return ctx;
}

fz_context* threadContext() {
    thread_local fz_context* ctx = fz_clone_context(baseContext());
    return ctx;
}
} // namespace folio

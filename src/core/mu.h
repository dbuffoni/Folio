// Thin C++ layer over MuPDF: shared context with locks, exceptions instead of longjmp.
#pragma once
#include <mupdf/fitz.h>
#include <mupdf/pdf.h>
#include <QString>
#include <stdexcept>
#include <string>

namespace folio {

struct PdfError : std::runtime_error {
    explicit PdfError(const std::string& m, bool pw = false) : std::runtime_error(m), passwordRequired(pw) {}
    bool passwordRequired;
};

/// Process-wide base context (thread-safe: lock callbacks installed).
fz_context* baseContext();
/// A context cloned for the calling thread (created on first use). Use it for anything that runs off the main thread.
fz_context* threadContext();

/// Run `f` inside fz_try; a MuPDF error becomes a PdfError. Keep C++ objects with destructors out of `f`'s hot path
/// where possible (a MuPDF throw longjmps over them).
template <class F>
void guard(fz_context* ctx, F&& f) {
    char msg[512];
    int failed = 0, pw = 0;
    fz_try(ctx) { f(); }
    fz_catch(ctx) {
        failed = 1;
        fz_strlcpy(msg, fz_caught_message(ctx), sizeof msg);
    }
    if (failed) throw PdfError(msg, pw != 0);
}

inline QString qs(const char* s) { return QString::fromUtf8(s ? s : ""); }

} // namespace folio

// Printing (FR-VIEW-09): pages are rendered at the printer resolution in a worker thread (in bands, so memory stays
// bounded) and painted to the QPrinter there; the GUI shows progress and can cancel.
#pragma once
#include "core/pdfdoc.h"
#include <QList>
#include <QObject>
#include <QPrinter>
#include <atomic>
#include <functional>

namespace folio::print {
enum class Scale { FitToPage, ActualSize };
struct Request {
    QList<int> pages;            // 0-based, in print order
    int copies = 1;              // copies still to be produced in software (0/1 = none extra)
    bool collate = true;
    Scale scale = Scale::FitToPage;
    int maxDpi = 600;            // render resolution cap
};
/// Pages selected in a print dialog (honours the range, 1-based in QPrinter). Empty when the range is invalid.
QList<int> pagesFor(const QPrinter& printer, int pageCount);
/// Synchronous print loop (runs on the calling thread; `cancel` is polled between bands).
/// Returns false on failure/cancel. `progress(done, total)` is called after each printed page.
bool printPages(const PdfDoc& doc, QPrinter& printer, const Request& req, const std::atomic<bool>& cancel,
                const std::function<void(int, int)>& progress = {}, QString* error = nullptr);

/// Test seam: replaces the system print dialog. Returns true to print (the hook configures the printer: range, copies...).
void setDialogHook(std::function<bool(QPrinter&)> f);

/// Async wrapper used by the UI. Takes ownership of the printer. `finished` is emitted on the GUI thread.
class Job : public QObject {
    Q_OBJECT
public:
    Job(PdfDoc* doc, QPrinter* printer, Request req, QObject* parent = nullptr);
    ~Job() override;
    void start();
    void cancel() { m_cancel = true; }
    bool running() const { return m_running; }
signals:
    void progress(int done, int total);
    void finished(bool ok, const QString& error);
private:
    PdfDoc* m_doc; QPrinter* m_printer; Request m_req;
    std::atomic<bool> m_cancel{false};
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_alive{true};
};
}

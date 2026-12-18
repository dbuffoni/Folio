// Run a long job on the thread pool, reporting to a ProgressTask (the shell's progress dialog) with cancel support.
#pragma once
#include "ui/mainwindow.h"
#include <QMetaObject>
#include <QPointer>
#include <QThreadPool>
#include <atomic>
#include <functional>
#include <memory>

namespace folio::organise {

using ProgressFn = std::function<void(int done, int total)>;

/// `work` runs in a worker thread; `done` runs in the GUI thread with its result (also when cancelled: the result
/// decides). `task` may be null (no UI). Everything `work` touches must be thread-safe or private to it.
template <class R>
void runJob(ProgressTask* task, std::shared_ptr<std::atomic<bool>> cancel, std::function<R(const std::atomic<bool>&, const ProgressFn&)> work, std::function<void(R)> done) {
    if (!cancel) cancel = std::make_shared<std::atomic<bool>>(false);
    QPointer<ProgressTask> t(task);
    if (t) QObject::connect(t.data(), &ProgressTask::cancelRequested, t.data(), [cancel] { *cancel = true; });
    ProgressFn progress = [t](int d, int total) {
        if (!t) return;
        QMetaObject::invokeMethod(t.data(), [t, d, total] { if (t) t->setValue(total > 0 ? double(d) / total : -1.0); }, Qt::QueuedConnection);
    };
    auto* ctx = new QObject;           // lives until the result is delivered in the GUI thread
    QThreadPool::globalInstance()->start([=] {
        R r = work(*cancel, progress);
        QMetaObject::invokeMethod(ctx, [ctx, r = std::move(r), done]() mutable { done(std::move(r)); ctx->deleteLater(); }, Qt::QueuedConnection);
    });
}

} // namespace folio::organise

// Run a long job on the thread pool with a progress dialog (shown only after 400 ms) and a Cancel button.
#pragma once
#include <QMetaObject>
#include <QPointer>
#include <QProgressDialog>
#include <QThreadPool>
#include <atomic>
#include <functional>
#include <memory>

namespace folio::organise {

using ProgressFn = std::function<void(int done, int total)>;

/// `work` runs in a worker thread; `done` runs in the GUI thread with its result (also when cancelled: the result
/// decides). Everything `work` touches must be thread-safe or private to it.
template <class R>
void runJob(QWidget* parent, const QString& title, std::function<R(const std::atomic<bool>&, const ProgressFn&)> work, std::function<void(R)> done) {
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    auto* dlg = new QProgressDialog(title, QObject::tr("Cancel"), 0, 0, parent);
    dlg->setObjectName(QStringLiteral("job-progress"));
    dlg->setWindowTitle(title);
    dlg->setWindowModality(Qt::WindowModal);
    dlg->setMinimumDuration(400);
    dlg->setAutoClose(false);
    dlg->setAutoReset(false);
    auto finished = std::make_shared<bool>(false);
    QObject::connect(dlg, &QProgressDialog::canceled, dlg, [cancel, finished] { if (!*finished) *cancel = true; });
    QPointer<QProgressDialog> pd(dlg);
    ProgressFn progress = [pd](int d, int t) {
        if (!pd) return;
        QMetaObject::invokeMethod(pd.data(), [pd, d, t] { if (pd) { pd->setMaximum(std::max(1, t)); pd->setValue(d); } }, Qt::QueuedConnection);
    };
    QThreadPool::globalInstance()->start([=] {
        R r = work(*cancel, progress);
        if (!pd) return;
        QMetaObject::invokeMethod(pd.data(), [pd, finished, r = std::move(r), done]() mutable {
            if (!pd) return;
            *finished = true;
            pd->close();
            pd->deleteLater();
            done(std::move(r));
        }, Qt::QueuedConnection);
    });
}

} // namespace folio::organise

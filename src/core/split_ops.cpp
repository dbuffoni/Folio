#include "core/split_ops.h"
#include "core/organise_ops.h"
#include "core/organise_raw.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace folio::split {
using raw::Grafter;
using raw::RawDoc;

static QString tr(const char* s) { return QCoreApplication::translate("split", s); }

static Part makePart(int n, const QList<int>& pages) {
    Part p;
    p.n = n; p.pages = pages;
    p.from = *std::min_element(pages.begin(), pages.end()) + 1;
    p.to = *std::max_element(pages.begin(), pages.end()) + 1;
    return p;
}

bool planParts(int pageCount, Mode mode, const QStringList& ranges, int everyN, QList<Part>* out, QString* error) {
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    if (pageCount < 1) return fail(tr("The document has no pages"));
    QList<Part> parts;
    switch (mode) {
    case Mode::Ranges: {
        int n = 0;
        for (const QString& r : ranges) {
            if (r.trimmed().isEmpty()) continue;
            QList<int> pages;
            QString e;
            if (!organise::parseRanges(r, pageCount, &pages, &e)) return fail(tr("Range “%1”: %2").arg(r.trimmed(), e));
            parts << makePart(++n, pages);
        }
        if (parts.isEmpty()) return fail(tr("Add at least one page range"));
        break;
    }
    case Mode::EveryN:
        if (everyN < 1) return fail(tr("Pages per file must be at least 1"));
        for (int p = 0, n = 0; p < pageCount; p += everyN) {
            QList<int> pages;
            for (int k = p; k < std::min(pageCount, p + everyN); ++k) pages << k;
            parts << makePart(++n, pages);
        }
        break;
    case Mode::Single:
        for (int p = 0; p < pageCount; ++p) parts << makePart(p + 1, {p});
        break;
    }
    *out = parts;
    return true;
}

bool expandTemplate(const QString& tmplIn, const QString& baseName, const Part& part, int total, QString* name, QString* error) {
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    QString t = tmplIn.trimmed();
    if (t.isEmpty()) t = QString::fromLatin1(kDefaultTemplate);
    static const QRegularExpression tokenRe(QStringLiteral("\\{[^}]*\\}"));
    for (auto it = tokenRe.globalMatch(t); it.hasNext();) {
        QString tok = it.next().captured();
        if (tok != "{name}" && tok != "{n}" && tok != "{from}" && tok != "{to}") return fail(tr("Unknown token %1").arg(tok));
    }
    const int pad = QString::number(total).size();
    t.replace("{name}", baseName).replace("{n}", QString::number(part.n).rightJustified(pad, '0'))
        .replace("{from}", QString::number(part.from)).replace("{to}", QString::number(part.to));
    static const QRegularExpression bad(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]"));
    t.replace(bad, "_");
    t = t.trimmed();
    if (t.isEmpty() || t == "." || t == "..") return fail(tr("The name template produces an empty file name"));
    if (!t.endsWith(".pdf", Qt::CaseInsensitive)) t += ".pdf";
    *name = t;
    return true;
}

bool planFiles(const QList<Part>& parts, const QString& tmpl, const QString& base, const QDir& folder, Conflict policy, QList<PlannedFile>* out, QString* error) {
    QSet<QString> taken;
    QList<PlannedFile> res;
    auto exists = [&](const QString& n) { return taken.contains(n.toLower()) || (!folder.path().isEmpty() && folder.exists(n)); };
    for (const Part& part : parts) {
        QString name;
        if (!expandTemplate(tmpl, base, part, int(parts.size()), &name, error)) return false;
        bool conflict = exists(name);
        if (conflict && (policy == Conflict::AutoNumber || taken.contains(name.toLower()))) {
            QString stem = QFileInfo(name).completeBaseName();
            for (int k = 2; exists(name); ++k) name = QStringLiteral("%1 (%2).pdf").arg(stem).arg(k);
            conflict = false;
        }
        taken.insert(name.toLower());
        res.push_back(PlannedFile{part, name, conflict});
    }
    *out = res;
    return true;
}

Result execute(const QByteArray& data, const QString& password, const QList<PlannedFile>& files, const QDir& folder, bool overwrite,
               const std::atomic<bool>* cancel, const std::function<void(int, int)>& progress) {
    Result res;
    try {
        RawDoc::Status st;
        QString err;
        auto src = RawDoc::openData(data, password, &st, &err);
        if (!src) { res.error = err.isEmpty() ? tr("Cannot open the source document") : err; return res; }
        if (!QDir().mkpath(folder.absolutePath())) { res.error = tr("Cannot create the folder %1").arg(folder.absolutePath()); return res; }
        for (int k = 0; k < files.size(); ++k) {
            if (cancel && cancel->load()) { res.cancelled = true; return res; }
            const PlannedFile& f = files[k];
            if (f.conflict && !overwrite) {
                res.skipped << f.name;
            } else {
                auto out = RawDoc::create();
                {
                    Grafter g(*out);
                    for (int p : f.part.pages) g.page(src->pdf(), p);
                    g.finish(src->pdf());
                }
                if (!out->saveTo(folder.filePath(f.name), &err)) { res.error = tr("%1: %2").arg(f.name, err); return res; }
                res.written << f.name;
            }
            if (progress) progress(k + 1, int(files.size()));
        }
    } catch (const PdfError& e) {
        res.error = QString::fromUtf8(e.what());
    }
    return res;
}

} // namespace folio::split

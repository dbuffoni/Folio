#include <QMutexLocker>
#include "core/edit_outline.h"
#include <QDebug>
#include <functional>

namespace folio::edit {

static int pageOfDest(fz_context* c, pdf_document* doc, pdf_obj* dest, QPointF* pos) {
    if (!dest) return -1;
    if (pdf_is_name(c, dest) || pdf_is_string(c, dest)) {
        dest = pdf_lookup_dest(c, doc, dest);
        if (!dest) return -1;
    }
    if (pdf_is_dict(c, dest)) dest = pdf_dict_get(c, dest, PDF_NAME(D));
    if (!pdf_is_array(c, dest)) return -1;
    pdf_obj* pg = pdf_array_get(c, dest, 0);
    int idx = -1;
    if (pdf_is_dict(c, pg)) {
        idx = pdf_lookup_page_number(c, doc, pg);
        if (idx < 0 || idx >= pdf_count_pages(c, doc) || pdf_to_num(c, pdf_lookup_page_obj(c, doc, idx)) != pdf_to_num(c, pg)) idx = -1;
    }
    if (pos && idx >= 0 && pdf_name_eq(c, pdf_array_get(c, dest, 1), PDF_NAME(XYZ))) *pos = QPointF(pdf_to_real(c, pdf_array_get(c, dest, 2)), pdf_to_real(c, pdf_array_get(c, dest, 3)));
    return idx;
}

static void loadLevel(fz_context* c, pdf_document* doc, pdf_obj* first, QVector<BNode>& out, int depth) {
    if (depth > 40) return;
    int guardN = 0;
    for (pdf_obj* it = first; it && pdf_is_dict(c, it) && guardN++ < 100000; it = pdf_dict_get(c, it, PDF_NAME(Next))) {
        BNode n;
        n.objNum = pdf_to_num(c, it);
        n.title = QString::fromUtf8(pdf_to_text_string(c, pdf_dict_get(c, it, PDF_NAME(Title))));
        int cnt = pdf_to_int(c, pdf_dict_get(c, it, PDF_NAME(Count)));
        n.open = cnt > 0;
        pdf_obj* dest = pdf_dict_get(c, it, PDF_NAME(Dest));
        pdf_obj* act = pdf_dict_get(c, it, PDF_NAME(A));
        if (!dest && act) {
            pdf_obj* s = pdf_dict_get(c, act, PDF_NAME(S));
            if (pdf_name_eq(c, s, PDF_NAME(GoTo))) dest = pdf_dict_get(c, act, PDF_NAME(D));
            else if (pdf_name_eq(c, s, PDF_NAME(URI))) n.uri = QString::fromUtf8(pdf_to_text_string(c, pdf_dict_get(c, act, PDF_NAME(URI))));
        }
        if (dest || (act && n.uri.isEmpty())) {
            QPointF pos;
            n.page = pageOfDest(c, doc, dest, &pos);
            if (n.page < 0 && dest) n.targetRemoved = true;
        }
        loadLevel(c, doc, pdf_dict_get(c, it, PDF_NAME(First)), n.kids, depth + 1);
        out.push_back(n);
    }
}

QVector<BNode> loadOutline(PdfDoc& d) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    fz_context* c = d.ctx();
    QVector<BNode> out;
    guard(c, [&] {
        pdf_obj* root = pdf_dict_getp(c, pdf_trailer(c, d.pdf()), "Root/Outlines");
        if (root) loadLevel(c, d.pdf(), pdf_dict_get(c, root, PDF_NAME(First)), out, 0);
    });
    return out;
}

static int visibleCount(const BNode& n) {
    int v = 0;
    for (const BNode& k : n.kids) { ++v; if (k.open) v += visibleCount(k); }
    return v;
}

namespace {
struct Writer {
    PdfDoc& d; fz_context* c;
    pdf_obj* makeDest(const BNode& n) {
        pdf_obj* arr = pdf_new_array(c, d.pdf(), 5);
        fz_try(c) {
            pdf_obj* po = pdf_lookup_page_obj(c, d.pdf(), n.page);
            QPointF u = d.pageToPdf(n.page).map(QPointF(n.x, n.y));
            pdf_array_push(c, arr, po);
            pdf_array_push(c, arr, PDF_NAME(XYZ));
            pdf_array_push_real(c, arr, u.x());
            pdf_array_push_real(c, arr, u.y());
            pdf_array_push(c, arr, PDF_NULL);
        }
        fz_catch(c) { pdf_drop_obj(c, arr); fz_rethrow(c); }
        return arr;
    }
    // returns {first,last} owned refs
    void level(const QVector<BNode>& nodes, pdf_obj* parent, pdf_obj*& first, pdf_obj*& last) {
        first = last = nullptr;
        pdf_obj* prev = nullptr;
        for (const BNode& n : nodes) {
            pdf_obj* o = nullptr;
            if (n.objNum > 0) o = pdf_new_indirect(c, d.pdf(), n.objNum, 0);
            else o = pdf_add_new_dict(c, d.pdf(), 8);
            fz_try(c) {
                pdf_dict_del(c, o, PDF_NAME(Prev)); pdf_dict_del(c, o, PDF_NAME(Next));
                pdf_dict_del(c, o, PDF_NAME(First)); pdf_dict_del(c, o, PDF_NAME(Last)); pdf_dict_del(c, o, PDF_NAME(Count));
                pdf_dict_put(c, o, PDF_NAME(Parent), parent);
                if (n.objNum == 0 || n.titleChanged) pdf_dict_put_text_string(c, o, PDF_NAME(Title), n.title.toUtf8().constData());
                if ((n.objNum == 0 || n.targetChanged) && n.page >= 0) {
                    pdf_obj* dest = makeDest(n);
                    fz_try(c) { pdf_dict_del(c, o, PDF_NAME(A)); pdf_dict_put(c, o, PDF_NAME(Dest), dest); }
                    fz_always(c) pdf_drop_obj(c, dest);
                    fz_catch(c) fz_rethrow(c);
                }
                if (prev) { pdf_dict_put(c, o, PDF_NAME(Prev), prev); pdf_dict_put(c, prev, PDF_NAME(Next), o); }
                if (!n.kids.isEmpty()) {
                    pdf_obj *f = nullptr, *l = nullptr;
                    level(n.kids, o, f, l);
                    fz_try(c) {
                        pdf_dict_put(c, o, PDF_NAME(First), f); pdf_dict_put(c, o, PDF_NAME(Last), l);
                        int v = visibleCount(n);
                        pdf_dict_put_int(c, o, PDF_NAME(Count), n.open ? v : -v);
                    }
                    fz_always(c) { pdf_drop_obj(c, f); pdf_drop_obj(c, l); }
                    fz_catch(c) fz_rethrow(c);
                }
            }
            fz_catch(c) { pdf_drop_obj(c, o); pdf_drop_obj(c, prev); pdf_drop_obj(c, first); fz_rethrow(c); }
            if (!first) first = pdf_keep_obj(c, o);
            pdf_drop_obj(c, prev);
            prev = o;
        }
        last = prev;
    }
};
}

void saveOutline(PdfDoc& d, const QVector<BNode>& tree, const QString& label) {
    d.edit(label.isEmpty() ? QObject::tr("Edit bookmarks") : label, [&] {
        fz_context* c = d.ctx();
        guard(c, [&] {
            pdf_obj* rootDict = pdf_dict_get(c, pdf_trailer(c, d.pdf()), PDF_NAME(Root));
            pdf_obj* outlines = pdf_dict_get(c, rootDict, PDF_NAME(Outlines));
            if (tree.isEmpty()) { if (outlines) pdf_dict_del(c, rootDict, PDF_NAME(Outlines)); return; }
            pdf_obj* created = nullptr;
            if (!outlines || !pdf_is_dict(c, outlines)) {
                created = pdf_add_new_dict(c, d.pdf(), 4);
                pdf_dict_put(c, created, PDF_NAME(Type), PDF_NAME(Outlines));
                rootDict = pdf_dict_get(c, pdf_trailer(c, d.pdf()), PDF_NAME(Root));   // the trailer may have moved when objects were added
                pdf_dict_put(c, rootDict, PDF_NAME(Outlines), created);
                outlines = pdf_dict_get(c, rootDict, PDF_NAME(Outlines));
            }
            Writer w{d, c};
            pdf_obj *f = nullptr, *l = nullptr;
            fz_try(c) {
                w.level(tree, outlines, f, l);
                pdf_dict_put(c, outlines, PDF_NAME(First), f);
                pdf_dict_put(c, outlines, PDF_NAME(Last), l);
                int v = 0; for (const BNode& n : tree) { ++v; if (n.open) v += visibleCount(n); }
                pdf_dict_put_int(c, outlines, PDF_NAME(Count), v);
            }
            fz_always(c) { pdf_drop_obj(c, f); pdf_drop_obj(c, l); pdf_drop_obj(c, created); }
            fz_catch(c) fz_rethrow(c);
        });
    });
}

// ================================================================== tree operations
static QVector<BNode>* siblings(QVector<BNode>& t, const Path& p) {
    QVector<BNode>* cur = &t;
    for (int i = 0; i + 1 < p.size(); ++i) {
        if (p[i] < 0 || p[i] >= cur->size()) return nullptr;
        cur = &(*cur)[p[i]].kids;
    }
    return cur;
}
BNode* nodeAt(QVector<BNode>& t, const Path& p) {
    if (p.isEmpty()) return nullptr;
    auto* s = siblings(t, p);
    if (!s || p.last() < 0 || p.last() >= s->size()) return nullptr;
    return &(*s)[p.last()];
}

Path addNode(QVector<BNode>& t, const Path& after, const QString& title, int page, double x, double y) {
    BNode n; n.title = title; n.page = page; n.x = x; n.y = y; n.targetChanged = true; n.titleChanged = true;
    if (after.isEmpty() || !nodeAt(t, after)) { t.push_back(n); return {int(t.size()) - 1}; }
    auto* s = siblings(t, after);
    int at = after.last() + 1;
    s->insert(at, n);
    Path p = after; p.last() = at; return p;
}
bool removeNode(QVector<BNode>& t, const Path& p) {
    auto* s = siblings(t, p);
    if (!s || p.isEmpty() || p.last() < 0 || p.last() >= s->size()) return false;
    s->removeAt(p.last()); return true;
}
bool indentNode(QVector<BNode>& t, Path& p) {
    auto* s = siblings(t, p);
    if (!s || p.isEmpty() || p.last() <= 0 || p.last() >= s->size()) return false;
    BNode n = (*s)[p.last()];
    s->removeAt(p.last());
    BNode& prev = (*s)[p.last() - 1];
    prev.kids.push_back(n); prev.open = true;
    p.last() -= 1; p.push_back(int(prev.kids.size()) - 1);
    return true;
}
bool outdentNode(QVector<BNode>& t, Path& p) {
    if (p.size() < 2) return false;
    auto* s = siblings(t, p);
    if (!s || p.last() >= s->size()) return false;
    BNode n = (*s)[p.last()];
    s->removeAt(p.last());
    Path parent = p; parent.removeLast();
    auto* ps = siblings(t, parent);
    int at = parent.last() + 1;
    ps->insert(at, n);
    p = parent; p.last() = at; return true;
}
bool moveNode(QVector<BNode>& t, Path& p, int delta) {
    auto* s = siblings(t, p);
    if (!s || p.isEmpty()) return false;
    int to = p.last() + delta;
    if (p.last() < 0 || p.last() >= s->size() || to < 0 || to >= s->size()) return false;
    s->move(p.last(), to); p.last() = to; return true;
}
bool moveNodeTo(QVector<BNode>& t, const Path& from, const Path& parent, int index, Path* result) {
    if (from.isEmpty() || !nodeAt(t, from)) return false;
    // cannot move into itself
    if (parent.size() >= from.size() && parent.mid(0, from.size()) == from) return false;
    BNode n = *nodeAt(t, from);
    // adjust parent path and index for the removal
    Path par = parent; int idx = index;
    Path fromParent = from; fromParent.removeLast();
    if (fromParent == parent.mid(0, fromParent.size()) && par.size() > fromParent.size() && par[fromParent.size()] > from.last()) par[fromParent.size()]--;
    if (fromParent == parent && idx > from.last()) idx--;
    removeNode(t, from);
    QVector<BNode>* dst = &t;
    for (int i : par) { if (i < 0 || i >= dst->size()) return false; dst = &(*dst)[i].kids; }
    idx = std::clamp(idx, 0, int(dst->size()));
    dst->insert(idx, n);
    if (result) { *result = par; result->push_back(idx); }
    return true;
}
int countAll(const QVector<BNode>& t) { int n = 0; for (const auto& x : t) n += 1 + countAll(x.kids); return n; }

} // namespace folio::edit

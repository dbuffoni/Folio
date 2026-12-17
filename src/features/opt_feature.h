// Reduce file size (FR-OPT-01,07,09,11) and extract tables (FR-OPT-12): controllers behind qml/app/AppCompressDialog.qml and
// AppTablesDialog.qml, and the entry points used by the commands (and by the Edit area's table tool).
#pragma once
#include "core/opt_compress.h"
#include "core/opt_tables.h"
#include <QAbstractTableModel>
#include <QByteArray>
#include <QObject>
#include <QRectF>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <memory>

namespace folio {
class MainWindow;
namespace opt {

void showCompress(MainWindow& w);
void showTables(MainWindow& w, int page, const QRectF& area);

/// State of the "Reduce file size" dialog: preset, resolutions, JPEG quality and the (asynchronous) size estimate.
class CompressController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int preset READ preset WRITE setPreset NOTIFY changed)             // 0 Light, 1 Balanced, 2 Strong, 3 Custom
    Q_PROPERTY(int colour READ colour WRITE setColour NOTIFY changed)
    Q_PROPERTY(int grey READ grey WRITE setGrey NOTIFY changed)
    Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY changed)
    Q_PROPERTY(QString currentSize READ currentSize CONSTANT)
    Q_PROPERTY(QString estimate READ estimate NOTIFY estimateChanged)
    Q_PROPERTY(bool estimating READ estimating NOTIFY estimateChanged)
    Q_PROPERTY(bool signedDoc READ signedDoc CONSTANT)
    Q_PROPERTY(bool canReplace READ canReplace CONSTANT)
public:
    CompressController(const QByteArray& bytes, bool signedDoc, bool canReplace, QObject* parent = nullptr);
    ~CompressController() override;
    int preset() const { return m_preset; }
    int colour() const { return m_o.colourDpi; }
    int grey() const { return m_o.greyDpi; }
    int quality() const { return m_o.jpegQuality; }
    void setPreset(int p);
    void setColour(int v);
    void setGrey(int v);
    void setQuality(int v);
    QString currentSize() const;
    QString estimate() const { return m_estimate; }
    bool estimating() const { return m_estimating; }
    bool signedDoc() const { return m_signed; }
    bool canReplace() const { return m_canReplace; }
    CompressOptions options() const { return m_o; }
    void startEstimate();                    // immediately (the setters debounce)
signals:
    void changed();
    void estimateChanged();
private:
    void custom();
    QByteArray m_bytes;
    CompressOptions m_o;
    int m_preset = 1;
    bool m_signed, m_canReplace, m_estimating;
    QString m_estimate;
    int m_serial = 0;
    QTimer m_debounce;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    QList<QThread*> m_threads;
};

/// The extracted table: an editable grid (cells, delete row/column, merge/split column) with copy and CSV export.
class TableController : public QAbstractTableModel {
    Q_OBJECT
    Q_PROPERTY(int currentRow READ currentRow NOTIFY currentChanged)
    Q_PROPERTY(int currentColumn READ currentColumn NOTIFY currentChanged)
    Q_PROPERTY(bool ruled READ ruled CONSTANT)
public:
    TableController(MainWindow* w, const Rows& rows, bool ruled, QObject* parent = nullptr);
    int rowCount(const QModelIndex& = {}) const override { return m_rows.size(); }
    int columnCount(const QModelIndex& = {}) const override { return m_rows.isEmpty() ? 0 : m_rows[0].size(); }
    QVariant data(const QModelIndex& i, int role) const override;
    bool setData(const QModelIndex& i, const QVariant& v, int role) override;
    Qt::ItemFlags flags(const QModelIndex&) const override { return Qt::ItemIsEditable | Qt::ItemIsEnabled | Qt::ItemIsSelectable; }
    QHash<int, QByteArray> roleNames() const override { return {{Qt::DisplayRole, "display"}, {Qt::EditRole, "edit"}}; }
    int currentRow() const { return m_row; }
    int currentColumn() const { return m_col; }
    bool ruled() const { return m_ruled; }
    const Rows& rows() const { return m_rows; }
    Q_INVOKABLE void setCurrent(int row, int col);
    Q_INVOKABLE void setCell(int row, int col, const QString& text);
    Q_INVOKABLE void deleteRow();
    Q_INVOKABLE void deleteColumn();
    Q_INVOKABLE void mergeColumns();         // merge the current column with the next one
    Q_INVOKABLE void splitColumn();
    Q_INVOKABLE void copyTsv();
    Q_INVOKABLE void copyCsv();
    Q_INVOKABLE void saveCsv();
signals:
    void currentChanged();
private:
    void reset(const Rows& r);
    MainWindow* m_win;
    Rows m_rows;
    bool m_ruled;
    int m_row = 0, m_col = 0;
};
} // namespace opt
} // namespace folio

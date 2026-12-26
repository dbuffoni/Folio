#include "core/diag.h"
#include "ui/settings.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QSysInfo>
#include <QThread>
#include <atomic>
#include <csignal>
#include <ctime>
#include <cstring>
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>

namespace folio::diag {
namespace {
QMutex g_mutex;
QFile* g_file = nullptr;
QStringList g_secrets;
QtMessageHandler g_previous = nullptr;

// ---- state the signal handler reads: plain memory only, no allocation, no locks ----
constexpr int kRing = 48, kLine = 240;
char g_ring[kRing][kLine];
std::atomic<unsigned> g_ringPos{0};
char g_crashDir[512];
char g_header[1024];
char g_altStack[64 * 1024];

void ringAdd(const QByteArray& line) {
    const unsigned i = g_ringPos.fetch_add(1) % kRing;
    std::strncpy(g_ring[i], line.constData(), kLine - 1);
    g_ring[i][kLine - 1] = 0;
}

void wr(int fd, const char* s) { if (s) { const ssize_t n = ::write(fd, s, std::strlen(s)); (void)n; } }
void wrNum(int fd, long v) {
    char b[24]; int i = 23; b[i] = 0; const bool neg = v < 0; unsigned long u = neg ? -v : v;
    do { b[--i] = char('0' + u % 10); u /= 10; } while (u && i > 1);
    if (neg) b[--i] = '-';
    wr(fd, b + i);
}
void wrHex(int fd, unsigned long v) {
    char b[20]; int i = 19; b[i] = 0;
    do { b[--i] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v && i > 2);
    b[--i] = 'x'; b[--i] = '0';
    wr(fd, b + i);
}

void onCrash(int sig, siginfo_t* info, void*) {
    char path[640];
    std::strncpy(path, g_crashDir, sizeof path - 40);
    path[sizeof path - 40] = 0;
    std::strcat(path, "/crash-");
    char num[24]; int n = 23; num[n] = 0; long t = long(::time(nullptr));
    do { num[--n] = char('0' + t % 10); t /= 10; } while (t);
    std::strcat(path, num + n);
    std::strcat(path, ".log");
    const int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        wr(fd, "Folio crash report\n");
        wr(fd, g_header);
        wr(fd, "signal: "); wrNum(fd, sig); wr(fd, " ("); wr(fd, ::strsignal(sig)); wr(fd, ")\n");
        wr(fd, "fault address: "); wrHex(fd, (unsigned long)(info ? info->si_addr : nullptr)); wr(fd, "\n");
        wr(fd, "\n--- backtrace (module(+offset) [address]) ---\n");
        void* frames[64];
        const int cnt = ::backtrace(frames, 64);
        ::backtrace_symbols_fd(frames, cnt, fd);
        wr(fd, "\n--- last log lines ---\n");
        const unsigned end = g_ringPos.load();
        for (unsigned k = end > kRing ? end - kRing : 0; k < end; ++k) { wr(fd, g_ring[k % kRing]); wr(fd, "\n"); }
        ::close(fd);
    }
    // default action again (SA_RESETHAND): the process still dies the usual way, so a core dump is produced when enabled
    ::raise(sig);
}

QString threadName() { return QThread::currentThread() == QCoreApplication::instance()->thread() ? QStringLiteral("main") : QStringLiteral("worker-%1").arg(quintptr(QThread::currentThreadId()), 0, 16); }

void write(const QString& topic, const QString& text) {
    const QString line = QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + " [" + threadName() + "] " + topic + ": " + redact(text);
    const QByteArray bytes = line.toUtf8();
    ringAdd(bytes);
    QMutexLocker l(&g_mutex);
    if (g_file && g_file->isOpen()) { g_file->write(bytes + '\n'); g_file->flush(); }
}

void handler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg) {
    const char* lvl = type == QtDebugMsg ? "debug" : type == QtInfoMsg ? "info" : type == QtWarningMsg ? "warning" : type == QtCriticalMsg ? "critical" : "fatal";
    write(QStringLiteral("qt-%1%2").arg(lvl, ctx.category && std::strcmp(ctx.category, "default") ? QString(" ") + ctx.category : QString()), msg);
    if (g_previous) g_previous(type, ctx, QString::fromUtf8(redact(msg).toUtf8()));
}
} // namespace

QString logDir() {
    const QString d = settings::dataDir() + QStringLiteral("/logs");
    QDir().mkpath(d);
    return d;
}

QString redact(QString s) {
    {
        QMutexLocker l(&g_mutex);
        for (const QString& k : g_secrets) s.replace(k, QStringLiteral("***"));
    }
    static const QRegularExpression bearer(QStringLiteral("(?i)(bearer\\s+)[A-Za-z0-9._~+/=-]{6,}"));
    static const QRegularExpression skKey(QStringLiteral("\\b(sk|pk|rk|key)-[A-Za-z0-9_-]{8,}"));
    static const QRegularExpression kv(QStringLiteral("(?i)((?:api[_-]?key|token|authorization|password|secret)[\"']?\\s*[:=]\\s*[\"']?)[^\\s\"',;&]{4,}"));
    s.replace(bearer, QStringLiteral("\\1***"));
    s.replace(skKey, QStringLiteral("***"));
    s.replace(kv, QStringLiteral("\\1***"));
    return s;
}

void addSecret(const QString& s) {
    const QString t = s.trimmed();
    if (t.size() < 6) return;
    QMutexLocker l(&g_mutex);
    if (!g_secrets.contains(t)) g_secrets << t;
}

QString tlsReport() {
    QStringList l;
    l << QStringLiteral("Qt %1 (built with %2)").arg(QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR));
    l << QStringLiteral("supportsSsl=%1 activeBackend=%2 backends=%3").arg(QSslSocket::supportsSsl()).arg(QSslSocket::activeBackend(), QSslSocket::availableBackends().join(','));
    l << QStringLiteral("OpenSSL runtime=%1 build=%2").arg(QSslSocket::sslLibraryVersionString(), QSslSocket::sslLibraryBuildVersionString());
    l << QStringLiteral("plugins=%1").arg(QLibraryInfo::path(QLibraryInfo::PluginsPath));
    l << QStringLiteral("system CA certificates=%1").arg(QSslConfiguration::systemCaCertificates().size());
    return l.join(QStringLiteral("; "));
}

QString latestCrashReport() {
    const QStringList l = QDir(logDir()).entryList({QStringLiteral("crash-*.log")}, QDir::Files, QDir::Time);
    return l.isEmpty() ? QString() : l.first();
}

void log(const char* topic, const QString& line) { write(QString::fromLatin1(topic), line); }

void init(const QString& appVersion) {
    static bool handlersInstalled = false;               // a second call (tests) only re-points the files
    const QString dir = logDir();
    const QString path = dir + QStringLiteral("/folio.log");
    if (QFileInfo(path).size() > 1024 * 1024) { QFile::remove(path + ".1"); QFile::rename(path, path + ".1"); }
    { QMutexLocker l(&g_mutex); delete g_file; g_file = nullptr; }
    QFile* file = new QFile(path);
    { QMutexLocker l(&g_mutex); g_file = file; }
    if (!file->open(QIODevice::WriteOnly | QIODevice::Append)) { QMutexLocker l(&g_mutex); delete g_file; g_file = nullptr; }
    // keep only the newest 10 crash reports
    const QStringList old = QDir(dir).entryList({QStringLiteral("crash-*.log")}, QDir::Files, QDir::Time);
    for (int i = 10; i < old.size(); ++i) QFile::remove(dir + '/' + old[i]);

    const QString head = QStringLiteral("Folio %1\nQt %2 on %3 (%4)\nAppImage: %5\nTLS: %6\n")
        .arg(appVersion, QString::fromLatin1(qVersion()), QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture(),
             qEnvironmentVariableIsSet("APPIMAGE") ? QStringLiteral("yes") : QStringLiteral("no"), tlsReport());
    std::strncpy(g_crashDir, dir.toLocal8Bit().constData(), sizeof g_crashDir - 1);
    std::strncpy(g_header, head.toUtf8().constData(), sizeof g_header - 1);
    if (!handlersInstalled) g_previous = qInstallMessageHandler(handler);
    write(QStringLiteral("start"), QStringLiteral("---- Folio %1, pid %2 ----").arg(appVersion).arg(::getpid()));
    write(QStringLiteral("start"), head.simplified());

    // the handler runs on its own stack (a stack overflow must be reportable), and backtrace() is warmed up so it does not allocate later
    if (handlersInstalled) return;
    handlersInstalled = true;
    void* warm[4]; ::backtrace(warm, 4);
    stack_t ss; ss.ss_sp = g_altStack; ss.ss_size = sizeof g_altStack; ss.ss_flags = 0;
    ::sigaltstack(&ss, nullptr);
    struct sigaction sa; std::memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = onCrash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    for (int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) ::sigaction(sig, &sa, nullptr);
}
} // namespace folio::diag

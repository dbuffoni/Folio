// Fixtures for the view / app-shell tests, generated at test time.
#pragma once
#include <QByteArray>
#include <QString>

namespace viewfx {
/// 4 pages A4 (page 2 has /Rotate 90, page 3 is Letter). Page 1 carries three links:
///   -> page 3 (XYZ 100 700), -> rotated page 2 (XYZ 100 700), https://example.com/path, plus a javascript: link.
/// Outline: "Chapter 1" (p1) > "Section 1.1" (p3), "Chapter 2" (p4), "External" (URI).
/// Text: every page shows "Page N", page 1 contains "alpha beta", "Alpha" and "alphabet"; page 3 has "alpha" twice.
QByteArray linked();
/// Same document encrypted with the given user password.
QByteArray encrypted(const QString& password);
/// N plain pages; page i contains the word "needle" when i % every == 0.
QByteArray needles(int pages, int every);
}

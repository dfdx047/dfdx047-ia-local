// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "server/BenchParser.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QVariantMap>

namespace dfdx {

namespace {
QString readTextFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(f.readAll());
}

void parseSummaryValues(const QString& txt, BenchRunRecord& rec)
{
    static const QRegularExpression vramRe(QStringLiteral("PEAK_SYSTEM_VRAM_MIB=(\\d+)"));
    static const QRegularExpression ramRe(QStringLiteral("PEAK_SYSTEM_RAM_MIB=(\\d+)"));
    const auto vm = vramRe.match(txt);
    if (vm.hasMatch()) rec.peakVramMiB = vm.captured(1).toInt();
    const auto rm = ramRe.match(txt);
    if (rm.hasMatch()) rec.peakRamMiB = rm.captured(1).toInt();
}
} // namespace

QVector<BenchRunRecord> BenchParser::parseBenchText(const QString& benchText,
                                                    const QString& summaryText,
                                                    const QString& defaultLabel,
                                                    const QString& sourcePath)
{
    QVector<BenchRunRecord> out;

    static const QRegularExpression sectionRe(QStringLiteral("={10,}\\n([^\\n]+)\\n"));
    static const QRegularExpression buildRe(QStringLiteral("basalt-bench\\s+build\\s+([0-9a-fA-F]+)"));
    static const QRegularExpression spillRe(QStringLiteral("(\\d+)\\s+experts on SSD\\s+\\(([0-9.]+)\\s+GiB\\)"));
    static const QRegularExpression ppRe(QStringLiteral("\\|\\s*(pp\\d+)\\s*\\|\\s*([0-9.]+)\\s*\\|"));
    static const QRegularExpression tgRe(QStringLiteral("\\|\\s*tg\\s+(conv|struct|prose)\\s*\\|\\s*([0-9.]+)\\s*\\|\\s*([0-9.-]+)\\s*\\|\\s*([0-9.-]+)\\s*\\|"));

    // Split by "====" header blocks if multiple sections exist in one txt file
    QStringList blocks;
    QStringList headers;
    auto it = sectionRe.globalMatch(benchText);
    int lastPos = 0;
    QString pendingHeader;
    while (it.hasNext()) {
        const auto m = it.next();
        if (m.capturedStart() > lastPos) {
            const QString chunk = benchText.mid(lastPos, m.capturedStart() - lastPos);
            if (chunk.contains(QStringLiteral("tg conv")) || chunk.contains(QStringLiteral("| pp"))) {
                blocks.append(chunk);
                headers.append(pendingHeader.isEmpty() ? defaultLabel : pendingHeader);
            }
        }
        pendingHeader = m.captured(1).trimmed();
        lastPos = m.capturedEnd();
    }
    if (lastPos < benchText.size()) {
        const QString tail = benchText.mid(lastPos);
        if (tail.contains(QStringLiteral("tg conv")) || tail.contains(QStringLiteral("| pp"))) {
            blocks.append(tail);
            headers.append(pendingHeader.isEmpty() ? defaultLabel : pendingHeader);
        }
    }

    for (int i = 0; i < blocks.size(); ++i) {
        const QString& blk = blocks.at(i);
        BenchRunRecord rec;
        rec.label = headers.at(i);
        rec.sourcePath = sourcePath;
        rec.id = QStringLiteral("%1#%2").arg(sourcePath).arg(i);

        const auto bm = buildRe.match(blk);
        if (bm.hasMatch()) rec.buildSha = bm.captured(1);

        const auto sm = spillRe.match(blk);
        if (sm.hasMatch()) rec.ssdSpillGiB = sm.captured(2).toDouble();

        const auto pm = ppRe.match(blk);
        if (pm.hasMatch()) {
            rec.ppName = pm.captured(1);
            rec.ppTps = pm.captured(2).toDouble();
        }

        auto ti = tgRe.globalMatch(blk);
        while (ti.hasNext()) {
            const auto tm = ti.next();
            const QString kind = tm.captured(1);
            const double tps = tm.captured(2).toDouble();
            const double acc = tm.captured(3).toDouble();
            const double dl = tm.captured(4).toDouble();
            if (kind == QStringLiteral("conv")) {
                rec.tgConv = tps; rec.accConv = acc; rec.dlConv = dl;
            } else if (kind == QStringLiteral("struct")) {
                rec.tgStruct = tps; rec.accStruct = acc; rec.dlStruct = dl;
            } else if (kind == QStringLiteral("prose")) {
                rec.tgProse = tps; rec.accProse = acc; rec.dlProse = dl;
            }
        }

        parseSummaryValues(blk, rec);
        if (!summaryText.isEmpty() && (rec.peakVramMiB == 0 || rec.peakRamMiB == 0)) {
            parseSummaryValues(summaryText, rec);
        }

        if (rec.ppTps > 0.0 || rec.tgConv > 0.0 || rec.tgStruct > 0.0 || rec.tgProse > 0.0) {
            out.append(rec);
        }
    }

    return out;
}

QVector<BenchRunRecord> BenchParser::scanDirectory(const QString& benchmarksDir)
{
    QVector<BenchRunRecord> all;
    QDir root(benchmarksDir);
    if (!root.exists()) return all;

    QDirIterator it(benchmarksDir,
                    {QStringLiteral("bench.txt"), QStringLiteral("update_*.txt")},
                    QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString filePath = it.next();
        const QFileInfo fi(filePath);
        QString label = fi.fileName() == QStringLiteral("bench.txt")
            ? fi.dir().dirName()
            : fi.completeBaseName();
        const QString summaryPath = fi.dir().filePath(QStringLiteral("summary.txt"));
        const QString benchTxt = readTextFile(filePath);
        const QString summaryTxt = QFileInfo::exists(summaryPath) ? readTextFile(summaryPath) : QString();
        all.append(parseBenchText(benchTxt, summaryTxt, label, filePath));
    }
    return all;
}

QVariantList BenchParser::toVariantList(const QVector<BenchRunRecord>& runs)
{
    QVariantList list;
    for (const auto& r : runs) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), r.id);
        m.insert(QStringLiteral("label"), r.label);
        m.insert(QStringLiteral("sourcePath"), r.sourcePath);
        m.insert(QStringLiteral("buildSha"), r.buildSha);
        m.insert(QStringLiteral("ppName"), r.ppName.isEmpty() ? QStringLiteral("pp16384") : r.ppName);
        m.insert(QStringLiteral("ppTps"), r.ppTps);
        m.insert(QStringLiteral("tgConv"), r.tgConv);
        m.insert(QStringLiteral("accConv"), r.accConv);
        m.insert(QStringLiteral("dlConv"), r.dlConv);
        m.insert(QStringLiteral("tgStruct"), r.tgStruct);
        m.insert(QStringLiteral("accStruct"), r.accStruct);
        m.insert(QStringLiteral("dlStruct"), r.dlStruct);
        m.insert(QStringLiteral("tgProse"), r.tgProse);
        m.insert(QStringLiteral("accProse"), r.accProse);
        m.insert(QStringLiteral("dlProse"), r.dlProse);
        m.insert(QStringLiteral("peakVramMiB"), r.peakVramMiB);
        m.insert(QStringLiteral("peakRamMiB"), r.peakRamMiB);
        m.insert(QStringLiteral("ssdSpillGiB"), r.ssdSpillGiB);
        list.append(m);
    }
    return list;
}

} // namespace dfdx

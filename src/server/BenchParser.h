#pragma once

#include <QString>
#include <QVariantList>
#include <QVector>

namespace dfdx {

struct BenchRunRecord {
    QString id;
    QString label;
    QString sourcePath;
    QString buildSha;
    double ppTps = 0.0;
    QString ppName;
    double tgConv = 0.0;
    double accConv = 0.0;
    double dlConv = 0.0;
    double tgStruct = 0.0;
    double accStruct = 0.0;
    double dlStruct = 0.0;
    double tgProse = 0.0;
    double accProse = 0.0;
    double dlProse = 0.0;
    int peakVramMiB = 0;
    int peakRamMiB = 0;
    double ssdSpillGiB = 0.0;
};

class BenchParser {
public:
    static QVector<BenchRunRecord> scanDirectory(const QString& benchmarksDir);
    static QVector<BenchRunRecord> parseBenchText(const QString& benchText,
                                                  const QString& summaryText,
                                                  const QString& defaultLabel,
                                                  const QString& sourcePath);
    static QVariantList toVariantList(const QVector<BenchRunRecord>& runs);
};

} // namespace dfdx

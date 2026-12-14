#include "core/MarkdownExporter.h"

#include <QDir>
#include <QSaveFile>

namespace dfdx {

bool MarkdownExporter::exportScopeToMarkdown(const QString& exportDir,
                                             const QString& filename,
                                             const QString& heading,
                                             const QVector<MemoryRecord>& memories)
{
    QDir().mkpath(exportDir);
    const QString path = exportDir + QLatin1Char('/') + filename;
    QString md;
    md += QStringLiteral("# %1\n\n").arg(heading);
    if (memories.isEmpty()) {
        md += QStringLiteral("*(Nenhuma memória registrada neste escopo.)*\n");
    } else {
        for (const auto& m : memories) {
            md += QStringLiteral("## %1%2\n")
                      .arg(m.pinned ? QStringLiteral("[FIXADA] ") : QString(), m.title);
            md += QStringLiteral("- **ID:** %1 | **Origem:** %2 | **Atualizado:** %3\n\n")
                      .arg(m.id)
                      .arg(m.source, m.updatedAt);
            md += m.content.trimmed() + QStringLiteral("\n\n---\n\n");
        }
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    file.write(md.toUtf8());
    return file.commit();
}

} // namespace dfdx

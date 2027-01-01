// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#include "server/ModelScanner.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QVariantMap>

namespace dfdx {

ModelScanner::ModelScanner(AppSettings* settings, Database* db, QObject* parent)
    : QObject(parent)
    , m_settings(settings)
    , m_db(db)
{
    seedDefaultProfilesIfEmpty();
    rescan();
    reloadProfiles();
}

void ModelScanner::seedDefaultProfilesIfEmpty()
{
    if (!m_db->listServerProfiles().isEmpty()) {
        return;
    }

    ServerProfileRecord p1;
    p1.name = QStringLiteral("Qwen4-35B Engram Q8 (256k · Padrão)");
    p1.isRemote = false;
    p1.host = QStringLiteral("127.0.0.1");
    p1.port = 8080;
    p1.apiKey = QStringLiteral("sk-local");
    p1.modelAlias = QStringLiteral("local");
    p1.modelPath = m_settings->modelsDir() + QStringLiteral("/Qwen4-35B-A3B-UD-Q5_K_XL-engramQ8.basalt");
    p1.profPath = m_settings->modelsDir() + QStringLiteral("/Qwen4-35B-A3B-UD-Q5_K_XL.prof");
    p1.maxContext = 262144;
    p1.kvCache = QStringLiteral("int8");
    p1.ramReserveMiB = 3072;
    p1.vramReserveMiB = 0;
    p1.pleIo = QStringLiteral("direct");
    p1.residentExperts = true;
    p1.drafter = QStringLiteral("dflash2");
    p1.specTokens = 8;
    p1.visionMode = QStringLiteral("dynamic");
    p1.defaultEffort = QStringLiteral("high");
    p1.isActive = true;
    const int64_t id1 = m_db->upsertServerProfile(p1);
    if (id1 > 0) m_db->setActiveServerProfile(id1);

    ServerProfileRecord p2 = p1;
    p2.id = 0;
    p2.isActive = false;
    p2.name = QStringLiteral("Qwen4-35B Econômico (64k · k8v4 · +RAM Livre)");
    p2.maxContext = 65536;
    p2.kvCache = QStringLiteral("k8v4");
    p2.ramReserveMiB = 5120;
    m_db->upsertServerProfile(p2);

    ServerProfileRecord p3;
    p3.name = QStringLiteral("Remoto (Túnel SSH / LAN)");
    p3.isRemote = true;
    p3.host = QStringLiteral("127.0.0.1");
    p3.port = 8080;
    p3.apiKey = QStringLiteral("sk-local");
    p3.modelAlias = QStringLiteral("local");
    p3.maxContext = 262144;
    p3.kvCache = QStringLiteral("int8");
    p3.isActive = false;
    m_db->upsertServerProfile(p3);
}

void ModelScanner::rescan()
{
    m_basaltModels.clear();
    m_expertProfiles.clear();

    QDir dir(m_settings->modelsDir());
    if (dir.exists()) {
        const auto entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto& fi : entries) {
            const QString ext = fi.suffix().toLower();
            QVariantMap map{
                {QStringLiteral("name"), fi.fileName()},
                {QStringLiteral("path"), fi.absoluteFilePath()},
                {QStringLiteral("sizeGiB"), static_cast<double>(fi.size()) / (1024.0 * 1024.0 * 1024.0)},
                {QStringLiteral("sizeMiB"), static_cast<double>(fi.size()) / (1024.0 * 1024.0)},
                {QStringLiteral("mtime"), fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))}
            };
            if (ext == QStringLiteral("basalt")) {
                m_basaltModels.append(map);
            } else if (ext == QStringLiteral("prof")) {
                m_expertProfiles.append(map);
            }
        }
    }
    emit modelsChanged();
}

void ModelScanner::reloadProfiles()
{
    m_serverProfiles.clear();
    m_activeProfileId = 0;

    const auto list = m_db->listServerProfiles();
    for (const auto& sp : list) {
        if (sp.isActive) m_activeProfileId = sp.id;
        QVariantMap m;
        m.insert(QStringLiteral("id"), static_cast<qint64>(sp.id));
        m.insert(QStringLiteral("name"), sp.name);
        m.insert(QStringLiteral("isRemote"), sp.isRemote);
        m.insert(QStringLiteral("host"), sp.host);
        m.insert(QStringLiteral("port"), sp.port);
        m.insert(QStringLiteral("apiKey"), sp.apiKey);
        m.insert(QStringLiteral("modelAlias"), sp.modelAlias);
        m.insert(QStringLiteral("modelPath"), sp.modelPath);
        m.insert(QStringLiteral("profPath"), sp.profPath);
        m.insert(QStringLiteral("maxContext"), sp.maxContext);
        m.insert(QStringLiteral("kvCache"), sp.kvCache);
        m.insert(QStringLiteral("ramReserveMiB"), sp.ramReserveMiB);
        m.insert(QStringLiteral("vramReserveMiB"), sp.vramReserveMiB);
        m.insert(QStringLiteral("pleIo"), sp.pleIo);
        m.insert(QStringLiteral("residentExperts"), sp.residentExperts);
        m.insert(QStringLiteral("drafter"), sp.drafter);
        m.insert(QStringLiteral("specTokens"), sp.specTokens);
        m.insert(QStringLiteral("visionMode"), sp.visionMode);
        m.insert(QStringLiteral("defaultEffort"), sp.defaultEffort);
        m.insert(QStringLiteral("extraArgs"), sp.extraArgs);
        m.insert(QStringLiteral("isActive"), sp.isActive);
        m.insert(QStringLiteral("warning"), warningForProfile(m));
        m_serverProfiles.append(m);
    }
    emit profilesChanged();
}

void ModelScanner::activateProfile(qint64 id)
{
    m_db->setActiveServerProfile(id);
    const auto activeOpt = m_db->getActiveServerProfile();
    if (activeOpt.has_value()) {
        m_settings->setIsRemote(activeOpt->isRemote);
        m_settings->setServerHost(activeOpt->host);
        m_settings->setServerPort(activeOpt->port);
        m_settings->setApiKey(activeOpt->apiKey);
        m_settings->setModelAlias(activeOpt->modelAlias);
        if (!activeOpt->defaultEffort.isEmpty()) m_settings->setDefaultEffort(activeOpt->defaultEffort);
        if (activeOpt->maxContext > 0) m_settings->setDefaultContextLimit(activeOpt->maxContext);
    }
    reloadProfiles();
}

qint64 ModelScanner::saveProfile(const QVariantMap& data)
{
    ServerProfileRecord sp;
    sp.id = data.value(QStringLiteral("id")).toLongLong();
    sp.name = data.value(QStringLiteral("name")).toString().trimmed();
    if (sp.name.isEmpty()) sp.name = QStringLiteral("Perfil Custom");
    sp.isRemote = data.value(QStringLiteral("isRemote"), false).toBool();
    sp.host = data.value(QStringLiteral("host"), QStringLiteral("127.0.0.1")).toString();
    sp.port = data.value(QStringLiteral("port"), 8080).toInt();
    sp.apiKey = data.value(QStringLiteral("apiKey"), QStringLiteral("sk-local")).toString();
    sp.modelAlias = data.value(QStringLiteral("modelAlias"), QStringLiteral("local")).toString();
    sp.modelPath = data.value(QStringLiteral("modelPath")).toString();
    sp.profPath = data.value(QStringLiteral("profPath")).toString();
    sp.maxContext = data.value(QStringLiteral("maxContext"), 262144).toInt();
    sp.kvCache = data.value(QStringLiteral("kvCache"), QStringLiteral("int8")).toString();
    sp.ramReserveMiB = data.value(QStringLiteral("ramReserveMiB"), 3072).toInt();
    sp.vramReserveMiB = data.value(QStringLiteral("vramReserveMiB"), 0).toInt();
    sp.pleIo = data.value(QStringLiteral("pleIo"), QStringLiteral("direct")).toString();
    sp.residentExperts = data.value(QStringLiteral("residentExperts"), true).toBool();
    sp.drafter = data.value(QStringLiteral("drafter"), QStringLiteral("dflash2")).toString();
    sp.specTokens = data.value(QStringLiteral("specTokens"), 8).toInt();
    sp.visionMode = data.value(QStringLiteral("visionMode"), QStringLiteral("dynamic")).toString();
    sp.defaultEffort = data.value(QStringLiteral("defaultEffort"), QStringLiteral("high")).toString();
    sp.extraArgs = data.value(QStringLiteral("extraArgs")).toString();
    sp.isActive = data.value(QStringLiteral("isActive"), false).toBool();

    const int64_t savedId = m_db->upsertServerProfile(sp);
    reloadProfiles();
    return savedId;
}

void ModelScanner::deleteProfile(qint64 id)
{
    m_db->deleteServerProfile(id);
    reloadProfiles();
}

QString ModelScanner::warningForProfile(const QVariantMap& data) const
{
    if (data.value(QStringLiteral("isRemote")).toBool()) return QString();

    QStringList warns;
    const QString kv = data.value(QStringLiteral("kvCache")).toString();
    const int ctx = data.value(QStringLiteral("maxContext")).toInt();
    const int ramRes = data.value(QStringLiteral("ramReserveMiB")).toInt();
    const QString ple = data.value(QStringLiteral("pleIo")).toString();

    if (kv == QStringLiteral("fp16") && ctx >= 131072) {
        warns << QStringLiteral("KV fp16 em >=128k excede 16 GiB VRAM (use int8 ou k8v4)");
    }
    if (ple == QStringLiteral("ram")) {
        warns << QStringLiteral("--ple-io ram trava tabela Engram na RAM (risco de OOM em 30 GiB)");
    }
    if (ramRes < 3072) {
        warns << QStringLiteral("--ram-reserve-mib < 3072 deixa pouca margem nos 30 GiB RAM");
    }
    return warns.join(QStringLiteral(" · "));
}

} // namespace dfdx

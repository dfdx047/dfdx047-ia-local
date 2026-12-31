// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once

#include "core/AppSettings.h"
#include "core/Database.h"

#include <QObject>
#include <QVariantList>

namespace dfdx {

class ModelScanner : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList basaltModels READ basaltModels NOTIFY modelsChanged)
    Q_PROPERTY(QVariantList expertProfiles READ expertProfiles NOTIFY modelsChanged)
    Q_PROPERTY(QVariantList serverProfiles READ serverProfiles NOTIFY profilesChanged)
    Q_PROPERTY(qint64 activeProfileId READ activeProfileId NOTIFY profilesChanged)

public:
    explicit ModelScanner(AppSettings* settings, Database* db, QObject* parent = nullptr);

    QVariantList basaltModels() const { return m_basaltModels; }
    QVariantList expertProfiles() const { return m_expertProfiles; }
    QVariantList serverProfiles() const { return m_serverProfiles; }
    qint64 activeProfileId() const { return m_activeProfileId; }

    Q_INVOKABLE void rescan();
    Q_INVOKABLE void reloadProfiles();
    Q_INVOKABLE void activateProfile(qint64 id);
    Q_INVOKABLE qint64 saveProfile(const QVariantMap& data);
    Q_INVOKABLE void deleteProfile(qint64 id);
    Q_INVOKABLE QString warningForProfile(const QVariantMap& data) const;

signals:
    void modelsChanged();
    void profilesChanged();

private:
    void seedDefaultProfilesIfEmpty();

    AppSettings* m_settings = nullptr;
    Database* m_db = nullptr;
    QVariantList m_basaltModels;
    QVariantList m_expertProfiles;
    QVariantList m_serverProfiles;
    qint64 m_activeProfileId = 0;
};

} // namespace dfdx

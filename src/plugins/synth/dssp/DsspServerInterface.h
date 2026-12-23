// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_DSSPSERVERINTERFACE_H
#define DIFFSCOPE_SYNTH_DSSPSERVERINTERFACE_H

#include <optional>

#include <QFuture>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QObject>
#include <QScopedPointer>
#include <QString>

#include <synth/synthglobal.h>

namespace Synth {

    namespace Internal {
        class DsspServerManager;
        class SynthPlugin;
    }

    struct SYNTH_EXPORT DsspServerStatus {
        bool running{};
        bool canStart{};
        bool canStop{};
        bool canRestart{};
        bool packageOperationActive{};
        QString statusText;
        QString host;
        int port{};
        bool autoStart{};
        QString logLevel;
        bool useDefaultDevice{};
        QString executionProvider;
        QString deviceId;
        QString lastErrorMessage;

        bool operator==(const DsspServerStatus &) const = default;
        bool operator!=(const DsspServerStatus &) const = default;
    };

    struct SYNTH_EXPORT DsspExecutionProvider {
        QString id;
        QString name;

        bool operator==(const DsspExecutionProvider &) const = default;
        bool operator!=(const DsspExecutionProvider &) const = default;
    };

    struct SYNTH_EXPORT DsspExecutionDevice {
        QString id;
        QString executionProvider;
        QString description;
        int index{};

        bool operator==(const DsspExecutionDevice &) const = default;
        bool operator!=(const DsspExecutionDevice &) const = default;
    };

    struct SYNTH_EXPORT DsspDeviceCatalogSnapshot {
        QList<DsspExecutionProvider> providers;
        QMap<QString, QList<DsspExecutionDevice>> devicesByProvider;
        std::optional<DsspExecutionDevice> defaultDevice;

        bool operator==(const DsspDeviceCatalogSnapshot &) const = default;
        bool operator!=(const DsspDeviceCatalogSnapshot &) const = default;
    };

    struct SYNTH_EXPORT DsspDeviceProbeResult {
        bool available{true};
        bool ok{};
        DsspDeviceCatalogSnapshot catalog;
        QString errorMessage;
    };

    class DsspServerInterfacePrivate;

    class SYNTH_EXPORT DsspServerInterface : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(DsspServerInterface)
        Q_PROPERTY(bool running READ isRunning NOTIFY statusChanged)
        Q_PROPERTY(bool canStart READ canStart NOTIFY statusChanged)
        Q_PROPERTY(bool canStop READ canStop NOTIFY statusChanged)
        Q_PROPERTY(bool canRestart READ canRestart NOTIFY statusChanged)
        Q_PROPERTY(bool packageOperationActive READ isPackageOperationActive NOTIFY statusChanged)
        Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)

    public:
        ~DsspServerInterface() override;

        DsspServerStatus status() const;
        bool isConfigured() const;
        bool isRunning() const;
        bool isTransitioning() const;
        bool canStart() const;
        bool canStop() const;
        bool canRestart() const;
        bool isPackageOperationActive() const;
        QString statusText() const;

        QFuture<DsspDeviceProbeResult> probeDevices() const;

    public Q_SLOTS:
        void start();
        void stop();
        void restart();

    Q_SIGNALS:
        void statusChanged();

    private:
        friend class Internal::SynthPlugin;

        explicit DsspServerInterface(Internal::DsspServerManager *manager, QObject *parent = nullptr);

        QScopedPointer<DsspServerInterfacePrivate> d_ptr;
    };

}

Q_DECLARE_METATYPE(Synth::DsspServerStatus)
Q_DECLARE_METATYPE(Synth::DsspExecutionProvider)
Q_DECLARE_METATYPE(Synth::DsspExecutionDevice)
Q_DECLARE_METATYPE(Synth::DsspDeviceCatalogSnapshot)
Q_DECLARE_METATYPE(Synth::DsspDeviceProbeResult)

#endif // DIFFSCOPE_SYNTH_DSSPSERVERINTERFACE_H

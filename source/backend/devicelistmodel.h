#pragma once

#include <QAbstractListModel>
#include <vector>
#include "localsendmodels.h"

class DeviceListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        AliasRole,
        IpRole,
        DeviceTypeRole,
        IconRole,
        IsOnlineRole,
        IsSelectedRole,
        PeerDeviceIdRole,
        SignatureVerifiedRole
    };

    explicit DeviceListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setDiscoveredDevices(const std::vector<DeviceItem> &devices);
    void addManualDevice(const DeviceItem &device);
    const DeviceItem *findById(const QString &deviceId) const;

signals:
    void countChanged();

private:
    void rebuildCombinedList();

    std::vector<DeviceItem> m_discovered;
    std::vector<DeviceItem> m_manual;
    std::vector<DeviceItem> m_devices;
};

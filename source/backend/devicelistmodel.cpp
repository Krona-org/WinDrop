#include "devicelistmodel.h"
#include <algorithm>

DeviceListModel::DeviceListModel(QObject *parent)
    : QAbstractListModel(parent) {}

int DeviceListModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_devices.size());
}

QVariant DeviceListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        index.row() >= static_cast<int>(m_devices.size())) {
        return {};
    }

    const auto &dev = m_devices[static_cast<size_t>(index.row())];
    switch (role) {
    case IdRole:         return dev.id;
    case AliasRole:      return dev.alias;
    case IpRole:         return dev.ip;
    case DeviceTypeRole: return dev.deviceType;
    case IconRole:       return dev.icon;
    case IsOnlineRole:          return dev.isOnline;
    case IsSelectedRole:        return dev.isSelected;
    case PeerDeviceIdRole:      return dev.deviceId;
    case SignatureVerifiedRole: return dev.signatureVerified;
    default:                    return {};
    }
}

QHash<int, QByteArray> DeviceListModel::roleNames() const {
    return {
        {IdRole,                "deviceId"},
        {AliasRole,             "alias"},
        {IpRole,                "ip"},
        {DeviceTypeRole,        "deviceType"},
        {IconRole,              "icon"},
        {IsOnlineRole,          "isOnline"},
        {IsSelectedRole,        "isSelected"},
        {PeerDeviceIdRole,      "peerDeviceId"},
        {SignatureVerifiedRole, "signatureVerified"}
    };
}

void DeviceListModel::setDiscoveredDevices(const std::vector<DeviceItem> &devices) {
    m_discovered = devices;
    rebuildCombinedList();
}

void DeviceListModel::addManualDevice(const DeviceItem &device) {
    auto it = std::find_if(m_manual.begin(), m_manual.end(),
                           [&](const DeviceItem &d) { return d.id == device.id; });
    if (it == m_manual.end()) {
        m_manual.push_back(device);
    } else {
        *it = device;
    }
    rebuildCombinedList();
}

const DeviceItem *DeviceListModel::findById(const QString &deviceId) const {
    auto it = std::find_if(m_devices.begin(), m_devices.end(),
                           [&](const DeviceItem &d) { return d.id == deviceId; });
    return (it != m_devices.end()) ? &(*it) : nullptr;
}

void DeviceListModel::rebuildCombinedList() {
    beginResetModel();
    m_devices = m_discovered;
    for (const auto &manual : m_manual) {
        auto exists = std::any_of(m_devices.begin(), m_devices.end(),
                                  [&](const DeviceItem &d) { return d.id == manual.id; });
        if (!exists) {
            m_devices.push_back(manual);
        }
    }
    endResetModel();
    emit countChanged();
}

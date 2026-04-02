#include "qt_window.h"

#include "device.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QPointer>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QThreadPool>

#include <algorithm>
#include <limits>

namespace
{
    qulonglong ParseIpv4SortKey(const QString& ip)
    {
        const QStringList parts = ip.trimmed().split('.');
        if (parts.size() != 4)
        {
            return std::numeric_limits<qulonglong>::max();
        }

        qulonglong value = 0;
        for (const QString& part : parts)
        {
            bool ok = false;
            const int octet = part.toInt(&ok);
            if (!ok || octet < 0 || octet > 255)
            {
                return std::numeric_limits<qulonglong>::max();
            }

            value = (value << 8) | static_cast<qulonglong>(octet);
        }

        return value;
    }

    class SortableTableWidgetItem : public QTableWidgetItem
    {
    public:
        using QTableWidgetItem::QTableWidgetItem;

        void SetSortValue(const QVariant& value)
        {
            setData(Qt::UserRole + 1, value);
        }

        bool operator<(const QTableWidgetItem& other) const override
        {
            const QVariant leftValue = data(Qt::UserRole + 1);
            const QVariant rightValue = other.data(Qt::UserRole + 1);
            if (leftValue.isValid() && rightValue.isValid())
            {
                return leftValue.toULongLong() < rightValue.toULongLong();
            }
            return QTableWidgetItem::operator<(other);
        }
    };

    int GetDeviceIndexForRow(QTableWidget* table, int row)
    {
        if (table == nullptr || row < 0 || row >= table->rowCount())
        {
            return -1;
        }

        QTableWidgetItem* item = table->item(row, 0);
        if (item == nullptr)
        {
            return -1;
        }

        return item->data(Qt::UserRole).toInt();
    }

    QString ToQString(const std::string& value)
    {
        return QString::fromLocal8Bit(value.c_str());
    }

    QString BuildDeviceIdentityKey(const Device& device)
    {
        if (!device.serialNumber.empty())
        {
            return QStringLiteral("sn:") + ToQString(device.serialNumber);
        }

        if (!device.ip.empty())
        {
            return QStringLiteral("ip:") + ToQString(device.ip);
        }

        if (!device.mac.empty())
        {
            return QStringLiteral("mac:") + ToQString(device.mac);
        }

        return QStringLiteral("model:") + ToQString(device.model);
    }

    QString JoinLocalIps(const std::vector<std::string>& values)
    {
        QStringList texts;
        for (const std::string& value : values)
        {
            texts.append(ToQString(value));
        }

        return texts.join(QStringLiteral(", "));
    }

    QString GetSecurityStatusText(const Device& device)
    {
        return (device.initStatus & 0x03) == 1
            ? QString::fromLocal8Bit("未激活")
            : QString::fromLocal8Bit("已激活");
    }

    QColor GetSecurityStatusColor(const Device& device)
    {
        return (device.initStatus & 0x03) == 1
            ? QColor(QStringLiteral("#ffd24d"))
            : QColor(QStringLiteral("#f2f4f8"));
    }

    std::vector<int> GetSelectedDeviceRows(QTableWidget* table)
    {
        std::vector<int> rows;
        if (table == nullptr || table->selectionModel() == nullptr)
        {
            return rows;
        }

        const QModelIndexList indexes = table->selectionModel()->selectedRows();
        rows.reserve(indexes.size());
        for (const QModelIndex& index : indexes)
        {
            if (index.isValid())
            {
                const int deviceIndex = GetDeviceIndexForRow(table, index.row());
                if (deviceIndex >= 0)
                {
                    rows.push_back(deviceIndex);
                }
            }
        }

        std::sort(rows.begin(), rows.end());
        rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
        return rows;
    }

    const Device* GetSelectedDevice(QTableWidget* table)
    {
        if (table == nullptr)
        {
            return nullptr;
        }

        const int row = GetDeviceIndexForRow(table, table->currentRow());
        const std::vector<Device>& devices = GetDevices();
        if (row < 0 || row >= static_cast<int>(devices.size()))
        {
            return nullptr;
        }

        return &devices[row];
    }
}

void DahuaQtWindow::RefreshDeviceTable()
{
    const std::vector<Device>& devices = GetDevices();
    QString currentKey;
    QStringList selectedKeys;
    if (m_deviceTable != nullptr)
    {
        QTableWidgetItem* currentItem = m_deviceTable->item(m_deviceTable->currentRow(), 0);
        if (currentItem != nullptr)
        {
            currentKey = currentItem->data(Qt::UserRole + 2).toString();
        }

        if (m_deviceTable->selectionModel() != nullptr)
        {
            const QModelIndexList selectedRows = m_deviceTable->selectionModel()->selectedRows();
            for (const QModelIndex& index : selectedRows)
            {
                if (!index.isValid())
                {
                    continue;
                }

                QTableWidgetItem* item = m_deviceTable->item(index.row(), 0);
                if (item != nullptr)
                {
                    selectedKeys.append(item->data(Qt::UserRole + 2).toString());
                }
            }
        }
    }

    m_searchLocalIps->setText(JoinLocalIps(GetSearchLocalIPs()));
    m_onlineCountLabel->setText(QString::number(devices.size()));
    const bool sortingEnabled = m_deviceTable->isSortingEnabled();
    m_deviceTable->setSortingEnabled(false);
    m_deviceTable->clearContents();
    m_deviceTable->setRowCount(static_cast<int>(devices.size()));

    for (int i = 0; i < static_cast<int>(devices.size()); ++i)
    {
        SortableTableWidgetItem* indexItem = new SortableTableWidgetItem(QString::number(i + 1));
        indexItem->setData(Qt::UserRole, i);
        indexItem->setData(Qt::UserRole + 2, BuildDeviceIdentityKey(devices[i]));
        indexItem->SetSortValue(i + 1);
        m_deviceTable->setItem(i, 0, indexItem);

        m_deviceTable->setItem(i, 1, new QTableWidgetItem(ToQString(devices[i].model)));

        SortableTableWidgetItem* ipItem = new SortableTableWidgetItem(ToQString(devices[i].ip));
        ipItem->SetSortValue(ParseIpv4SortKey(ToQString(devices[i].ip)));
        m_deviceTable->setItem(i, 2, ipItem);

        QTableWidgetItem* statusItem = new QTableWidgetItem(GetSecurityStatusText(devices[i]));
        statusItem->setForeground(QBrush(GetSecurityStatusColor(devices[i])));
        m_deviceTable->setItem(i, 3, statusItem);
    }

    m_deviceTable->setSortingEnabled(sortingEnabled);

    if (devices.empty())
    {
        ClearSelectedDeviceInfo();
        return;
    }

    QItemSelectionModel* selectionModel = m_deviceTable->selectionModel();
    int restoredCurrentRow = -1;
    if (selectionModel != nullptr)
    {
        selectionModel->clearSelection();
        for (int row = 0; row < m_deviceTable->rowCount(); ++row)
        {
            QTableWidgetItem* item = m_deviceTable->item(row, 0);
            if (item == nullptr)
            {
                continue;
            }

            const QString key = item->data(Qt::UserRole + 2).toString();
            if (selectedKeys.contains(key))
            {
                selectionModel->select(m_deviceTable->model()->index(row, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }
            if (restoredCurrentRow < 0 && key == currentKey)
            {
                restoredCurrentRow = row;
            }
        }
    }

    if (restoredCurrentRow < 0)
    {
        for (int row = 0; row < m_deviceTable->rowCount(); ++row)
        {
            if (m_deviceTable->item(row, 0) != nullptr)
            {
                restoredCurrentRow = row;
                break;
            }
        }
    }

    if (restoredCurrentRow < 0)
    {
        ClearSelectedDeviceInfo();
        return;
    }

    m_deviceTable->setCurrentCell(restoredCurrentRow, 0);
    if (selectionModel != nullptr && !selectionModel->isRowSelected(restoredCurrentRow, QModelIndex()))
    {
        selectionModel->select(m_deviceTable->model()->index(restoredCurrentRow, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }

    UpdateSelectedDeviceInfo();
}

void DahuaQtWindow::RefreshAdapterCombo()
{
    const QString currentValue = m_adapterCombo->currentData().toString();

    m_adapterCombo->clear();
    m_adapterCombo->addItem(QString::fromLocal8Bit("自动"), QStringLiteral("Auto"));

    for (const std::string& ip : GetLocalAdapterIPs())
    {
        const QString text = ToQString(ip);
        m_adapterCombo->addItem(text, text);
    }

    int index = m_adapterCombo->findData(currentValue);
    if (index < 0)
    {
        index = 0;
    }
    m_adapterCombo->setCurrentIndex(index);
}

void DahuaQtWindow::UpdateScanUiState()
{
    if (m_scanButton != nullptr)
    {
        if (m_isScanning)
        {
            m_scanButton->setText(m_hasPendingScan
                ? QString::fromLocal8Bit("扫描中...已排队")
                : QString::fromLocal8Bit("扫描中..."));
        }
        else
        {
            m_scanButton->setText(QString::fromLocal8Bit("刷新"));
        }
    }

    if (m_searchModeCombo != nullptr)
    {
        m_searchModeCombo->setEnabled(!m_isScanning);
    }
}

void DahuaQtWindow::StartAsyncScan(bool refreshAdapterCombo)
{
    if (m_isScanning)
    {
        m_hasPendingScan = true;
        m_pendingRefreshAdapterCombo = m_pendingRefreshAdapterCombo || refreshAdapterCombo;
        UpdateScanUiState();
        return;
    }

    if (refreshAdapterCombo && m_adapterCombo != nullptr)
    {
        const QString selectedAdapter = m_adapterCombo->currentText();
        RefreshAdapterCombo();
        const int selectedIndex = m_adapterCombo->findText(selectedAdapter);
        if (selectedIndex >= 0)
        {
            m_adapterCombo->setCurrentIndex(selectedIndex);
        }
    }

    const QString adapterValue = m_adapterCombo != nullptr ? m_adapterCombo->currentData().toString() : QStringLiteral("Auto");
    const QString targetSpecText = m_targetSpec != nullptr ? m_targetSpec->text().trimmed() : QString();
    const DeviceSearchMode searchMode = IsFullSearchMode() ? DeviceSearchMode::Full : DeviceSearchMode::Fast;

    m_isScanning = true;
    UpdateScanUiState();
    QApplication::setOverrideCursor(Qt::WaitCursor);

    const QByteArray adapterBytes = adapterValue.toLocal8Bit();
    const QByteArray targetSpecBytes = targetSpecText.toLocal8Bit();
    const std::string localIp(adapterBytes.constData(), adapterBytes.size());
    const std::string targetSpec(targetSpecBytes.constData(), targetSpecBytes.size());

    QThreadPool::globalInstance()->start([window = QPointer<DahuaQtWindow>(this), localIp, targetSpec, searchMode]()
    {
        DeviceScanResult result = PerformScanDevices(localIp, targetSpec, searchMode);
        QMetaObject::invokeMethod(qApp, [window, result = std::move(result)]() mutable
        {
            if (window.isNull())
            {
                return;
            }

            CommitScanDevices(result);
            window->RefreshDeviceTable();
            window->m_isScanning = false;
            window->UpdateScanUiState();
            QApplication::restoreOverrideCursor();

            if (window->m_hasPendingScan)
            {
                const bool refreshPendingAdapterCombo = window->m_pendingRefreshAdapterCombo;
                window->m_hasPendingScan = false;
                window->m_pendingRefreshAdapterCombo = false;
                window->StartAsyncScan(refreshPendingAdapterCombo);
            }
        }, Qt::QueuedConnection);
    });
}

bool DahuaQtWindow::IsFullSearchMode() const
{
    return m_searchModeCombo == nullptr || m_searchModeCombo->currentData().toString() != QStringLiteral("fast");
}

void DahuaQtWindow::UpdateActionState()
{
    const bool hasSelection = m_deviceTable != nullptr
        && m_deviceTable->currentRow() >= 0
        && m_deviceTable->currentRow() < m_deviceTable->rowCount();
    const bool hasBatchSelection = m_deviceTable != nullptr && !GetSelectedDeviceRows(m_deviceTable).empty();
    const Device* selectedDevice = GetSelectedDevice(m_deviceTable);
    const bool canActivate = hasSelection && selectedDevice != nullptr && (selectedDevice->initStatus & 0x03) == 1;

    if (m_playButton != nullptr)
    {
        m_playButton->setEnabled(hasSelection);
    }
    if (m_gridPlayButton != nullptr)
    {
        m_gridPlayButton->setEnabled(hasSelection && !m_isStartingPlay);
    }
    if (m_resetPasswordButton != nullptr)
    {
        m_resetPasswordButton->setEnabled(hasSelection);
    }
    if (m_browserButton != nullptr)
    {
        m_browserButton->setEnabled(hasSelection);
    }
    if (m_modifyIpButton != nullptr)
    {
        m_modifyIpButton->setEnabled(hasSelection);
    }
    if (m_restoreFactoryButton != nullptr)
    {
        m_restoreFactoryButton->setEnabled(hasSelection);
    }
    if (m_modifyChannelButton != nullptr)
    {
        m_modifyChannelButton->setEnabled(hasSelection);
    }
    if (m_activateButton != nullptr)
    {
        m_activateButton->setEnabled(canActivate);
    }
    if (m_pushStreamButton != nullptr)
    {
        m_pushStreamButton->setEnabled(hasBatchSelection);
    }
    if (m_ptzPanel != nullptr)
    {
        m_ptzPanel->setEnabled(hasSelection);
    }
}

void DahuaQtWindow::UpdateSelectedDeviceInfo()
{
    const int row = GetDeviceIndexForRow(m_deviceTable, m_deviceTable->currentRow());
    const std::vector<Device>& devices = GetDevices();
    if (row < 0 || row >= static_cast<int>(devices.size()))
    {
        ClearSelectedDeviceInfo();
        return;
    }

    const Device& device = devices[row];
    m_selectedIp->setText(ToQString(device.ip));
    m_selectedMask->setText(ToQString(device.subnetMask));
    m_selectedGateway->setText(ToQString(device.gateway));
    m_selectedModel->setText(ToQString(device.model));
    m_selectedSerial->setText(ToQString(device.serialNumber));
    m_playIp->setText(ToQString(device.ip));
    m_serialValueLabel->setText(ToQString(device.serialNumber));
    m_devicePlaceholderLabel->setText(QString::fromLocal8Bit("设备操作区 - ") + ToQString(device.model));
    UpdateActionState();
}

void DahuaQtWindow::ClearSelectedDeviceInfo()
{
    m_selectedIp->clear();
    m_selectedMask->clear();
    m_selectedGateway->clear();
    m_selectedModel->clear();
    m_selectedSerial->clear();
    m_playIp->clear();
    m_serialValueLabel->clear();
    m_devicePlaceholderLabel->setText(QString::fromLocal8Bit("设备操作区"));
    UpdateActionState();
}

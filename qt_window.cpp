#include "qt_window.h"

#include "LibQREncode/qrencode.h"
#include "dhnetsdk.h"
#include "device.h"
#include "player.h"

#include <QApplication>
#include <QAction>
#include <algorithm>
#include <limits>
#include <QByteArray>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QMenu>
#include <QFrame>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextBrowser>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QStyledItemDelegate>

namespace
{
    constexpr int kMaxRecentPasswords = 8;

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

    QSettings CreateAppSettings()
    {
        return QSettings(QApplication::applicationDirPath() + QStringLiteral("/DahuaQtTool.ini"), QSettings::IniFormat);
    }

    QStringList LoadRecentPasswords()
    {
        QSettings settings = CreateAppSettings();
        return settings.value(QStringLiteral("recentPasswords")).toStringList();
    }

    QString LoadSessionValue(const QString& key, const QString& defaultValue = QString())
    {
        QSettings settings = CreateAppSettings();
        return settings.value(key, defaultValue).toString();
    }

    void SaveRecentPasswords(const QStringList& passwords)
    {
        QSettings settings = CreateAppSettings();
        settings.setValue(QStringLiteral("recentPasswords"), passwords);
    }

    void SaveSessionValue(const QString& key, const QString& value)
    {
        QSettings settings = CreateAppSettings();
        settings.setValue(key, value);
    }

    void RemoveRecentPassword(QComboBox* passwordCombo, const QString& password)
    {
        if (passwordCombo == nullptr)
        {
            return;
        }

        const QString trimmed = password.trimmed();
        QStringList passwords = LoadRecentPasswords();
        passwords.removeAll(trimmed);
        SaveRecentPasswords(passwords);

        const bool blocked = passwordCombo->blockSignals(true);
        passwordCombo->clear();
        passwordCombo->addItems(passwords);
        passwordCombo->setCurrentText(QString());
        passwordCombo->blockSignals(blocked);

        if (LoadSessionValue(QStringLiteral("lastPassword")) == trimmed)
        {
            SaveSessionValue(QStringLiteral("lastPassword"), QString());
        }
    }

    QRect PasswordDeleteIndicatorRect(const QRect& itemRect)
    {
        return QRect(itemRect.right() - 26, itemRect.top(), 22, itemRect.height());
    }

    class PasswordItemDelegate : public QStyledItemDelegate
    {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;

        void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
        {
            QStyleOptionViewItem viewOption(option);
            initStyleOption(&viewOption, index);

            const QWidget* widget = viewOption.widget;
            QStyle* style = widget != nullptr ? widget->style() : QApplication::style();

            const QString text = viewOption.text;
            viewOption.text.clear();
            style->drawControl(QStyle::CE_ItemViewItem, &viewOption, painter, widget);

            QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &viewOption, widget);
            const QRect deleteRect = PasswordDeleteIndicatorRect(viewOption.rect);
            textRect.setRight(deleteRect.left() - 6);

            painter->save();
            painter->setClipRect(viewOption.rect);
            painter->setPen((viewOption.state & QStyle::State_Selected) != 0
                ? viewOption.palette.color(QPalette::HighlightedText)
                : viewOption.palette.color(QPalette::Text));
            painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text);

            QColor deleteColor = (viewOption.state & QStyle::State_Selected) != 0
                ? viewOption.palette.color(QPalette::HighlightedText)
                : QColor(QStringLiteral("#cfd6de"));
            painter->setPen(deleteColor);
            painter->drawText(deleteRect, Qt::AlignCenter, QStringLiteral("×"));
            painter->restore();
        }
    };

    class PasswordComboDeleteFilter : public QObject
    {
    public:
        explicit PasswordComboDeleteFilter(QComboBox* combo)
            : QObject(combo)
            , m_combo(combo)
        {
        }

    protected:
        bool eventFilter(QObject* watched, QEvent* event) override
        {
            if (m_combo == nullptr || watched != m_combo->view()->viewport())
            {
                return QObject::eventFilter(watched, event);
            }

            if (event->type() == QEvent::MouseButtonRelease)
            {
                QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
                const QModelIndex index = m_combo->view()->indexAt(mouseEvent->pos());
                if (index.isValid())
                {
                    const QRect itemRect = m_combo->view()->visualRect(index);
                    if (PasswordDeleteIndicatorRect(itemRect).contains(mouseEvent->pos()))
                    {
                        const QString password = index.data(Qt::DisplayRole).toString();
                        RemoveRecentPassword(m_combo, password);
                        m_combo->hidePopup();
                        return true;
                    }
                }
            }

            return QObject::eventFilter(watched, event);
        }

    private:
        QComboBox* m_combo;
    };

    class PlaySurfaceWidget : public QWidget
    {
    public:
        explicit PlaySurfaceWidget(QWidget* parent = nullptr)
            : QWidget(parent)
        {
        }

    protected:
        void mouseDoubleClickEvent(QMouseEvent* event) override
        {
            if (event != nullptr && event->button() == Qt::LeftButton)
            {
                QWidget* topLevelWindow = window();
                if (topLevelWindow != nullptr)
                {
                    if (topLevelWindow->isFullScreen())
                    {
                        topLevelWindow->showNormal();
                    }
                    else
                    {
                        topLevelWindow->showFullScreen();
                    }
                    event->accept();
                    return;
                }
            }

            QWidget::mouseDoubleClickEvent(event);
        }
    };

    QString CurrentPasswordText(QComboBox* passwordCombo)
    {
        return passwordCombo != nullptr ? passwordCombo->currentText() : QString();
    }

    void AddRecentPassword(QComboBox* passwordCombo, const QString& password)
    {
        if (passwordCombo == nullptr)
        {
            return;
        }

        const QString trimmed = password.trimmed();
        if (trimmed.isEmpty())
        {
            return;
        }

        QStringList passwords = LoadRecentPasswords();
        passwords.removeAll(trimmed);
        passwords.prepend(trimmed);
        while (passwords.size() > kMaxRecentPasswords)
        {
            passwords.removeLast();
        }

        SaveRecentPasswords(passwords);

        const bool blocked = passwordCombo->blockSignals(true);
        passwordCombo->clear();
        passwordCombo->addItems(passwords);
        passwordCombo->setCurrentText(trimmed);
        passwordCombo->blockSignals(blocked);
    }

    void SetPasswordVisible(QComboBox* passwordCombo, bool visible)
    {
        if (passwordCombo == nullptr || passwordCombo->lineEdit() == nullptr)
        {
            return;
        }

        passwordCombo->lineEdit()->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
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

    QLineEdit* CreateReadOnlyEdit()
    {
        QLineEdit* edit = new QLineEdit();
        edit->setReadOnly(true);
        return edit;
    }

    QPushButton* CreateActionButton(const QString& text, QWidget* parent)
    {
        QPushButton* button = new QPushButton(text, parent);
        button->setMinimumHeight(50);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        return button;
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

    bool TryGetIncrementedIpv4(const QString& baseIp, int offset, QString& result)
    {
        const QStringList parts = baseIp.trimmed().split('.');
        if (parts.size() != 4)
        {
            return false;
        }

        unsigned int value = 0;
        for (const QString& part : parts)
        {
            bool ok = false;
            const int octet = part.toInt(&ok);
            if (!ok || octet < 0 || octet > 255)
            {
                return false;
            }
            value = (value << 8) | static_cast<unsigned int>(octet);
        }

        const unsigned long long nextValue = static_cast<unsigned long long>(value) + static_cast<unsigned long long>(offset);
        if (nextValue > 0xFFFFFFFFull)
        {
            return false;
        }

        const unsigned int ipValue = static_cast<unsigned int>(nextValue);
        result = QStringLiteral("%1.%2.%3.%4")
            .arg((ipValue >> 24) & 0xFF)
            .arg((ipValue >> 16) & 0xFF)
            .arg((ipValue >> 8) & 0xFF)
            .arg(ipValue & 0xFF);
        return true;
    }

    QString BuildBatchResultMessage(const QString& successTitle, int successCount, const QStringList& failedDetails)
    {
        QString message = successTitle + QString::fromLocal8Bit(" 成功 ") + QString::number(successCount) + QString::fromLocal8Bit(" 台");
        if (!failedDetails.isEmpty())
        {
            message += QString::fromLocal8Bit("，失败 ") + QString::number(failedDetails.size()) + QString::fromLocal8Bit(" 台：\n") + failedDetails.join(QStringLiteral("\n"));
        }
        return message;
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

    QString SecondaryDialogStyleSheet()
    {
        return QStringLiteral(
            "QDialog { background-color: white; }"
            "QWidget { background-color: white; color: #111111; }"
            "QFrame { background-color: white; border: none; }"
            "QLabel { color: #111111; background-color: transparent; }"
            "QLineEdit, QPlainTextEdit { background-color: white; color: #222222; border: 1px solid #c9d2dc; border-radius: 4px; padding: 4px 8px; min-height: 28px; selection-background-color: #1697f6; }"
            "QPushButton { min-width: 96px; min-height: 34px; background-color: #eef3f8; color: #1f2933; border: 1px solid #c8d3df; border-radius: 4px; }"
            "QPushButton:hover { background-color: #f6f9fc; border-color: #9cb7d6; }"
            "QPushButton:pressed { background-color: #dde7f2; }"
            "QPushButton#HeaderCloseButton { min-width: 32px; max-width: 32px; min-height: 32px; max-height: 32px; background-color: transparent; color: white; border: none; border-radius: 4px; font-size: 16pt; font-weight: 700; }"
            "QPushButton#HeaderCloseButton:hover { background-color: rgba(255,255,255,0.15); }"
            "QPushButton#DialogBottomButton, QPushButton#DialogBottomButtonPrimary { min-width: 0; min-height: 42px; font-size: 12pt; border-radius: 0; border: none; border-top: 1px solid #dde3ea; }"
            "QPushButton#DialogBottomButton { background-color: white; color: #1f2933; }"
            "QPushButton#DialogBottomButton:hover { background-color: #f5f8fb; }"
            "QPushButton#DialogBottomButtonPrimary { background-color: #1697f6; color: white; }"
            "QPushButton#DialogBottomButtonPrimary:hover { background-color: #0f88e6; }"
            "QCheckBox { color: #1f2933; spacing: 8px; }"
            "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #b8c4d2; background-color: white; }"
            "QCheckBox::indicator:checked { background-color: #1697f6; border-color: #1697f6; }");
    }

    QString SecondaryMenuStyleSheet()
    {
        return QStringLiteral(
            "QMenu { background-color: white; border: none; border-radius: 0; padding: 6px; }"
            "QMenu::item { padding: 8px 28px 8px 12px; margin: 2px 0; border-radius: 4px; color: #1f2933; }"
            "QMenu::item:selected { background-color: #edf5ff; color: #0f88e6; }"
            "QMenu::item:disabled { color: #a5afba; background-color: transparent; }"
            "QMenu::separator { height: 1px; background: #e5eaf0; margin: 6px 4px; }");
    }

    QWidget* CreateSecondaryDialogHeader(QDialog& dialog, const QString& title, QPushButton*& closeButton, int minHeight = 42, int pointSize = 14)
    {
        QWidget* headerWidget = new QWidget(&dialog);
        headerWidget->setStyleSheet(QStringLiteral("background-color: #1697f6;"));
        headerWidget->setMinimumHeight(minHeight);

        QHBoxLayout* headerLayout = new QHBoxLayout(headerWidget);
        headerLayout->setContentsMargins(14, 0, 6, 0);

        QLabel* titleLabel = new QLabel(title, headerWidget);
        titleLabel->setStyleSheet(QStringLiteral("color: white; font-size: %1pt; font-weight: 600;").arg(pointSize));

        closeButton = new QPushButton(QStringLiteral("×"), headerWidget);
        closeButton->setObjectName(QStringLiteral("HeaderCloseButton"));

        headerLayout->addWidget(titleLabel);
        headerLayout->addStretch();
        headerLayout->addWidget(closeButton);
        return headerWidget;
    }

    QWidget* CreateSecondaryDialogFooter(QDialog& dialog, const QString& okText, QPushButton*& cancelButton, QPushButton*& okButton)
    {
        QWidget* bottomWidget = new QWidget(&dialog);
        bottomWidget->setStyleSheet(QStringLiteral("background-color: white; border-top: 1px solid #dde3ea;"));

        QHBoxLayout* bottomLayout = new QHBoxLayout(bottomWidget);
        bottomLayout->setContentsMargins(0, 0, 0, 0);
        bottomLayout->setSpacing(0);

        cancelButton = new QPushButton(QString::fromLocal8Bit("取消"), bottomWidget);
        okButton = new QPushButton(okText, bottomWidget);
        cancelButton->setObjectName(QStringLiteral("DialogBottomButton"));
        okButton->setObjectName(QStringLiteral("DialogBottomButtonPrimary"));
        cancelButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        okButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        cancelButton->setMinimumHeight(42);
        okButton->setMinimumHeight(42);
        cancelButton->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: white; color: #1f2933; border: none; border-top: 1px solid #dde3ea; font-size: 12pt; }"
            "QPushButton:hover { background-color: #f5f8fb; }"
            "QPushButton:pressed { background-color: #edf2f7; }"));
        okButton->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: #1697f6; color: white; border: none; border-top: 1px solid #1697f6; font-size: 12pt; }"
            "QPushButton:hover { background-color: #0f88e6; }"
            "QPushButton:pressed { background-color: #0b79cf; }"
            "QPushButton:disabled { background-color: #b7d8f5; color: rgba(255,255,255,0.9); }"));

        bottomLayout->addWidget(cancelButton, 1);
        bottomLayout->addWidget(okButton, 1);
        return bottomWidget;
    }

    void ConfigureSecondaryDialogWindow(QDialog& dialog)
    {
        dialog.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
        dialog.setAttribute(Qt::WA_DeleteOnClose, false);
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

    QByteArray GetQrRawBytes(const std::vector<unsigned char>& qrCode)
    {
        if (qrCode.empty())
        {
            return QByteArray();
        }

        return QByteArray(reinterpret_cast<const char*>(qrCode.data()), static_cast<int>(qrCode.size()));
    }

    QByteArray GetQrTextBytes(const std::vector<unsigned char>& qrCode)
    {
        const QByteArray rawData = GetQrRawBytes(qrCode);
        const int nullPos = rawData.indexOf('\0');
        return nullPos >= 0 ? rawData.left(nullPos) : rawData;
    }

    QString TryExtractPrintableText(const QByteArray& data)
    {
        if (data.isEmpty())
        {
            return QString();
        }

        QString text = QString::fromUtf8(data.constData(), data.size()).trimmed();
        if (text.isEmpty())
        {
            text = QString::fromLocal8Bit(data.constData(), data.size()).trimmed();
        }

        int printableCount = 0;
        for (QChar ch : text)
        {
            if (!ch.isNull() && (ch.isPrint() || ch.isSpace()))
            {
                ++printableCount;
            }
        }

        if (!text.isEmpty() && printableCount * 10 >= text.size() * 8)
        {
            return text;
        }

        return QString();
    }

    QString TryExtractQrText(const std::vector<unsigned char>& qrCode)
    {
        return TryExtractPrintableText(GetQrTextBytes(qrCode));
    }

    QByteArray TryDecodeBase64Payload(const QByteArray& source)
    {
        if (source.isEmpty())
        {
            return QByteArray();
        }

        QByteArray text = source.trimmed();
        const QByteArray dataPrefix("base64,");
        const int prefixPos = text.indexOf(dataPrefix);
        if (prefixPos >= 0)
        {
            text = text.mid(prefixPos + dataPrefix.size());
        }

        text.replace("\r", "");
        text.replace("\n", "");
        text.replace("\t", "");
        text.replace(" ", "");

        if (text.isEmpty())
        {
            return QByteArray();
        }

        return QByteArray::fromBase64(text, QByteArray::Base64Encoding);
    }

    bool TryLoadQrPixmap(const QByteArray& data, QPixmap& pixmap)
    {
        return !data.isEmpty() && pixmap.loadFromData(data);
    }

    bool TryLoadSvgFilePixmap(const QByteArray& data, const QString& filePath, QPixmap& pixmap)
    {
        if (data.isEmpty())
        {
            return false;
        }

        QFile file(filePath);
        if (!file.open(QIODevice::WriteOnly))
        {
            return false;
        }
        file.write(data.constData(), data.size());
        file.close();

        return pixmap.load(filePath);
    }

    QString DetectQrTextType(const QString& text)
    {
        const QString trimmed = text.trimmed();
        if (trimmed.isEmpty())
        {
            return QString();
        }

        if (trimmed.startsWith(QStringLiteral("data:image/"), Qt::CaseInsensitive))
        {
            return QString::fromLocal8Bit("Data URI 图片");
        }

        const QUrl url(trimmed);
        if (url.isValid() && !url.scheme().isEmpty() && !url.host().isEmpty())
        {
            return QString::fromLocal8Bit("URL 链接");
        }

        QJsonParseError jsonError{};
        const QJsonDocument jsonDoc = QJsonDocument::fromJson(trimmed.toUtf8(), &jsonError);
        if (jsonError.error == QJsonParseError::NoError && !jsonDoc.isNull())
        {
            return QString::fromLocal8Bit("JSON 文本");
        }

        return QString::fromLocal8Bit("普通文本");
    }

    QString NormalizeQrTextForDisplay(const QString& text)
    {
        const QString trimmed = text.trimmed();
        if (trimmed.isEmpty())
        {
            return QString();
        }

        QJsonParseError jsonError{};
        const QJsonDocument jsonDoc = QJsonDocument::fromJson(trimmed.toUtf8(), &jsonError);
        if (jsonError.error == QJsonParseError::NoError && !jsonDoc.isNull())
        {
            return QString::fromUtf8(jsonDoc.toJson(QJsonDocument::Indented));
        }

        return trimmed;
    }

    QString GuessImageSuffix(const QByteArray& data)
    {
        if (data.size() >= 8
            && static_cast<unsigned char>(data[0]) == 0x89
            && data.mid(1, 3) == "PNG")
        {
            return QStringLiteral(".png");
        }

        if (data.size() >= 3
            && static_cast<unsigned char>(data[0]) == 0xFF
            && static_cast<unsigned char>(data[1]) == 0xD8
            && static_cast<unsigned char>(data[2]) == 0xFF)
        {
            return QStringLiteral(".jpg");
        }

        if (data.startsWith("GIF87a") || data.startsWith("GIF89a"))
        {
            return QStringLiteral(".gif");
        }

        if (data.size() >= 2
            && data[0] == 'B'
            && data[1] == 'M')
        {
            return QStringLiteral(".bmp");
        }

        const QString text = QString::fromUtf8(data.constData(), data.size()).trimmed();
        if (text.startsWith(QStringLiteral("<svg"), Qt::CaseInsensitive)
            || text.startsWith(QStringLiteral("<?xml"), Qt::CaseInsensitive))
        {
            return QStringLiteral(".svg");
        }

        return QStringLiteral(".png");
    }

    QString SaveQrCodeData(const QByteArray& qrCode, const QString& prefix, const QString& suffix)
    {
        if (qrCode.isEmpty())
        {
            return QString();
        }

        const QString filePath = QDir::current().filePath(prefix + suffix);
        QFile file(filePath);
        if (!file.open(QIODevice::WriteOnly))
        {
            return QString();
        }

        file.write(qrCode.constData(), qrCode.size());
        file.close();
        return filePath;
    }

    QString SaveQrCodeData(const std::vector<unsigned char>& qrCode, const QString& prefix, const QString& suffix)
    {
        return SaveQrCodeData(GetQrRawBytes(qrCode), prefix, suffix);
    }

    bool TryGenerateQrPixmapFromText(const QString& text, int targetSize, QPixmap& pixmap)
    {
        if (text.trimmed().isEmpty())
        {
            return false;
        }

        const QByteArray utf8Text = text.toUtf8();
        QRcode* qrCode = QRcode_encodeString(utf8Text.constData(), 0, QR_ECLEVEL_H, QR_MODE_8, 1);
        if (qrCode == nullptr || qrCode->width <= 0 || qrCode->data == nullptr)
        {
            return false;
        }

        const int width = qrCode->width;
        const int safeTarget = qMax(targetSize, 240);
        const int scale = qMax(1, safeTarget / width);

        QImage image(width * scale, width * scale, QImage::Format_ARGB32);
        image.fill(Qt::white);

        QPainter painter(&image);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);

        for (int y = 0; y < width; ++y)
        {
            for (int x = 0; x < width; ++x)
            {
                const unsigned char module = qrCode->data[y * width + x];
                if ((module & 0x01) != 0)
                {
                    painter.drawRect(x * scale, y * scale, scale, scale);
                }
            }
        }

        painter.end();
        QRcode_free(qrCode);

        pixmap = QPixmap::fromImage(image);
        return !pixmap.isNull();
    }

    void SetQrPixmap(QLabel* label, const QPixmap& pixmap, int maxSize)
    {
        if (label == nullptr || pixmap.isNull())
        {
            return;
        }

        QSize frameSize = label->maximumSize();
        if (!frameSize.isValid() || frameSize.width() <= 0 || frameSize.height() <= 0)
        {
            frameSize = QSize(maxSize, maxSize);
        }

        frameSize = frameSize.boundedTo(QSize(maxSize, maxSize));
        if (frameSize.width() < 220 || frameSize.height() < 220)
        {
            frameSize = QSize(220, 220);
        }

        const int quietZone = 14;
        const QSize innerSize = QSize(
            qMax(1, frameSize.width() - quietZone * 2),
            qMax(1, frameSize.height() - quietZone * 2));
        const QPixmap scaledQr = pixmap.scaled(innerSize, Qt::KeepAspectRatio, Qt::FastTransformation);

        QPixmap canvas(frameSize);
        canvas.fill(Qt::white);

        QPainter painter(&canvas);
        const int x = (frameSize.width() - scaledQr.width()) / 2;
        const int y = (frameSize.height() - scaledQr.height()) / 2;
        painter.drawPixmap(x, y, scaledQr);
        painter.end();

        label->setPixmap(canvas);
    }
}

DahuaQtWindow::DahuaQtWindow(QWidget* parent)
    : QWidget(parent)
    , m_deviceTable(nullptr)
    , m_adapterCombo(nullptr)
    , m_searchModeCombo(nullptr)
    , m_searchLocalIps(nullptr)
    , m_targetSpec(nullptr)
    , m_selectedIp(nullptr)
    , m_selectedMask(nullptr)
    , m_selectedGateway(nullptr)
    , m_selectedSerial(nullptr)
    , m_selectedModel(nullptr)
    , m_playIp(nullptr)
    , m_port(nullptr)
    , m_user(nullptr)
    , m_password(nullptr)
    , m_channel(nullptr)
    , m_onlineCountLabel(nullptr)
    , m_serialValueLabel(nullptr)
    , m_devicePlaceholderLabel(nullptr)
    , m_leftPanel(nullptr)
    , m_rightPanel(nullptr)
    , m_ptzPanel(nullptr)
    , m_playWidget(nullptr)
    , m_playSurface(nullptr)
    , m_leftPanelLayout(nullptr)
    , m_rightPanelLayout(nullptr)
    , m_bodySplitter(nullptr)
    , m_scanButton(nullptr)
    , m_resetPasswordButton(nullptr)
    , m_playButton(nullptr)
    , m_gridPlayButton(nullptr)
    , m_activateButton(nullptr)
    , m_modifyChannelButton(nullptr)
    , m_modifyIpButton(nullptr)
    , m_restoreFactoryButton(nullptr)
    , m_browserButton(nullptr)
    , m_pushStreamButton(nullptr)
    , m_ptzToggleButton(nullptr)
    , m_ptzUpButton(nullptr)
    , m_ptzDownButton(nullptr)
    , m_ptzLeftButton(nullptr)
    , m_ptzRightButton(nullptr)
    , m_ptzLeftUpButton(nullptr)
    , m_ptzRightUpButton(nullptr)
    , m_ptzLeftDownButton(nullptr)
    , m_ptzRightDownButton(nullptr)
    , m_ptzZoomInButton(nullptr)
    , m_ptzZoomOutButton(nullptr)
    , m_ptzFocusInButton(nullptr)
    , m_ptzFocusOutButton(nullptr)
    , m_ptzIrisInButton(nullptr)
    , m_ptzIrisOutButton(nullptr)
    , m_ptzSpeedCombo(nullptr)
    , m_ptzPresetEdit(nullptr)
    , m_ptzTourEdit(nullptr)
    , m_ptzPresetCallButton(nullptr)
    , m_ptzPresetSetButton(nullptr)
    , m_ptzPresetDeleteButton(nullptr)
    , m_ptzTourStartButton(nullptr)
    , m_ptzTourStopButton(nullptr)
    , m_ptzLampButton(nullptr)
    , m_isPlayWidgetExpanded(false)
    , m_isStartingPlay(false)
    , m_isScanning(false)
    , m_hasPendingScan(false)
    , m_pendingRefreshAdapterCombo(false)
    , m_restoreLeftPanelWidth(780)
    , m_restoreRightPanelWidth(420)
    , m_playSourceWidth(16)
    , m_playSourceHeight(9)
{
    BuildUi();

    setWindowTitle(QString::fromLocal8Bit("大华测试工具 - Qt"));
    resize(1160, 720);

    RestoreSavedState();
    SetupTopLevelActions();
    SetupPtzActions();
    SetupDeviceActions();
    SetupBatchActions();
    SetupSelectionAndSessionActions();
}

void DahuaQtWindow::RestoreSavedState()
{
    m_user->setText(LoadSessionValue(QStringLiteral("lastUser"), QStringLiteral("admin")));
    const QString lastPassword = LoadSessionValue(QStringLiteral("lastPassword"));
    if (!lastPassword.isEmpty())
    {
        AddRecentPassword(m_password, lastPassword);
    }
    else
    {
        const QStringList recentPasswords = LoadRecentPasswords();
        if (!recentPasswords.isEmpty())
        {
            m_password->setCurrentText(recentPasswords.front());
        }
    }

    InitPlayer(reinterpret_cast<HWND>(m_playSurface->winId()));
    UpdatePlaySurfaceGeometry();
    RefreshAdapterCombo();
}

void DahuaQtWindow::PlaySelectedDevice()
{
    if (m_isStartingPlay)
    {
        return;
    }

    const Device* device = GetSelectedDevice(m_deviceTable);
    if (device == nullptr)
    {
        QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
        return;
    }

    const QByteArray ipBytes = ToQString(device->ip).toLocal8Bit();
    const QByteArray userBytes = m_user->text().toLocal8Bit();
    const QByteArray passwordBytes = CurrentPasswordText(m_password).toLocal8Bit();
    const std::string ip(ipBytes.constData(), ipBytes.size());
    const std::string user(userBytes.constData(), userBytes.size());
    const std::string password(passwordBytes.constData(), passwordBytes.size());
    const unsigned short port = static_cast<unsigned short>(m_port->text().toUShort());
    const int channel = m_channel->text().toInt();

    SetPlaySourceAspectRatio(16, 9);

    AddRecentPassword(m_password, CurrentPasswordText(m_password));
    SaveSessionValue(QStringLiteral("lastUser"), m_user->text());
    SaveSessionValue(QStringLiteral("lastPassword"), CurrentPasswordText(m_password));

    m_isStartingPlay = true;
    UpdateActionState();
    QApplication::setOverrideCursor(Qt::WaitCursor);

    LoginAndPlay(ip.c_str(), port == 0 ? 37777 : port, user.c_str(), password.c_str(), channel);

    QApplication::restoreOverrideCursor();
    m_isStartingPlay = false;
    UpdateActionState();
}

void DahuaQtWindow::SetupTopLevelActions()
{
    connect(m_scanButton, &QPushButton::clicked, this, [this]()
    {
        StartAsyncScan(true);
    });

    connect(m_playButton, &QPushButton::clicked, this, [this]()
    {
        const bool visible = m_playButton->text() != QString::fromLocal8Bit("显示");
        SetPasswordVisible(m_password, !visible);
        m_playButton->setText(visible ? QString::fromLocal8Bit("显示") : QString::fromLocal8Bit("隐藏"));
    });

    connect(m_gridPlayButton, &QPushButton::clicked, this, [this]()
    {
        PlaySelectedDevice();
    });

    connect(m_ptzToggleButton, &QPushButton::clicked, this, [this]()
    {
        if (m_ptzPanel == nullptr || m_ptzToggleButton == nullptr || !m_isPlayWidgetExpanded)
        {
            return;
        }

        const bool visible = !m_ptzPanel->isVisible();
        m_ptzPanel->setVisible(visible);
        m_ptzToggleButton->setText(visible ? QString::fromLocal8Bit("收起") : QString::fromLocal8Bit("云台"));
        UpdatePtzToggleGeometry();
    });

    connect(m_deviceTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int column)
    {
        Q_UNUSED(column);

        if (row < 0)
        {
            return;
        }

        m_deviceTable->setCurrentCell(row, 0);
        m_deviceTable->selectRow(row);

        if (!m_user->text().trimmed().isEmpty() && !CurrentPasswordText(m_password).trimmed().isEmpty())
        {
            PlaySelectedDevice();
        }
    });
}

void DahuaQtWindow::SetupPtzActions()
{
    const auto currentPtzChannel = [this]()
    {
        bool ok = false;
        const int channel = m_channel->text().trimmed().toInt(&ok);
        return ok && channel >= 0 ? channel : 0;
    };

    const auto currentPtzSpeed = [this]()
    {
        bool ok = false;
        const int speed = m_ptzSpeedCombo != nullptr ? m_ptzSpeedCombo->currentText().toInt(&ok) : 4;
        return ok ? qBound(1, speed, 8) : 4;
    };

    const auto currentPresetNo = [this]()
    {
        bool ok = false;
        const int preset = m_ptzPresetEdit != nullptr ? m_ptzPresetEdit->text().trimmed().toInt(&ok) : 0;
        return ok && preset > 0 ? preset : -1;
    };

    const auto currentTourNo = [this]()
    {
        bool ok = false;
        const int tour = m_ptzTourEdit != nullptr ? m_ptzTourEdit->text().trimmed().toInt(&ok) : 0;
        return ok && tour > 0 ? tour : -1;
    };

    const auto bindPtzButton = [this, currentPtzChannel, currentPtzSpeed](QPushButton* button, unsigned int command)
    {
        if (button == nullptr)
        {
            return;
        }

        connect(button, &QPushButton::pressed, this, [this, currentPtzChannel, currentPtzSpeed, command]()
        {
            std::string errorMessage;
            if (!ControlCurrentPtz(currentPtzChannel(), command, currentPtzSpeed(), false, errorMessage))
            {
                QMessageBox::warning(this, QString::fromLocal8Bit("提示"), ToQString(errorMessage));
            }
        });

        connect(button, &QPushButton::released, this, [currentPtzChannel, currentPtzSpeed, command]()
        {
            std::string errorMessage;
            ControlCurrentPtz(currentPtzChannel(), command, currentPtzSpeed(), true, errorMessage);
        });
    };

    bindPtzButton(m_ptzUpButton, DH_PTZ_UP_CONTROL);
    bindPtzButton(m_ptzDownButton, DH_PTZ_DOWN_CONTROL);
    bindPtzButton(m_ptzLeftButton, DH_PTZ_LEFT_CONTROL);
    bindPtzButton(m_ptzRightButton, DH_PTZ_RIGHT_CONTROL);
    bindPtzButton(m_ptzZoomInButton, DH_PTZ_ZOOM_ADD_CONTROL);
    bindPtzButton(m_ptzZoomOutButton, DH_PTZ_ZOOM_DEC_CONTROL);

    const auto bindPtzButtonEx = [this, currentPtzChannel, currentPtzSpeed](QPushButton* button, unsigned int command)
    {
        if (button == nullptr)
        {
            return;
        }

        connect(button, &QPushButton::pressed, this, [this, currentPtzChannel, currentPtzSpeed, command]()
        {
            std::string errorMessage;
            const int speed = currentPtzSpeed();
            if (!ControlCurrentPtzEx(currentPtzChannel(), command, speed, speed, 0, false, errorMessage))
            {
                QMessageBox::warning(this, QString::fromLocal8Bit("提示"), ToQString(errorMessage));
            }
        });

        connect(button, &QPushButton::released, this, [currentPtzChannel, currentPtzSpeed, command]()
        {
            std::string errorMessage;
            const int speed = currentPtzSpeed();
            ControlCurrentPtzEx(currentPtzChannel(), command, speed, speed, 0, true, errorMessage);
        });
    };

    bindPtzButtonEx(m_ptzLeftUpButton, DH_EXTPTZ_LEFTTOP);
    bindPtzButtonEx(m_ptzRightUpButton, DH_EXTPTZ_RIGHTTOP);
    bindPtzButtonEx(m_ptzLeftDownButton, DH_EXTPTZ_LEFTDOWN);
    bindPtzButtonEx(m_ptzRightDownButton, DH_EXTPTZ_RIGHTDOWN);
    bindPtzButton(m_ptzFocusInButton, DH_PTZ_FOCUS_ADD_CONTROL);
    bindPtzButton(m_ptzFocusOutButton, DH_PTZ_FOCUS_DEC_CONTROL);
    bindPtzButton(m_ptzIrisInButton, DH_PTZ_APERTURE_ADD_CONTROL);
    bindPtzButton(m_ptzIrisOutButton, DH_PTZ_APERTURE_DEC_CONTROL);

    const auto executePtzAction = [this, currentPtzChannel](unsigned int command, int param1, int param2, int param3, bool stop = false)
    {
        std::string errorMessage;
        if (!ControlCurrentPtzEx(currentPtzChannel(), command, param1, param2, param3, stop, errorMessage))
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), ToQString(errorMessage));
            return false;
        }

        return true;
    };

    connect(m_ptzPresetCallButton, &QPushButton::clicked, this, [this, currentPresetNo, executePtzAction]()
    {
        const int preset = currentPresetNo();
        if (preset <= 0)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入有效预置点编号。"));
            return;
        }

        executePtzAction(DH_PTZ_POINT_MOVE_CONTROL, 0, preset, 0);
    });

    connect(m_ptzPresetSetButton, &QPushButton::clicked, this, [this, currentPresetNo, executePtzAction]()
    {
        const int preset = currentPresetNo();
        if (preset <= 0)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入有效预置点编号。"));
            return;
        }

        executePtzAction(DH_PTZ_POINT_SET_CONTROL, 0, preset, 0);
    });

    connect(m_ptzPresetDeleteButton, &QPushButton::clicked, this, [this, currentPresetNo, executePtzAction]()
    {
        const int preset = currentPresetNo();
        if (preset <= 0)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入有效预置点编号。"));
            return;
        }

        executePtzAction(DH_PTZ_POINT_DEL_CONTROL, 0, preset, 0);
    });

    connect(m_ptzTourStartButton, &QPushButton::clicked, this, [this, currentTourNo, executePtzAction]()
    {
        const int tour = currentTourNo();
        if (tour <= 0)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入有效巡航线路编号。"));
            return;
        }

        executePtzAction(DH_PTZ_POINT_LOOP_CONTROL, tour, 0, 0);
    });

    connect(m_ptzTourStopButton, &QPushButton::clicked, this, [this, currentTourNo, executePtzAction]()
    {
        const int tour = currentTourNo();
        if (tour <= 0)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入有效巡航线路编号。"));
            return;
        }

        executePtzAction(DH_PTZ_POINT_LOOP_CONTROL, tour, 0, 0, true);
    });

    connect(m_ptzLampButton, &QPushButton::clicked, this, [this, executePtzAction](bool checked)
    {
        if (!executePtzAction(DH_PTZ_LAMP_CONTROL, checked ? 1 : 0, 0, 0))
        {
            const bool blocked = m_ptzLampButton->blockSignals(true);
            m_ptzLampButton->setChecked(!checked);
            m_ptzLampButton->blockSignals(blocked);
        }
    });
}

void DahuaQtWindow::SetupDeviceActions()
{
    const auto showNotImplemented = [this](const QString& title)
    {
        QMessageBox::information(this, QString::fromLocal8Bit("提示"), title + QString::fromLocal8Bit(" 功能暂未实现。"));
    };

    connect(m_resetPasswordButton, &QPushButton::clicked, this, [this]()
    {
        const Device* device = GetSelectedDevice(m_deviceTable);
        if (device == nullptr)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        const QByteArray userBytes = m_user->text().toLocal8Bit();
        std::string user(userBytes.constData(), userBytes.size());
        if (!device->userName.empty())
        {
            user = device->userName;
        }

        ResetPasswordDescription description;
        std::string errorMessage;
        if (!GetResetPasswordDescription(device->ip.c_str(), device->searchLocalIp.c_str(), user.c_str(), device->mac.c_str(), device->initStatus, device->pwdResetWay, device->pwdFindVersion, device->abroadInfo, description, errorMessage))
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), ToQString(errorMessage));
            return;
        }

        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("重置密码"));
        dialog.resize(680, 385);
        dialog.setStyleSheet(QStringLiteral(
            "QDialog { background-color: white; }"
            "QLabel { color: #111111; background-color: transparent; }"
            "QLineEdit, QPlainTextEdit {"
            " background-color: white;"
            " color: #222222;"
            " border: 1px solid #c9d2dc;"
            " border-radius: 3px;"
            " padding: 6px 8px;"
            " min-height: 28px;"
            "}"
            "QPushButton {"
            " min-width: 96px;"
            " min-height: 34px;"
            " background-color: #d8dde3;"
            " color: #222222;"
            " border: 1px solid #c0c7d1;"
            " border-radius: 3px;"
            "}"
            "QPushButton:hover { background-color: #e2e7ec; }"
            "QPushButton:disabled { background-color: #d8d8d8; color: #888888; }"
            "QFrame#ResetContentFrame {"
            " background-color: white;"
            " border: none;"
            "}"
            "QLabel#SectionTitle {"
            " color: #111111;"
            " background-color: transparent;"
            " font-size: 11pt;"
            " font-weight: 600;"
            "}"
            "QPushButton#PrimaryButton {"
            " background-color: #cfd3d8;"
            " min-width: 120px;"
            " min-height: 38px;"
            "}"
            "QPushButton#HeaderCloseButton {"
            " min-width: 34px;"
            " max-width: 34px;"
            " min-height: 34px;"
            " max-height: 34px;"
            " background-color: transparent;"
            " color: white;"
            " border: none;"
            " font-size: 16pt;"
            " font-weight: 700;"
            "}"
            "QPushButton#HeaderCloseButton:hover { background-color: rgba(255,255,255,0.15); }"
            "QCheckBox { background-color: white; color: #111111; spacing: 8px; }"
            "QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #b8c4d2; background-color: white; }"
            "QCheckBox::indicator:checked { background-color: #1697f6; border-color: #1697f6; }"));

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QWidget* headerWidget = new QWidget(&dialog);
        headerWidget->setStyleSheet(QStringLiteral("background-color: #1697f6;"));
        headerWidget->setMinimumHeight(46);
        QHBoxLayout* headerLayout = new QHBoxLayout(headerWidget);
        headerLayout->setContentsMargins(14, 0, 6, 0);
        QLabel* titleBar = new QLabel(QString::fromLocal8Bit("重置密码"), headerWidget);
        titleBar->setStyleSheet(QStringLiteral("color: white; font-size: 16pt; font-weight: 600;"));
        QPushButton* closeHeaderButton = new QPushButton(QStringLiteral("×"), headerWidget);
        closeHeaderButton->setObjectName(QStringLiteral("HeaderCloseButton"));
        headerLayout->addWidget(titleBar);
        headerLayout->addStretch();
        headerLayout->addWidget(closeHeaderButton);
        outerLayout->addWidget(headerWidget);

        QFrame* contentWidget = new QFrame(&dialog);
        contentWidget->setObjectName(QStringLiteral("ResetContentFrame"));
        QHBoxLayout* dialogLayout = new QHBoxLayout(contentWidget);
        dialogLayout->setContentsMargins(12, 12, 12, 12);
        dialogLayout->setSpacing(12);

        QVBoxLayout* leftLayout = new QVBoxLayout();
        leftLayout->setSpacing(6);
        QLabel* qrSectionTitle = new QLabel(QString::fromLocal8Bit("扫码获取安全码"), &dialog);
        qrSectionTitle->setObjectName(QStringLiteral("SectionTitle"));
        QLabel* qrLabel = new QLabel(&dialog);
        qrLabel->setAlignment(Qt::AlignCenter);
        qrLabel->setMinimumSize(230, 230);
        qrLabel->setMaximumSize(230, 230);
        qrLabel->setStyleSheet(QStringLiteral("QLabel { background-color: white; color: black; border: 1px solid #d5dbe3; }"));
        qrLabel->setScaledContents(false);

        const QByteArray rawQrBytes = GetQrRawBytes(description.qrCode);
        const QByteArray qrTextBytes = GetQrTextBytes(description.qrCode);
        const QByteArray decodedQrBytes = TryDecodeBase64Payload(qrTextBytes);
        QString qrText = TryExtractPrintableText(qrTextBytes);
        if (qrText.isEmpty())
        {
            qrText = TryExtractPrintableText(decodedQrBytes);
        }
        const QString qrTextType = DetectQrTextType(qrText);
        const QString displayQrText = NormalizeQrTextForDisplay(qrText);

        QString qrBinaryFile;
        QString qrTextFile;
        QString qrImageFile;
        QString qrDataFormat;
        QUrl qrTextUrl;
        if (!qrText.isEmpty())
        {
            const QUrl candidateUrl(qrText.trimmed());
            if (candidateUrl.isValid() && !candidateUrl.scheme().isEmpty() && !candidateUrl.host().isEmpty())
            {
                qrTextUrl = candidateUrl;
            }
        }

        if (!description.qrCode.empty())
        {
            QPixmap pixmap;
            if (TryLoadQrPixmap(rawQrBytes, pixmap))
            {
                qrDataFormat = QString::fromLocal8Bit("原始图片数据");
                qrImageFile = QDir::current().filePath(QStringLiteral("reset_pwd_qrcode") + GuessImageSuffix(rawQrBytes));
                pixmap.save(qrImageFile);
                SetQrPixmap(qrLabel, pixmap, 320);
            }
            else if (TryLoadQrPixmap(decodedQrBytes, pixmap))
            {
                qrDataFormat = QString::fromLocal8Bit("Base64图片数据");
                qrImageFile = QDir::current().filePath(QStringLiteral("reset_pwd_qrcode") + GuessImageSuffix(decodedQrBytes));
                pixmap.save(qrImageFile);
                SetQrPixmap(qrLabel, pixmap, 320);
            }
            else if (TryLoadSvgFilePixmap(rawQrBytes, QDir::current().filePath(QStringLiteral("reset_pwd_qrcode.svg")), pixmap))
            {
                qrDataFormat = QString::fromLocal8Bit("SVG 图片数据");
                qrImageFile = QDir::current().filePath(QStringLiteral("reset_pwd_qrcode.svg"));
                SetQrPixmap(qrLabel, pixmap, 320);
            }
            else if (TryLoadSvgFilePixmap(decodedQrBytes, QDir::current().filePath(QStringLiteral("reset_pwd_qrcode.svg")), pixmap))
            {
                qrDataFormat = QString::fromLocal8Bit("Base64 SVG 图片数据");
                qrImageFile = QDir::current().filePath(QStringLiteral("reset_pwd_qrcode.svg"));
                SetQrPixmap(qrLabel, pixmap, 320);
            }
            else
            {
                if (!qrText.isEmpty() && TryGenerateQrPixmapFromText(qrText, 320, pixmap))
                {
                    qrDataFormat = QString::fromLocal8Bit("本地 qrencode 生成");
                    qrImageFile = QDir::current().filePath(QStringLiteral("reset_pwd_qrcode_generated.png"));
                    pixmap.save(qrImageFile);
                    if (!pixmap.isNull())
                    {
                        SetQrPixmap(qrLabel, pixmap, 320);
                    }
                }

                if (qrLabel->pixmap().isNull())
                {
                    qrBinaryFile = SaveQrCodeData(rawQrBytes, QStringLiteral("reset_pwd_qrcode"), QStringLiteral(".bin"));
                    if (!qrText.isEmpty())
                    {
                        const QByteArray qrTextUtf8 = qrText.toUtf8();
                        qrTextFile = SaveQrCodeData(qrTextUtf8, QStringLiteral("reset_pwd_qrcode"), QStringLiteral(".txt"));
                    }
                    if (!decodedQrBytes.isEmpty())
                    {
                        const QString decodedFile = SaveQrCodeData(decodedQrBytes, QStringLiteral("reset_pwd_qrcode_decoded"), QStringLiteral(".bin"));
                        if (!decodedFile.isEmpty())
                        {
                            qrDataFormat = QString::fromLocal8Bit("Base64解码后的二进制数据");
                            if (qrBinaryFile.isEmpty())
                            {
                                qrBinaryFile = decodedFile;
                            }
                        }
                    }

                    qrLabel->setText(QString::fromLocal8Bit("二维码数据已获取。\n当前格式无法直接渲染为图片。"));
                    qrLabel->setWordWrap(true);
                }
            }
        }
        else
        {
            qrLabel->setText(QString::fromLocal8Bit("设备未返回二维码。"));
        }

        QLabel* contactInfoLabel = new QLabel(&dialog);
        QStringList contactInfo;
        if (!description.cellPhone.empty())
        {
            contactInfo.append(QString::fromLocal8Bit("手机号: ") + ToQString(description.cellPhone));
        }
        if (!description.mailAddress.empty())
        {
            contactInfo.append(QString::fromLocal8Bit("邮箱: ") + ToQString(description.mailAddress));
        }
        if (contactInfo.isEmpty())
        {
            contactInfo.append(QString::fromLocal8Bit("没有预留联系方式或者获取失败"));
        }
        contactInfoLabel->setText(contactInfo.join(QStringLiteral("\n")));
        contactInfoLabel->setWordWrap(true);
        contactInfoLabel->setStyleSheet(QStringLiteral("QLabel { color: #111111; background-color: transparent; padding: 2px 0; }"));

        QPlainTextEdit* qrInfoEdit = new QPlainTextEdit(&dialog);
        qrInfoEdit->setReadOnly(true);
        qrInfoEdit->setMinimumHeight(64);
        qrInfoEdit->setVisible(false);
        QStringList qrInfoLines;
        if (!qrTextType.isEmpty())
        {
            qrInfoLines << QString::fromLocal8Bit("二维码文本类型:") << qrTextType;
        }
        if (!displayQrText.isEmpty())
        {
            qrInfoLines << QString::fromLocal8Bit("二维码文本:") << displayQrText;
        }
        if (!qrDataFormat.isEmpty())
        {
            qrInfoLines << QString::fromLocal8Bit("二维码数据格式:") << qrDataFormat;
        }
        if (!qrImageFile.isEmpty())
        {
            qrInfoLines << QString::fromLocal8Bit("二维码图片已保存:") << qrImageFile;
        }
        if (!qrBinaryFile.isEmpty())
        {
            qrInfoLines << QString::fromLocal8Bit("原始二维码数据已保存:") << qrBinaryFile;
        }
        if (!qrTextFile.isEmpty())
        {
            qrInfoLines << QString::fromLocal8Bit("二维码文本已保存:") << qrTextFile;
        }
        if (qrInfoLines.isEmpty())
        {
            qrInfoLines << QString::fromLocal8Bit("请使用手机扫码，或根据预留联系方式获取安全码。");
        }
        qrInfoEdit->setPlainText(qrInfoLines.join(QStringLiteral("\n")));

        QHBoxLayout* qrActionLayout = new QHBoxLayout();
        qrActionLayout->setSpacing(6);
        QToolButton* moreButton = new QToolButton(&dialog);
        moreButton->setText(QString::fromLocal8Bit("更多"));
        moreButton->setPopupMode(QToolButton::InstantPopup);
        QMenu* moreMenu = new QMenu(moreButton);
        moreMenu->setStyleSheet(SecondaryMenuStyleSheet());
        QAction* detailAction = moreMenu->addAction(QString::fromLocal8Bit("详细信息"));
        QAction* copyQrTextAction = moreMenu->addAction(QString::fromLocal8Bit("复制文本"));
        QAction* openEmbeddedBrowserAction = moreMenu->addAction(QString::fromLocal8Bit("内置浏览器"));
        QAction* openQrImageAction = moreMenu->addAction(QString::fromLocal8Bit("打开图片"));
        QAction* openQrDataAction = moreMenu->addAction(QString::fromLocal8Bit("打开数据"));
        moreButton->setMenu(moreMenu);
        copyQrTextAction->setEnabled(!displayQrText.isEmpty());
        openEmbeddedBrowserAction->setEnabled(qrTextUrl.isValid());
        openQrImageAction->setEnabled(!qrImageFile.isEmpty());
        openQrDataAction->setEnabled(!qrBinaryFile.isEmpty() || !qrTextFile.isEmpty());
        detailAction->setEnabled(!qrInfoLines.isEmpty());
        qrActionLayout->addWidget(moreButton);
        qrActionLayout->addStretch();

        connect(closeHeaderButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(detailAction, &QAction::triggered, &dialog, [qrInfoEdit, detailAction]()
        {
            const bool visible = !qrInfoEdit->isVisible();
            qrInfoEdit->setVisible(visible);
            detailAction->setText(visible ? QString::fromLocal8Bit("收起详情") : QString::fromLocal8Bit("详细信息"));
        });
        connect(copyQrTextAction, &QAction::triggered, &dialog, [displayQrText]()
        {
            QApplication::clipboard()->setText(displayQrText);
        });
        connect(openEmbeddedBrowserAction, &QAction::triggered, &dialog, [&dialog, qrTextUrl]()
        {
            QDialog browserDialog(&dialog);
            ConfigureSecondaryDialogWindow(browserDialog);
            browserDialog.setWindowTitle(QString::fromLocal8Bit("二维码内置浏览器"));
            browserDialog.resize(900, 700);

            QVBoxLayout* browserLayout = new QVBoxLayout(&browserDialog);
            browserLayout->setContentsMargins(12, 12, 12, 12);
            browserLayout->setSpacing(10);

            QLabel* addressLabel = new QLabel(qrTextUrl.toString(), &browserDialog);
            addressLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

            QTextBrowser* browserView = new QTextBrowser(&browserDialog);
            browserView->setOpenExternalLinks(true);
            browserView->setSource(qrTextUrl);

            QHBoxLayout* browserButtonLayout = new QHBoxLayout();
            QPushButton* refreshButton = new QPushButton(QString::fromLocal8Bit("刷新"), &browserDialog);
            QPushButton* externalButton = new QPushButton(QString::fromLocal8Bit("系统浏览器打开"), &browserDialog);
            QPushButton* closeButton = new QPushButton(QString::fromLocal8Bit("关闭"), &browserDialog);
            browserButtonLayout->addWidget(refreshButton);
            browserButtonLayout->addWidget(externalButton);
            browserButtonLayout->addStretch();
            browserButtonLayout->addWidget(closeButton);

            QObject::connect(refreshButton, &QPushButton::clicked, &browserDialog, [browserView, qrTextUrl]()
            {
                browserView->setSource(qrTextUrl);
            });
            QObject::connect(externalButton, &QPushButton::clicked, &browserDialog, [qrTextUrl]()
            {
                QDesktopServices::openUrl(qrTextUrl);
            });
            QObject::connect(closeButton, &QPushButton::clicked, &browserDialog, &QDialog::accept);

            browserLayout->addWidget(addressLabel);
            browserLayout->addWidget(browserView, 1);
            browserLayout->addLayout(browserButtonLayout);
            browserDialog.exec();
        });
        connect(openQrImageAction, &QAction::triggered, &dialog, [qrImageFile]()
        {
            QDesktopServices::openUrl(QUrl::fromLocalFile(qrImageFile));
        });
        connect(openQrDataAction, &QAction::triggered, &dialog, [qrBinaryFile, qrTextFile]()
        {
            if (!qrTextFile.isEmpty())
            {
                QDesktopServices::openUrl(QUrl::fromLocalFile(qrTextFile));
                return;
            }

            if (!qrBinaryFile.isEmpty())
            {
                QDesktopServices::openUrl(QUrl::fromLocalFile(qrBinaryFile));
            }
        });

        leftLayout->addWidget(qrSectionTitle);
        leftLayout->addWidget(qrLabel, 1);
        leftLayout->addWidget(contactInfoLabel);
        leftLayout->addLayout(qrActionLayout);
        leftLayout->addWidget(qrInfoEdit);

        QVBoxLayout* rightLayout = new QVBoxLayout();
        rightLayout->setSpacing(8);
        rightLayout->setContentsMargins(6, 0, 0, 0);
        rightLayout->setSizeConstraint(QLayout::SetMinimumSize);
        QLabel* formSectionTitle = new QLabel(QString::fromLocal8Bit("输入重置信息"), &dialog);
        formSectionTitle->setObjectName(QStringLiteral("SectionTitle"));
        QFormLayout* formLayout = new QFormLayout();
        formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        formLayout->setHorizontalSpacing(8);
        formLayout->setVerticalSpacing(8);
        QLineEdit* securityEdit = new QLineEdit(&dialog);
        QLineEdit* newPasswordEdit = new QLineEdit(&dialog);
        QLineEdit* confirmPasswordEdit = new QLineEdit(&dialog);
        QLineEdit* contactEdit = new QLineEdit(&dialog);
        newPasswordEdit->setEchoMode(QLineEdit::Password);
        confirmPasswordEdit->setEchoMode(QLineEdit::Password);
        securityEdit->setPlaceholderText(QString::fromLocal8Bit("请输入安全码"));
        newPasswordEdit->setPlaceholderText(QString::fromLocal8Bit("请输入新密码"));
        confirmPasswordEdit->setPlaceholderText(QString::fromLocal8Bit("请再次输入新密码"));
        contactEdit->setPlaceholderText(QString::fromLocal8Bit("请输入手机号或邮箱（可选）"));
        securityEdit->setMinimumHeight(32);
        newPasswordEdit->setMinimumHeight(32);
        confirmPasswordEdit->setMinimumHeight(32);
        contactEdit->setMinimumHeight(32);
        securityEdit->setMinimumWidth(185);
        newPasswordEdit->setMinimumWidth(185);
        confirmPasswordEdit->setMinimumWidth(185);
        contactEdit->setMinimumWidth(185);
        if (!description.cellPhone.empty())
        {
            contactEdit->setText(ToQString(description.cellPhone));
        }
        else if (!description.mailAddress.empty())
        {
            contactEdit->setText(ToQString(description.mailAddress));
        }

        const bool supportPhoneReset = (device->pwdResetWay & 0x01) != 0;
        const bool allowSetReservedPhone = device->pwdFindVersion >= 2 && supportPhoneReset;
        contactEdit->setPlaceholderText(allowSetReservedPhone
            ? QString::fromLocal8Bit("接收本次安全码的手机号")
            : QString::fromLocal8Bit("接收本次安全码的手机号/邮箱，可留空"));
        QCheckBox* setReservedPhoneCheck = nullptr;

        formLayout->addRow(QString::fromLocal8Bit("安全码"), securityEdit);
        formLayout->addRow(QString::fromLocal8Bit("新密码"), newPasswordEdit);
        formLayout->addRow(QString::fromLocal8Bit("确认密码"), confirmPasswordEdit);
        formLayout->addRow(allowSetReservedPhone ? QString::fromLocal8Bit("手机号") : QString::fromLocal8Bit("手机号/邮箱"), contactEdit);
        if (allowSetReservedPhone)
        {
            setReservedPhoneCheck = new QCheckBox(QString::fromLocal8Bit("设置为预留手机号"), &dialog);
            formLayout->addRow(QString(), setReservedPhoneCheck);
        }

        QLabel* tipLabel = new QLabel(allowSetReservedPhone
            ? QString::fromLocal8Bit("请使用微信扫码获取安全码，然后填写安全码、手机号和新密码完成重置。勾选后会将本次手机号设为预留手机号。")
            : QString::fromLocal8Bit("请使用手机扫码获取安全码，然后填写新密码完成重置。手机号/邮箱可留空。"), &dialog);
        tipLabel->setWordWrap(true);
        tipLabel->setStyleSheet(QStringLiteral("QLabel { color: #111111; background-color: transparent; border: none; padding: 8px 0; }"));

        QDialogButtonBox* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        buttonBox->button(QDialogButtonBox::Ok)->setText(QString::fromLocal8Bit("确定"));
        buttonBox->button(QDialogButtonBox::Cancel)->setText(QString::fromLocal8Bit("取消"));
        buttonBox->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("PrimaryButton"));
        buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);

        rightLayout->addWidget(formSectionTitle);
        rightLayout->addLayout(formLayout);
        rightLayout->addWidget(tipLabel);
        rightLayout->addStretch();
        rightLayout->addWidget(buttonBox);

        dialogLayout->addLayout(leftLayout, 10);
        dialogLayout->addLayout(rightLayout, 10);
        outerLayout->addWidget(contentWidget, 1);

        const auto updateSubmitState = [=]()
        {
            const bool canSubmit = !securityEdit->text().trimmed().isEmpty()
                && !newPasswordEdit->text().isEmpty()
                && !confirmPasswordEdit->text().isEmpty()
                && newPasswordEdit->text() == confirmPasswordEdit->text();
            buttonBox->button(QDialogButtonBox::Ok)->setEnabled(canSubmit);
        };
        connect(securityEdit, &QLineEdit::textChanged, &dialog, updateSubmitState);
        connect(newPasswordEdit, &QLineEdit::textChanged, &dialog, updateSubmitState);
        connect(confirmPasswordEdit, &QLineEdit::textChanged, &dialog, updateSubmitState);
        connect(contactEdit, &QLineEdit::textChanged, &dialog, updateSubmitState);
        updateSubmitState();

        connect(buttonBox, &QDialogButtonBox::accepted, &dialog, [&]()
        {
            if (securityEdit->text().trimmed().isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入安全码。"));
                return;
            }

            if (newPasswordEdit->text().isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入新密码。"));
                return;
            }

            if (newPasswordEdit->text() != confirmPasswordEdit->text())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("两次输入的新密码不一致。"));
                return;
            }

            if (allowSetReservedPhone && contactEdit->text().trimmed().isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入接收本次安全码的手机号。"));
                return;
            }

            const QByteArray newPasswordBytes = newPasswordEdit->text().toLocal8Bit();
            const QByteArray securityBytes = securityEdit->text().trimmed().toLocal8Bit();
            const QByteArray contactBytes = contactEdit->text().trimmed().toLocal8Bit();
            std::string resetError;
            if (!ResetDevicePasswordBySecurityCode(
                device->ip.c_str(),
                device->searchLocalIp.c_str(),
                user.c_str(),
                device->mac.c_str(),
                device->initStatus,
                device->pwdResetWay,
                device->pwdFindVersion,
                newPasswordBytes.constData(),
                securityBytes.constData(),
                contactBytes.constData(),
                setReservedPhoneCheck != nullptr && setReservedPhoneCheck->isChecked(),
                resetError))
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), ToQString(resetError));
                return;
            }

            AddRecentPassword(m_password, newPasswordEdit->text());
            dialog.accept();
        });
        connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

        if (dialog.exec() == QDialog::Accepted)
        {
            QMessageBox::information(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("密码重置成功。"));
        }
    });

    connect(m_activateButton, &QPushButton::clicked, this, [this]()
    {
        const Device* device = GetSelectedDevice(m_deviceTable);
        if (device == nullptr)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("激活设备"));
        dialog.resize(500, 280);
        dialog.setStyleSheet(SecondaryDialogStyleSheet());

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QPushButton* closeButton = nullptr;
        QWidget* headerWidget = CreateSecondaryDialogHeader(dialog, QString::fromLocal8Bit("激活设备"), closeButton);
        outerLayout->addWidget(headerWidget);

        QWidget* contentWidget = new QWidget(&dialog);
        QVBoxLayout* contentLayout = new QVBoxLayout(contentWidget);
        contentLayout->setContentsMargins(16, 14, 16, 0);
        contentLayout->setSpacing(10);

        QFormLayout* formLayout = new QFormLayout();
        formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        formLayout->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        formLayout->setHorizontalSpacing(8);
        formLayout->setVerticalSpacing(10);

        QLineEdit* userEdit = new QLineEdit(device->userName.empty() ? m_user->text() : ToQString(device->userName), &dialog);
        QLineEdit* passwordEdit = new QLineEdit(&dialog);
        passwordEdit->setEchoMode(QLineEdit::Password);
        formLayout->addRow(QString::fromLocal8Bit("用户名："), userEdit);
        formLayout->addRow(QString::fromLocal8Bit("密码："), passwordEdit);

        QLabel* tipLabel = new QLabel(QString::fromLocal8Bit("激活后将创建新账号。"), contentWidget);
        tipLabel->setWordWrap(true);
        tipLabel->setStyleSheet(QStringLiteral("QLabel { color: #5f6b78; background-color: transparent; border: none; padding: 10px 0; }"));

        contentLayout->addLayout(formLayout);
        contentLayout->addWidget(tipLabel);
        contentLayout->addStretch();
        outerLayout->addWidget(contentWidget, 1);

        QPushButton* cancelButton = nullptr;
        QPushButton* okButton = nullptr;
        QWidget* bottomWidget = CreateSecondaryDialogFooter(dialog, QString::fromLocal8Bit("激活"), cancelButton, okButton);
        outerLayout->addWidget(bottomWidget);

        connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(okButton, &QPushButton::clicked, &dialog, [&]()
        {
            const QString userText = userEdit->text().trimmed();
            const QString passwordText = passwordEdit->text();
            if (userText.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入用户名。"));
                return;
            }
            if (passwordText.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入密码。"));
                return;
            }

            const QByteArray userBytes = userText.toLocal8Bit();
            const QByteArray passwordBytes = passwordText.toLocal8Bit();

            okButton->setEnabled(false);
            cancelButton->setEnabled(false);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            QApplication::processEvents();

            std::string errorMessage;
            const bool success = ActivateDevice(*device, userBytes.constData(), passwordBytes.constData(), errorMessage);

            QApplication::restoreOverrideCursor();
            okButton->setEnabled(true);
            cancelButton->setEnabled(true);

            if (!success)
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), ToQString(errorMessage));
                return;
            }

            dialog.accept();
        });

        if (dialog.exec() == QDialog::Accepted)
        {
            StartAsyncScan(true);
            QMessageBox::information(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("设备激活成功。"));
        }
    });
    connect(m_modifyChannelButton, &QPushButton::clicked, this, [this]()
    {
        const Device* device = GetSelectedDevice(m_deviceTable);
        if (device == nullptr)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        const QByteArray userBytes = m_user->text().toLocal8Bit();
        const QByteArray passwordBytes = CurrentPasswordText(m_password).toLocal8Bit();
        const unsigned short port = static_cast<unsigned short>(m_port->text().toUShort());
        bool currentChannelOk = false;
        int currentChannel = m_channel->text().trimmed().toInt(&currentChannelOk);
        if (!currentChannelOk || currentChannel < 0)
        {
            currentChannel = 0;
        }

        std::string currentChannelName;
        std::string queryError;
        if (!QueryDeviceChannelName(device->ip.c_str(), port, userBytes.constData(), passwordBytes.constData(), currentChannel, currentChannelName, queryError))
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), ToQString(queryError));
            return;
        }

        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("修改通道名称"));
        dialog.resize(460, 250);
        dialog.setStyleSheet(SecondaryDialogStyleSheet());

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QPushButton* closeButton = nullptr;
        QWidget* headerWidget = CreateSecondaryDialogHeader(dialog, QString::fromLocal8Bit("修改通道名称"), closeButton);
        outerLayout->addWidget(headerWidget);

        QWidget* contentWidget = new QWidget(&dialog);
        QVBoxLayout* contentLayout = new QVBoxLayout(contentWidget);
        contentLayout->setContentsMargins(16, 14, 16, 0);
        contentLayout->setSpacing(10);

        QFormLayout* formLayout = new QFormLayout();
        formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        formLayout->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        formLayout->setHorizontalSpacing(8);
        formLayout->setVerticalSpacing(10);

        QLineEdit* channelNameEdit = new QLineEdit(ToQString(currentChannelName), &dialog);
        formLayout->addRow(QString::fromLocal8Bit("新通道名："), channelNameEdit);

        QLabel* tipLabel = new QLabel(QString::fromLocal8Bit("将直接修改当前通道名称。"), contentWidget);
        tipLabel->setWordWrap(true);
        tipLabel->setStyleSheet(QStringLiteral("QLabel { color: #5f6b78; background-color: transparent; border: none; padding: 10px 0; }"));
        contentLayout->addLayout(formLayout);
        contentLayout->addWidget(tipLabel);
        contentLayout->addStretch();
        outerLayout->addWidget(contentWidget, 1);

        QPushButton* cancelButton = nullptr;
        QPushButton* okButton = nullptr;
        QWidget* bottomWidget = CreateSecondaryDialogFooter(dialog, QString::fromLocal8Bit("保存"), cancelButton, okButton);
        outerLayout->addWidget(bottomWidget);

        connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(okButton, &QPushButton::clicked, &dialog, [&]()
        {
            const QString channelName = channelNameEdit->text().trimmed();
            if (channelName.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入通道名称。"));
                return;
            }

            const QByteArray channelNameBytes = channelName.toLocal8Bit();
            okButton->setEnabled(false);
            cancelButton->setEnabled(false);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            QApplication::processEvents();

            std::string errorMessage;
            const bool success = UpdateDeviceChannelName(device->ip.c_str(), port, userBytes.constData(), passwordBytes.constData(), currentChannel, channelNameBytes.constData(), errorMessage);

            QApplication::restoreOverrideCursor();
            okButton->setEnabled(true);
            cancelButton->setEnabled(true);

            if (!success)
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), ToQString(errorMessage));
                return;
            }

            m_channel->setText(QString::number(currentChannel));
            dialog.accept();
        });

        if (dialog.exec() == QDialog::Accepted)
        {
            QMessageBox::information(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("通道名称修改成功。"));
        }
    });
    connect(m_modifyIpButton, &QPushButton::clicked, this, [this]()
    {
        const Device* device = GetSelectedDevice(m_deviceTable);
        if (device == nullptr)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("修改IP"));
        dialog.resize(460, 260);
        dialog.setStyleSheet(SecondaryDialogStyleSheet());

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QPushButton* closeButton = nullptr;
        QWidget* headerWidget = CreateSecondaryDialogHeader(dialog, QString::fromLocal8Bit("请输入要更改的信息："), closeButton);
        outerLayout->addWidget(headerWidget);

        QWidget* contentWidget = new QWidget(&dialog);
        QVBoxLayout* contentLayout = new QVBoxLayout(contentWidget);
        contentLayout->setContentsMargins(16, 14, 16, 0);
        contentLayout->setSpacing(10);

        QFormLayout* formLayout = new QFormLayout();
        formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        formLayout->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        formLayout->setHorizontalSpacing(8);
        formLayout->setVerticalSpacing(10);

        QLineEdit* ipEdit = new QLineEdit(ToQString(device->ip), &dialog);
        QLineEdit* subnetMaskEdit = new QLineEdit(ToQString(device->subnetMask), &dialog);
        QLineEdit* gatewayEdit = new QLineEdit(ToQString(device->gateway), &dialog);
        ipEdit->setMinimumWidth(210);
        subnetMaskEdit->setMinimumWidth(210);
        gatewayEdit->setMinimumWidth(210);
        formLayout->addRow(QString::fromLocal8Bit("IP地址："), ipEdit);
        formLayout->addRow(QString::fromLocal8Bit("子网掩码："), subnetMaskEdit);
        formLayout->addRow(QString::fromLocal8Bit("网关："), gatewayEdit);

        contentLayout->addLayout(formLayout);
        contentLayout->addStretch();
        outerLayout->addWidget(contentWidget, 1);

        QPushButton* cancelButton = nullptr;
        QPushButton* okButton = nullptr;
        QWidget* bottomWidget = CreateSecondaryDialogFooter(dialog, QString::fromLocal8Bit("保存修改"), cancelButton, okButton);
        outerLayout->addWidget(bottomWidget);

        connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(okButton, &QPushButton::clicked, &dialog, [&]()
        {
            const QString newIp = ipEdit->text().trimmed();
            const QString newMask = subnetMaskEdit->text().trimmed();
            const QString newGateway = gatewayEdit->text().trimmed();
            if (newIp.isEmpty() || newMask.isEmpty() || newGateway.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请完整填写 IP、子网掩码和网关。"));
                return;
            }

            const QByteArray userBytes = m_user->text().toLocal8Bit();
            const QByteArray passwordBytes = CurrentPasswordText(m_password).toLocal8Bit();
            const QByteArray newIpBytes = newIp.toLocal8Bit();
            const QByteArray newMaskBytes = newMask.toLocal8Bit();
            const QByteArray newGatewayBytes = newGateway.toLocal8Bit();

            std::string errorMessage;
            if (!ModifyDeviceNetwork(*device, userBytes.constData(), passwordBytes.constData(), newIpBytes.constData(), newMaskBytes.constData(), newGatewayBytes.constData(), errorMessage))
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), ToQString(errorMessage));
                return;
            }

            dialog.accept();
        });

        if (dialog.exec() == QDialog::Accepted)
        {
            StartAsyncScan(true);
            QMessageBox::information(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("修改IP成功。"));
        }
    });
    connect(m_restoreFactoryButton, &QPushButton::clicked, this, [this]()
    {
        const Device* device = GetSelectedDevice(m_deviceTable);
        if (device == nullptr)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("恢复出厂设置"));
        dialog.resize(430, 235);
        dialog.setStyleSheet(SecondaryDialogStyleSheet());

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QPushButton* closeButton = nullptr;
        QWidget* headerWidget = CreateSecondaryDialogHeader(dialog, QString::fromLocal8Bit("恢复出厂设置"), closeButton);
        outerLayout->addWidget(headerWidget);

        QWidget* contentWidget = new QWidget(&dialog);
        QVBoxLayout* contentLayout = new QVBoxLayout(contentWidget);
        contentLayout->setContentsMargins(18, 18, 18, 12);
        contentLayout->setSpacing(12);
        QLabel* messageLabel = new QLabel(QString::fromLocal8Bit("确定要将当前设备恢复为出厂设置吗？\n设备可能立即重启或断开连接，原有配置可能被清除。"), contentWidget);
        messageLabel->setWordWrap(true);
        messageLabel->setStyleSheet(QStringLiteral("QLabel { color: #111111; background-color: transparent; border: none; padding: 10px 0; }"));
        contentLayout->addWidget(messageLabel);
        QLabel* tipLabel = new QLabel(QString::fromLocal8Bit("建议确认当前账号密码正确，并在操作后稍候重新搜索设备。"), contentWidget);
        tipLabel->setWordWrap(true);
        tipLabel->setStyleSheet(QStringLiteral("QLabel { color: #5f6b78; background-color: transparent; }"));
        contentLayout->addWidget(tipLabel);
        contentLayout->addStretch();
        outerLayout->addWidget(contentWidget, 1);

        QPushButton* cancelButton = nullptr;
        QPushButton* okButton = nullptr;
        QWidget* bottomWidget = CreateSecondaryDialogFooter(dialog, QString::fromLocal8Bit("恢复并重启"), cancelButton, okButton);
        outerLayout->addWidget(bottomWidget);

        connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(okButton, &QPushButton::clicked, &dialog, [&]()
        {
            const QByteArray userBytes = m_user->text().toLocal8Bit();
            const QByteArray passwordBytes = CurrentPasswordText(m_password).toLocal8Bit();
            const unsigned short port = static_cast<unsigned short>(m_port->text().toUShort());

            if (userBytes.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入用户名后再恢复出厂设置。"));
                return;
            }
            if (passwordBytes.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入密码后再恢复出厂设置。"));
                return;
            }

            okButton->setEnabled(false);
            cancelButton->setEnabled(false);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            QApplication::processEvents();

            std::string errorMessage;
            const bool success = RestoreDeviceFactorySettings(device->ip.c_str(), port, userBytes.constData(), passwordBytes.constData(), errorMessage);

            QApplication::restoreOverrideCursor();
            okButton->setEnabled(true);
            cancelButton->setEnabled(true);

            if (!success)
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), ToQString(errorMessage));
                return;
            }

            dialog.accept();
        });

        if (dialog.exec() == QDialog::Accepted)
        {
            QMessageBox::information(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("恢复出厂设置命令已发送，设备可能正在重启，请稍后重新搜索设备。"));
        }
    });

    connect(m_browserButton, &QPushButton::clicked, this, [this]()
    {
        const Device* device = GetSelectedDevice(m_deviceTable);
        if (device == nullptr)
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        QDesktopServices::openUrl(QUrl(QStringLiteral("http://") + ToQString(device->ip)));
    });
}

void DahuaQtWindow::SetupBatchActions()
{
    QMenu* batchMenu = new QMenu(m_pushStreamButton);
    batchMenu->setStyleSheet(SecondaryMenuStyleSheet());
    QAction* batchActivateAction = batchMenu->addAction(QString::fromLocal8Bit("批量激活"));
    QAction* batchModifyPasswordAction = batchMenu->addAction(QString::fromLocal8Bit("批量修改密码"));
    QAction* batchModifyIpAction = batchMenu->addAction(QString::fromLocal8Bit("批量修改IP"));
    QAction* batchRestoreFactoryAction = batchMenu->addAction(QString::fromLocal8Bit("批量恢复出厂设置"));
    m_pushStreamButton->setMenu(batchMenu);
    m_pushStreamButton->setText(QString::fromLocal8Bit("批量"));
    m_pushStreamButton->setToolTip(QString::fromLocal8Bit("批量激活、修改密码、修改IP或恢复出厂设置"));

    connect(batchActivateAction, &QAction::triggered, this, [this]()
    {
        const std::vector<int> selectedRows = GetSelectedDeviceRows(m_deviceTable);
        const std::vector<Device>& devices = GetDevices();
        if (selectedRows.empty())
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("批量激活"));
        dialog.resize(460, 260);
        dialog.setStyleSheet(SecondaryDialogStyleSheet());

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QPushButton* closeButton = nullptr;
        outerLayout->addWidget(CreateSecondaryDialogHeader(dialog, QString::fromLocal8Bit("批量激活"), closeButton));

        QWidget* contentWidget = new QWidget(&dialog);
        QVBoxLayout* contentLayout = new QVBoxLayout(contentWidget);
        contentLayout->setContentsMargins(16, 14, 16, 0);
        contentLayout->setSpacing(10);

        QFormLayout* formLayout = new QFormLayout();
        formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        formLayout->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        formLayout->setHorizontalSpacing(8);
        formLayout->setVerticalSpacing(10);

        QLineEdit* userEdit = new QLineEdit(m_user->text().trimmed(), &dialog);
        QLineEdit* passwordEdit = new QLineEdit(&dialog);
        passwordEdit->setEchoMode(QLineEdit::Password);
        formLayout->addRow(QString::fromLocal8Bit("用户名："), userEdit);
        formLayout->addRow(QString::fromLocal8Bit("密码："), passwordEdit);

        QLabel* tipLabel = new QLabel(QString::fromLocal8Bit("仅会激活未初始化的设备。"), contentWidget);
        tipLabel->setWordWrap(true);
        tipLabel->setStyleSheet(QStringLiteral("QLabel { color: #5f6b78; background-color: transparent; border: none; padding: 10px 0; }"));

        contentLayout->addLayout(formLayout);
        contentLayout->addWidget(tipLabel);
        contentLayout->addStretch();
        outerLayout->addWidget(contentWidget, 1);

        QPushButton* cancelButton = nullptr;
        QPushButton* okButton = nullptr;
        outerLayout->addWidget(CreateSecondaryDialogFooter(dialog, QString::fromLocal8Bit("批量激活"), cancelButton, okButton));

        connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(okButton, &QPushButton::clicked, &dialog, [&]()
        {
            const QString userText = userEdit->text().trimmed();
            const QString passwordText = passwordEdit->text();
            if (userText.isEmpty() || passwordText.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入用户名和密码。"));
                return;
            }

            const QByteArray userBytes = userText.toLocal8Bit();
            const QByteArray passwordBytes = passwordText.toLocal8Bit();

            okButton->setEnabled(false);
            cancelButton->setEnabled(false);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            QApplication::processEvents();

            int successCount = 0;
            QStringList failedDetails;
            for (int row : selectedRows)
            {
                if (row < 0 || row >= static_cast<int>(devices.size()))
                {
                    continue;
                }

                const Device& device = devices[row];
                if ((device.initStatus & 0x03) != 1)
                {
                    failedDetails.append(ToQString(device.ip) + QStringLiteral(" - ") + QString::fromLocal8Bit("设备无需激活"));
                    continue;
                }

                std::string errorMessage;
                if (ActivateDevice(device, userBytes.constData(), passwordBytes.constData(), errorMessage))
                {
                    ++successCount;
                }
                else
                {
                    failedDetails.append(ToQString(device.ip) + QStringLiteral(" - ") + ToQString(errorMessage));
                }
            }

            QApplication::restoreOverrideCursor();
            okButton->setEnabled(true);
            cancelButton->setEnabled(true);

            if (successCount > 0)
            {
                StartAsyncScan(true);
            }

            QMessageBox::information(&dialog, QString::fromLocal8Bit("提示"), BuildBatchResultMessage(QString::fromLocal8Bit("批量激活"), successCount, failedDetails));
            dialog.accept();
        });

        dialog.exec();
    });

    connect(batchModifyPasswordAction, &QAction::triggered, this, [this]()
    {
        const std::vector<int> selectedRows = GetSelectedDeviceRows(m_deviceTable);
        const std::vector<Device>& devices = GetDevices();
        if (selectedRows.empty())
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("批量修改密码"));
        dialog.resize(460, 280);
        dialog.setStyleSheet(SecondaryDialogStyleSheet());

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QPushButton* closeButton = nullptr;
        outerLayout->addWidget(CreateSecondaryDialogHeader(dialog, QString::fromLocal8Bit("批量修改密码"), closeButton));

        QWidget* contentWidget = new QWidget(&dialog);
        QVBoxLayout* contentLayout = new QVBoxLayout(contentWidget);
        contentLayout->setContentsMargins(16, 14, 16, 0);
        contentLayout->setSpacing(10);

        QFormLayout* formLayout = new QFormLayout();
        formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        formLayout->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        formLayout->setHorizontalSpacing(8);
        formLayout->setVerticalSpacing(10);

        QLineEdit* oldPasswordEdit = new QLineEdit(CurrentPasswordText(m_password), &dialog);
        oldPasswordEdit->setEchoMode(QLineEdit::Password);
        QLineEdit* newPasswordEdit = new QLineEdit(&dialog);
        newPasswordEdit->setEchoMode(QLineEdit::Password);
        QLineEdit* confirmPasswordEdit = new QLineEdit(&dialog);
        confirmPasswordEdit->setEchoMode(QLineEdit::Password);
        formLayout->addRow(QString::fromLocal8Bit("当前密码："), oldPasswordEdit);
        formLayout->addRow(QString::fromLocal8Bit("新密码："), newPasswordEdit);
        formLayout->addRow(QString::fromLocal8Bit("确认密码："), confirmPasswordEdit);

        QLabel* tipLabel = new QLabel(QString::fromLocal8Bit("将对当前选中的设备批量修改密码。"), contentWidget);
        tipLabel->setWordWrap(true);
        tipLabel->setStyleSheet(QStringLiteral("QLabel { color: #5f6b78; background-color: transparent; border: none; padding: 10px 0; }"));

        contentLayout->addLayout(formLayout);
        contentLayout->addWidget(tipLabel);
        contentLayout->addStretch();
        outerLayout->addWidget(contentWidget, 1);

        QPushButton* cancelButton = nullptr;
        QPushButton* okButton = nullptr;
        outerLayout->addWidget(CreateSecondaryDialogFooter(dialog, QString::fromLocal8Bit("批量修改"), cancelButton, okButton));

        connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(okButton, &QPushButton::clicked, &dialog, [&]()
        {
            const QString oldPassword = oldPasswordEdit->text();
            const QString newPassword = newPasswordEdit->text();
            const QString confirmPassword = confirmPasswordEdit->text();
            if (oldPassword.isEmpty() || newPassword.isEmpty() || confirmPassword.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请完整填写密码信息。"));
                return;
            }
            if (newPassword != confirmPassword)
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("两次输入的新密码不一致。"));
                return;
            }

            const QByteArray userBytes = m_user->text().trimmed().toLocal8Bit();
            const QByteArray oldPasswordBytes = oldPassword.toLocal8Bit();
            const QByteArray newPasswordBytes = newPassword.toLocal8Bit();
            if (userBytes.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入用户名。"));
                return;
            }

            okButton->setEnabled(false);
            cancelButton->setEnabled(false);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            QApplication::processEvents();

            int successCount = 0;
            QStringList failedDetails;
            for (int row : selectedRows)
            {
                if (row < 0 || row >= static_cast<int>(devices.size()))
                {
                    continue;
                }

                std::string errorMessage;
                const Device& device = devices[row];
                if (ResetDevicePassword(device.ip.c_str(), device.searchLocalIp.c_str(), userBytes.constData(), oldPasswordBytes.constData(), newPasswordBytes.constData(), errorMessage))
                {
                    ++successCount;
                }
                else
                {
                    failedDetails.append(ToQString(device.ip) + QStringLiteral(" - ") + ToQString(errorMessage));
                }
            }

            QApplication::restoreOverrideCursor();
            okButton->setEnabled(true);
            cancelButton->setEnabled(true);

            AddRecentPassword(m_password, newPassword);
            QMessageBox::information(&dialog, QString::fromLocal8Bit("提示"), BuildBatchResultMessage(QString::fromLocal8Bit("批量修改密码"), successCount, failedDetails));
            dialog.accept();
        });

        dialog.exec();
    });

    connect(batchRestoreFactoryAction, &QAction::triggered, this, [this]()
    {
        const std::vector<int> selectedRows = GetSelectedDeviceRows(m_deviceTable);
        const std::vector<Device>& devices = GetDevices();
        if (selectedRows.empty())
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("批量恢复出厂设置"));
        dialog.resize(460, 260);
        dialog.setStyleSheet(SecondaryDialogStyleSheet());

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QPushButton* closeButton = nullptr;
        outerLayout->addWidget(CreateSecondaryDialogHeader(dialog, QString::fromLocal8Bit("批量恢复出厂设置"), closeButton));

        QWidget* contentWidget = new QWidget(&dialog);
        QVBoxLayout* contentLayout = new QVBoxLayout(contentWidget);
        contentLayout->setContentsMargins(16, 14, 16, 0);
        contentLayout->setSpacing(10);

        QLabel* messageLabel = new QLabel(QString::fromLocal8Bit("确定要对当前选中的设备批量恢复出厂设置吗？设备可能立即重启或断开连接。"), contentWidget);
        messageLabel->setWordWrap(true);
        messageLabel->setStyleSheet(QStringLiteral("QLabel { color: #111111; background-color: transparent; border: none; padding: 10px 0; }"));
        contentLayout->addWidget(messageLabel);

        QFormLayout* formLayout = new QFormLayout();
        formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        formLayout->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        formLayout->setHorizontalSpacing(8);
        formLayout->setVerticalSpacing(10);
        QLineEdit* userEdit = new QLineEdit(m_user->text().trimmed(), &dialog);
        QLineEdit* passwordEdit = new QLineEdit(CurrentPasswordText(m_password), &dialog);
        passwordEdit->setEchoMode(QLineEdit::Password);
        formLayout->addRow(QString::fromLocal8Bit("用户名："), userEdit);
        formLayout->addRow(QString::fromLocal8Bit("密码："), passwordEdit);
        contentLayout->addLayout(formLayout);

        QLabel* tipLabel = new QLabel(QString::fromLocal8Bit("建议操作完成后稍候重新搜索设备。"), contentWidget);
        tipLabel->setWordWrap(true);
        tipLabel->setStyleSheet(QStringLiteral("QLabel { color: #5f6b78; background-color: transparent; border: none; padding: 10px 0; }"));
        contentLayout->addWidget(tipLabel);
        contentLayout->addStretch();
        outerLayout->addWidget(contentWidget, 1);

        QPushButton* cancelButton = nullptr;
        QPushButton* okButton = nullptr;
        outerLayout->addWidget(CreateSecondaryDialogFooter(dialog, QString::fromLocal8Bit("恢复并重启"), cancelButton, okButton));

        connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(okButton, &QPushButton::clicked, &dialog, [&]()
        {
            const QByteArray userBytes = userEdit->text().trimmed().toLocal8Bit();
            const QByteArray passwordBytes = passwordEdit->text().toLocal8Bit();
            const unsigned short port = static_cast<unsigned short>(m_port->text().toUShort());
            if (userBytes.isEmpty() || passwordBytes.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入用户名和密码。"));
                return;
            }

            okButton->setEnabled(false);
            cancelButton->setEnabled(false);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            QApplication::processEvents();

            int successCount = 0;
            QStringList failedDetails;
            for (int row : selectedRows)
            {
                if (row < 0 || row >= static_cast<int>(devices.size()))
                {
                    continue;
                }

                std::string errorMessage;
                const Device& device = devices[row];
                if (RestoreDeviceFactorySettings(device.ip.c_str(), port, userBytes.constData(), passwordBytes.constData(), errorMessage))
                {
                    ++successCount;
                }
                else
                {
                    failedDetails.append(ToQString(device.ip) + QStringLiteral(" - ") + ToQString(errorMessage));
                }
            }

            QApplication::restoreOverrideCursor();
            okButton->setEnabled(true);
            cancelButton->setEnabled(true);

            QMessageBox::information(&dialog, QString::fromLocal8Bit("提示"), BuildBatchResultMessage(QString::fromLocal8Bit("批量恢复出厂设置"), successCount, failedDetails));
            dialog.accept();
        });

        dialog.exec();
    });

    connect(batchModifyIpAction, &QAction::triggered, this, [this]()
    {
        const std::vector<int> selectedRows = GetSelectedDeviceRows(m_deviceTable);
        const std::vector<Device>& devices = GetDevices();
        if (selectedRows.empty())
        {
            QMessageBox::warning(this, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请先选择设备。"));
            return;
        }

        const Device* firstDevice = GetSelectedDevice(m_deviceTable);
        QDialog dialog(this);
        ConfigureSecondaryDialogWindow(dialog);
        dialog.setWindowTitle(QString::fromLocal8Bit("批量修改IP"));
        dialog.resize(480, 280);
        dialog.setStyleSheet(SecondaryDialogStyleSheet());

        QVBoxLayout* outerLayout = new QVBoxLayout(&dialog);
        outerLayout->setContentsMargins(0, 0, 0, 0);
        outerLayout->setSpacing(0);

        QPushButton* closeButton = nullptr;
        outerLayout->addWidget(CreateSecondaryDialogHeader(dialog, QString::fromLocal8Bit("批量修改IP"), closeButton));

        QWidget* contentWidget = new QWidget(&dialog);
        QVBoxLayout* contentLayout = new QVBoxLayout(contentWidget);
        contentLayout->setContentsMargins(16, 14, 16, 0);
        contentLayout->setSpacing(10);

        QFormLayout* formLayout = new QFormLayout();
        formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        formLayout->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        formLayout->setHorizontalSpacing(8);
        formLayout->setVerticalSpacing(10);

        QLineEdit* startIpEdit = new QLineEdit(firstDevice != nullptr ? ToQString(firstDevice->ip) : QString(), &dialog);
        QLineEdit* subnetMaskEdit = new QLineEdit(firstDevice != nullptr ? ToQString(firstDevice->subnetMask) : QString(), &dialog);
        QLineEdit* gatewayEdit = new QLineEdit(firstDevice != nullptr ? ToQString(firstDevice->gateway) : QString(), &dialog);
        formLayout->addRow(QString::fromLocal8Bit("起始IP："), startIpEdit);
        formLayout->addRow(QString::fromLocal8Bit("子网掩码："), subnetMaskEdit);
        formLayout->addRow(QString::fromLocal8Bit("网关："), gatewayEdit);

        QLabel* tipLabel = new QLabel(QString::fromLocal8Bit("将按选中顺序从起始IP开始递增分配地址。"), contentWidget);
        tipLabel->setWordWrap(true);
        tipLabel->setStyleSheet(QStringLiteral("QLabel { color: #5f6b78; background-color: transparent; border: none; padding: 10px 0; }"));

        contentLayout->addLayout(formLayout);
        contentLayout->addWidget(tipLabel);
        contentLayout->addStretch();
        outerLayout->addWidget(contentWidget, 1);

        QPushButton* cancelButton = nullptr;
        QPushButton* okButton = nullptr;
        outerLayout->addWidget(CreateSecondaryDialogFooter(dialog, QString::fromLocal8Bit("批量修改"), cancelButton, okButton));

        connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
        connect(okButton, &QPushButton::clicked, &dialog, [&]()
        {
            const QString startIp = startIpEdit->text().trimmed();
            const QString subnetMask = subnetMaskEdit->text().trimmed();
            const QString gateway = gatewayEdit->text().trimmed();
            if (startIp.isEmpty() || subnetMask.isEmpty() || gateway.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请完整填写起始IP、子网掩码和网关。"));
                return;
            }

            const QByteArray userBytes = m_user->text().trimmed().toLocal8Bit();
            const QByteArray passwordBytes = CurrentPasswordText(m_password).toLocal8Bit();
            const QByteArray subnetMaskBytes = subnetMask.toLocal8Bit();
            const QByteArray gatewayBytes = gateway.toLocal8Bit();
            if (userBytes.isEmpty() || passwordBytes.isEmpty())
            {
                QMessageBox::warning(&dialog, QString::fromLocal8Bit("提示"), QString::fromLocal8Bit("请输入用户名和密码。"));
                return;
            }

            okButton->setEnabled(false);
            cancelButton->setEnabled(false);
            QApplication::setOverrideCursor(Qt::WaitCursor);
            QApplication::processEvents();

            int successCount = 0;
            QStringList failedDetails;
            for (int i = 0; i < static_cast<int>(selectedRows.size()); ++i)
            {
                const int row = selectedRows[i];
                if (row < 0 || row >= static_cast<int>(devices.size()))
                {
                    continue;
                }

                QString currentIp;
                if (!TryGetIncrementedIpv4(startIp, i, currentIp))
                {
                    failedDetails.append(QString::fromLocal8Bit("IP 递增超出范围：") + startIp);
                    break;
                }

                const QByteArray ipBytes = currentIp.toLocal8Bit();
                std::string errorMessage;
                const Device& device = devices[row];
                if (ModifyDeviceNetwork(device, userBytes.constData(), passwordBytes.constData(), ipBytes.constData(), subnetMaskBytes.constData(), gatewayBytes.constData(), errorMessage))
                {
                    ++successCount;
                }
                else
                {
                    failedDetails.append(ToQString(device.ip) + QStringLiteral(" -> ") + currentIp + QStringLiteral(" - ") + ToQString(errorMessage));
                }
            }

            QApplication::restoreOverrideCursor();
            okButton->setEnabled(true);
            cancelButton->setEnabled(true);

            if (successCount > 0)
            {
                StartAsyncScan(true);
            }

            QMessageBox::information(&dialog, QString::fromLocal8Bit("提示"), BuildBatchResultMessage(QString::fromLocal8Bit("批量修改IP"), successCount, failedDetails));
            dialog.accept();
        });

        dialog.exec();
    });
}

void DahuaQtWindow::SetupSelectionAndSessionActions()
{
    UpdateActionState();

    connect(m_deviceTable, &QTableWidget::itemSelectionChanged, this, [this]()
    {
        UpdateSelectedDeviceInfo();
    });

    if (m_password->lineEdit() != nullptr)
    {
        connect(m_password->lineEdit(), &QLineEdit::textChanged, this, [](const QString& text)
        {
            SaveSessionValue(QStringLiteral("lastPassword"), text);
        });
    }
    connect(m_user, &QLineEdit::textChanged, this, [](const QString& text)
    {
        SaveSessionValue(QStringLiteral("lastUser"), text);
    });
    connect(m_searchModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int)
    {
        if (m_searchModeCombo != nullptr)
        {
            SaveSessionValue(QStringLiteral("searchMode"), m_searchModeCombo->currentData().toString());
        }
    });
    QTimer::singleShot(0, this, [this]()
    {
        StartAsyncScan(false);
    });
}

void DahuaQtWindow::BuildUi()
{
    QFont baseFont = font();
    baseFont.setPointSize(9);
    setFont(baseFont);

    setStyleSheet(QStringLiteral(
        "QWidget { background-color: #2a2d33; color: #f2f4f8; }"
        "QLabel { color: #f2f4f8; }"
        "QLineEdit, QComboBox {"
        " background-color: #3a3f46;"
        " border: 1px solid #636a75;"
        " border-radius: 4px;"
        " padding: 5px 8px;"
        " min-height: 20px;"
        " color: #ffffff;"
        "}"
        "QPushButton {"
        " background-color: #7fa0bf;"
        " border: 1px solid #b9c9da;"
        " border-radius: 4px;"
        " padding: 7px 12px;"
        " color: #ffffff;"
        " font-size: 10pt;"
        "}"
        "QPushButton:hover { background-color: #90b1cf; }"
        "QPushButton:pressed { background-color: #6f90b0; }"
        "QHeaderView::section {"
        " background-color: #29456d;"
        " color: white;"
        " border: none;"
        " padding: 7px 6px;"
        " font-size: 10pt;"
        " font-weight: 600;"
        "}"
        "QHeaderView::up-arrow, QHeaderView::down-arrow { width: 8px; height: 8px; }"
        "QTableWidget {"
        " background-color: #20242a;"
        " alternate-background-color: #252a31;"
        " gridline-color: #48515c;"
        " border: 1px solid #4c5663;"
        " selection-background-color: #4f7cac;"
        " selection-color: #ffffff;"
        " font-size: 10pt;"
        "}"
        "QTableWidget::item { padding: 5px; }"));

    m_deviceTable = new QTableWidget(0, 4, this);
    m_deviceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_deviceTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_deviceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_deviceTable->setAlternatingRowColors(true);
    m_deviceTable->verticalHeader()->setVisible(false);
    m_deviceTable->verticalHeader()->setDefaultSectionSize(34);
    m_deviceTable->horizontalHeader()->setStretchLastSection(true);
    m_deviceTable->horizontalHeader()->setMinimumHeight(34);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_deviceTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_deviceTable->horizontalHeader()->setSortIndicatorShown(true);
    m_deviceTable->setSortingEnabled(true);
    m_deviceTable->setHorizontalHeaderLabels(QStringList()
        << QString::fromLocal8Bit("编号")
        << QString::fromLocal8Bit("设备类型")
        << QString::fromLocal8Bit("IP地址")
        << QString::fromLocal8Bit("安全状态"));
    m_deviceTable->setColumnWidth(0, 70);

    m_scanButton = new QPushButton(QString::fromLocal8Bit("刷新"), this);
    m_resetPasswordButton = CreateActionButton(QString::fromLocal8Bit("重置密码"), this);
    m_playButton = new QPushButton(QString::fromLocal8Bit("显示"), this);
    m_gridPlayButton = CreateActionButton(QString::fromLocal8Bit("播放"), this);
    m_activateButton = CreateActionButton(QString::fromLocal8Bit("激活"), this);
    m_modifyChannelButton = CreateActionButton(QString::fromLocal8Bit("修改通道名称"), this);
    m_modifyIpButton = CreateActionButton(QString::fromLocal8Bit("修改IP"), this);
    m_restoreFactoryButton = CreateActionButton(QString::fromLocal8Bit("恢复出厂设置"), this);
    m_browserButton = CreateActionButton(QString::fromLocal8Bit("浏览器"), this);
    m_pushStreamButton = CreateActionButton(QString::fromLocal8Bit("批量"), this);
    m_ptzUpButton = new QPushButton(QString::fromLocal8Bit("上"), this);
    m_ptzDownButton = new QPushButton(QString::fromLocal8Bit("下"), this);
    m_ptzLeftButton = new QPushButton(QString::fromLocal8Bit("左"), this);
    m_ptzRightButton = new QPushButton(QString::fromLocal8Bit("右"), this);
    m_ptzLeftUpButton = new QPushButton(QStringLiteral("↖"), this);
    m_ptzRightUpButton = new QPushButton(QStringLiteral("↗"), this);
    m_ptzLeftDownButton = new QPushButton(QStringLiteral("↙"), this);
    m_ptzRightDownButton = new QPushButton(QStringLiteral("↘"), this);
    m_ptzZoomInButton = new QPushButton(QStringLiteral("+"), this);
    m_ptzZoomOutButton = new QPushButton(QStringLiteral("-"), this);
    m_ptzFocusInButton = new QPushButton(QString::fromLocal8Bit("焦+"), this);
    m_ptzFocusOutButton = new QPushButton(QString::fromLocal8Bit("焦-"), this);
    m_ptzIrisInButton = new QPushButton(QString::fromLocal8Bit("圈+"), this);
    m_ptzIrisOutButton = new QPushButton(QString::fromLocal8Bit("圈-"), this);
    m_ptzSpeedCombo = new QComboBox(this);
    m_ptzPresetEdit = new QLineEdit(this);
    m_ptzTourEdit = new QLineEdit(this);
    m_ptzPresetCallButton = new QPushButton(QString::fromLocal8Bit("调用"), this);
    m_ptzPresetSetButton = new QPushButton(QString::fromLocal8Bit("设置"), this);
    m_ptzPresetDeleteButton = new QPushButton(QString::fromLocal8Bit("删除"), this);
    m_ptzTourStartButton = new QPushButton(QString::fromLocal8Bit("开始巡航"), this);
    m_ptzTourStopButton = new QPushButton(QString::fromLocal8Bit("停止巡航"), this);
    m_ptzLampButton = new QPushButton(QString::fromLocal8Bit("灯光/雨刷"), this);

    m_adapterCombo = new QComboBox(this);
    m_searchModeCombo = new QComboBox(this);
    m_searchLocalIps = CreateReadOnlyEdit();
    m_targetSpec = new QLineEdit(this);
    m_targetSpec->setPlaceholderText(QString::fromLocal8Bit("例如: 192.168.2.10, 192.168.3.1-192.168.3.50, 10.0.0.0/24"));
    m_searchModeCombo->addItem(QString::fromLocal8Bit("快速搜索"), QStringLiteral("fast"));
    m_searchModeCombo->addItem(QString::fromLocal8Bit("全量搜索"), QStringLiteral("full"));
    m_searchModeCombo->setCurrentIndex(LoadSessionValue(QStringLiteral("searchMode")) == QStringLiteral("fast") ? 0 : 1);
    m_selectedIp = CreateReadOnlyEdit();
    m_selectedMask = CreateReadOnlyEdit();
    m_selectedGateway = CreateReadOnlyEdit();
    m_selectedSerial = CreateReadOnlyEdit();
    m_selectedModel = CreateReadOnlyEdit();
    m_playIp = CreateReadOnlyEdit();

    m_port = new QLineEdit(QStringLiteral("37777"), this);
    m_user = new QLineEdit(QStringLiteral("admin"), this);
    m_password = new QComboBox(this);
    m_password->setEditable(true);
    m_password->setInsertPolicy(QComboBox::NoInsert);
    m_password->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_password->setMinimumContentsLength(10);
    m_password->addItems(LoadRecentPasswords());
    m_password->setCurrentText(QString());
    SetPasswordVisible(m_password, false);
    if (m_password->lineEdit() != nullptr)
    {
        m_password->lineEdit()->setPlaceholderText(QString::fromLocal8Bit("请输入密码"));
    }
    m_password->setItemDelegate(new PasswordItemDelegate(m_password));
    m_password->view()->viewport()->installEventFilter(new PasswordComboDeleteFilter(m_password));
    m_channel = new QLineEdit(QStringLiteral("0"), this);
    m_onlineCountLabel = new QLabel(QStringLiteral("0"), this);
    m_serialValueLabel = new QLabel(QString(), this);
    m_devicePlaceholderLabel = new QLabel(QString::fromLocal8Bit("设备操作区"), this);
    m_devicePlaceholderLabel->setAlignment(Qt::AlignCenter);
    m_devicePlaceholderLabel->setMinimumHeight(140);
    m_devicePlaceholderLabel->setFrameShape(QFrame::StyledPanel);

    m_playWidget = new QWidget(this);
    m_playWidget->setMinimumHeight(260);
    m_playWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_playWidget->setStyleSheet(QStringLiteral("background-color: black; border: 1px solid #666;"));
    m_playWidget->installEventFilter(this);

    m_playSurface = new PlaySurfaceWidget(m_playWidget);
    m_playSurface->setStyleSheet(QStringLiteral("background-color: black; border: none;"));
    m_playSurface->setAttribute(Qt::WA_NativeWindow);
    m_playSurface->installEventFilter(this);

    m_ptzToggleButton = new QPushButton(QString::fromLocal8Bit("云台"), m_playSurface);
    m_ptzToggleButton->setVisible(false);
    m_ptzToggleButton->setCursor(Qt::PointingHandCursor);
    m_ptzToggleButton->setStyleSheet(QStringLiteral(
        "QPushButton {"
        " background-color: rgba(20, 24, 30, 190);"
        " border: 1px solid rgba(255,255,255,0.28);"
        " border-radius: 15px;"
        " padding: 4px 14px;"
        " color: white;"
        " font-size: 10pt;"
        " }"
        "QPushButton:hover { background-color: rgba(32, 38, 46, 220); }"
        "QPushButton:pressed { background-color: rgba(10, 14, 18, 220); }"));
    m_ptzToggleButton->raise();

    m_ptzPanel = new QWidget(this);
    m_ptzPanel->setMinimumHeight(240);
    m_ptzPanel->setVisible(false);
    m_ptzPanel->setObjectName(QStringLiteral("PtzPanel"));
    m_ptzPanel->setAttribute(Qt::WA_StyledBackground, true);
    m_ptzPanel->setAttribute(Qt::WA_TranslucentBackground, true);
    m_ptzPanel->setAutoFillBackground(false);
    m_ptzPanel->setStyleSheet(QStringLiteral(
        "QWidget#PtzPanel { background-color: rgba(12, 16, 22, 96); border: 1px solid rgba(255,255,255,0.08); border-radius: 12px; }"
        "QWidget#PtzPanel QLabel { color: #f2f4f8; background-color: transparent; border: none; font-size: 10pt; font-weight: 600; }"
        "QWidget#PtzPanel QLineEdit, QWidget#PtzPanel QComboBox { background-color: rgba(255,255,255,0.05); border: 1px solid rgba(255,255,255,0.10); border-radius: 6px; padding: 4px 8px; min-height: 20px; color: #ffffff; }"
        "QWidget#PtzPanel QPushButton { background-color: rgba(255,255,255,0.05); border: 1px solid rgba(255,255,255,0.10); border-radius: 6px; padding: 6px 10px; color: #ffffff; font-size: 10pt; }"
        "QWidget#PtzPanel QPushButton:hover { background-color: rgba(255,255,255,0.10); }"
        "QWidget#PtzPanel QPushButton:pressed { background-color: rgba(255,255,255,0.14); }"));
    QVBoxLayout* ptzRootLayout = new QVBoxLayout(m_ptzPanel);
    ptzRootLayout->setContentsMargins(12, 12, 12, 12);
    ptzRootLayout->setSpacing(10);
    QLabel* ptzTitleLabel = new QLabel(QString::fromLocal8Bit("云台控制"), m_ptzPanel);
    ptzRootLayout->addWidget(ptzTitleLabel, 0, Qt::AlignHCenter);

    auto configurePtzButton = [](QPushButton* button)
    {
        if (button == nullptr)
        {
            return;
        }

        button->setMinimumSize(40, 34);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    };

    configurePtzButton(m_ptzUpButton);
    configurePtzButton(m_ptzDownButton);
    configurePtzButton(m_ptzLeftButton);
    configurePtzButton(m_ptzRightButton);
    configurePtzButton(m_ptzLeftUpButton);
    configurePtzButton(m_ptzRightUpButton);
    configurePtzButton(m_ptzLeftDownButton);
    configurePtzButton(m_ptzRightDownButton);
    configurePtzButton(m_ptzZoomInButton);
    configurePtzButton(m_ptzZoomOutButton);
    configurePtzButton(m_ptzFocusInButton);
    configurePtzButton(m_ptzFocusOutButton);
    configurePtzButton(m_ptzIrisInButton);
    configurePtzButton(m_ptzIrisOutButton);
    configurePtzButton(m_ptzPresetCallButton);
    configurePtzButton(m_ptzPresetSetButton);
    configurePtzButton(m_ptzPresetDeleteButton);
    configurePtzButton(m_ptzTourStartButton);
    configurePtzButton(m_ptzTourStopButton);
    configurePtzButton(m_ptzLampButton);

    m_ptzSpeedCombo->addItems(QStringList()
        << QStringLiteral("1")
        << QStringLiteral("2")
        << QStringLiteral("3")
        << QStringLiteral("4")
        << QStringLiteral("5")
        << QStringLiteral("6")
        << QStringLiteral("7")
        << QStringLiteral("8"));
    m_ptzSpeedCombo->setCurrentText(QStringLiteral("4"));
    m_ptzPresetEdit->setPlaceholderText(QString::fromLocal8Bit("预置点"));
    m_ptzTourEdit->setPlaceholderText(QString::fromLocal8Bit("巡航线"));
    m_ptzPresetEdit->setMaximumWidth(84);
    m_ptzTourEdit->setMaximumWidth(84);
    m_ptzLampButton->setCheckable(true);
    m_ptzToggleButton->setFixedSize(78, 30);

    QGridLayout* ptzDirectionLayout = new QGridLayout();
    ptzDirectionLayout->setHorizontalSpacing(6);
    ptzDirectionLayout->setVerticalSpacing(6);
    ptzDirectionLayout->addWidget(m_ptzLeftUpButton, 0, 0);
    ptzDirectionLayout->addWidget(m_ptzUpButton, 0, 1);
    ptzDirectionLayout->addWidget(m_ptzRightUpButton, 0, 2);
    ptzDirectionLayout->addWidget(m_ptzLeftButton, 1, 0);
    ptzDirectionLayout->addWidget(m_ptzRightButton, 1, 2);
    ptzDirectionLayout->addWidget(m_ptzLeftDownButton, 2, 0);
    ptzDirectionLayout->addWidget(m_ptzDownButton, 2, 1);
    ptzDirectionLayout->addWidget(m_ptzRightDownButton, 2, 2);
    ptzRootLayout->addLayout(ptzDirectionLayout);

    QGridLayout* ptzLensLayout = new QGridLayout();
    ptzLensLayout->setHorizontalSpacing(6);
    ptzLensLayout->setVerticalSpacing(6);
    ptzLensLayout->addWidget(m_ptzZoomInButton, 0, 0);
    ptzLensLayout->addWidget(m_ptzZoomOutButton, 0, 1);
    ptzLensLayout->addWidget(m_ptzFocusInButton, 1, 0);
    ptzLensLayout->addWidget(m_ptzFocusOutButton, 1, 1);
    ptzLensLayout->addWidget(m_ptzIrisInButton, 2, 0);
    ptzLensLayout->addWidget(m_ptzIrisOutButton, 2, 1);
    ptzRootLayout->addLayout(ptzLensLayout);

    QHBoxLayout* ptzSpeedLayout = new QHBoxLayout();
    ptzSpeedLayout->setSpacing(8);
    ptzSpeedLayout->addWidget(new QLabel(QString::fromLocal8Bit("速度"), m_ptzPanel));
    ptzSpeedLayout->addWidget(m_ptzSpeedCombo);
    ptzSpeedLayout->addStretch();
    ptzSpeedLayout->addWidget(m_ptzLampButton);
    ptzRootLayout->addLayout(ptzSpeedLayout);

    QVBoxLayout* ptzPresetLayout = new QVBoxLayout();
    ptzPresetLayout->setSpacing(6);
    ptzPresetLayout->addWidget(new QLabel(QString::fromLocal8Bit("预置点"), m_ptzPanel));
    ptzPresetLayout->addWidget(m_ptzPresetEdit);
    QHBoxLayout* ptzPresetButtonLayout = new QHBoxLayout();
    ptzPresetButtonLayout->setSpacing(6);
    ptzPresetButtonLayout->addWidget(m_ptzPresetCallButton);
    ptzPresetButtonLayout->addWidget(m_ptzPresetSetButton);
    ptzPresetButtonLayout->addWidget(m_ptzPresetDeleteButton);
    ptzPresetLayout->addLayout(ptzPresetButtonLayout);
    ptzRootLayout->addLayout(ptzPresetLayout);

    QVBoxLayout* ptzTourLayout = new QVBoxLayout();
    ptzTourLayout->setSpacing(6);
    ptzTourLayout->addWidget(new QLabel(QString::fromLocal8Bit("巡航线"), m_ptzPanel));
    ptzTourLayout->addWidget(m_ptzTourEdit);
    QHBoxLayout* ptzTourButtonLayout = new QHBoxLayout();
    ptzTourButtonLayout->setSpacing(6);
    ptzTourButtonLayout->addWidget(m_ptzTourStartButton);
    ptzTourButtonLayout->addWidget(m_ptzTourStopButton);
    ptzTourLayout->addLayout(ptzTourButtonLayout);
    ptzRootLayout->addLayout(ptzTourLayout);

    m_adapterCombo->setVisible(false);
    m_searchLocalIps->setVisible(false);
    m_targetSpec->setVisible(false);
    m_selectedIp->setVisible(false);
    m_selectedMask->setVisible(false);
    m_selectedGateway->setVisible(false);
    m_selectedSerial->setVisible(false);
    m_selectedModel->setVisible(false);
    m_playIp->setVisible(false);
    m_port->setVisible(false);
    m_channel->setVisible(false);

    QHBoxLayout* headerLayout = new QHBoxLayout();
    QLabel* titleLabel = new QLabel(QString::fromLocal8Bit("大华测试工具"), this);
    QFont titleFont = titleLabel->font();
    titleFont.setPointSize(16);
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    QLabel* onlineTextLabel = new QLabel(QString::fromLocal8Bit("在线设备:"), this);
    QFont onlineFont = m_onlineCountLabel->font();
    onlineFont.setPointSize(13);
    onlineFont.setBold(true);
    m_onlineCountLabel->setFont(onlineFont);
    m_scanButton->setMinimumHeight(38);
    m_scanButton->setMinimumWidth(96);
    m_searchModeCombo->setMinimumHeight(38);
    m_searchModeCombo->setMinimumWidth(118);
    m_playButton->setMinimumHeight(38);
    m_playButton->setMinimumWidth(76);
    m_playButton->setText(QString::fromLocal8Bit("显示"));
    m_user->setMinimumHeight(38);
    m_password->setMinimumHeight(38);
    m_serialValueLabel->setMinimumHeight(30);
    m_devicePlaceholderLabel->setMinimumHeight(36);
    m_devicePlaceholderLabel->setStyleSheet(QStringLiteral(
        "QLabel {"
        " background-color: transparent;"
        " border: none;"
        " color: #cdd7e3;"
        " font-size: 12pt;"
        " font-weight: 600;"
        "}"));
    headerLayout->addWidget(titleLabel);
    headerLayout->addStretch();
    headerLayout->addWidget(onlineTextLabel);
    headerLayout->addWidget(m_onlineCountLabel);
    headerLayout->addSpacing(20);
    headerLayout->addWidget(m_searchModeCombo);
    headerLayout->addWidget(m_scanButton);

    QHBoxLayout* accountLayout = new QHBoxLayout();
    accountLayout->setSpacing(6);
    accountLayout->addWidget(m_user, 1);
    accountLayout->addWidget(m_password, 1);
    accountLayout->addWidget(m_playButton);

    QHBoxLayout* serialLayout = new QHBoxLayout();
    serialLayout->setSpacing(6);
    serialLayout->addWidget(new QLabel(QString::fromLocal8Bit("设备序列号:"), this));
    serialLayout->addWidget(m_serialValueLabel, 1);

    QGridLayout* actionLayout = new QGridLayout();
    actionLayout->setHorizontalSpacing(8);
    actionLayout->setVerticalSpacing(8);
    actionLayout->addWidget(m_activateButton, 0, 0);
    actionLayout->addWidget(m_gridPlayButton, 0, 1);
    actionLayout->addWidget(m_modifyChannelButton, 1, 0);
    actionLayout->addWidget(m_modifyIpButton, 1, 1);
    actionLayout->addWidget(m_resetPasswordButton, 2, 0);
    actionLayout->addWidget(m_restoreFactoryButton, 2, 1);
    actionLayout->addWidget(m_browserButton, 3, 0);
    actionLayout->addWidget(m_pushStreamButton, 3, 1);

    m_rightPanelLayout = new QVBoxLayout();
    m_rightPanelLayout->setSpacing(12);
    m_rightPanelLayout->addLayout(accountLayout);
    m_rightPanelLayout->addWidget(m_devicePlaceholderLabel);
    m_rightPanelLayout->addWidget(m_playWidget, 1);
    m_rightPanelLayout->addLayout(serialLayout);
    m_rightPanelLayout->addLayout(actionLayout);
    m_rightPanelLayout->addStretch();
    m_rightPanelLayout->setContentsMargins(0, 0, 0, 0);

    m_leftPanel = new QWidget(this);

    m_rightPanel = new QWidget(this);
    m_rightPanel->setLayout(m_rightPanelLayout);
    m_rightPanel->setMinimumWidth(320);
    m_rightPanel->setMaximumWidth(520);

    m_leftPanelLayout = new QVBoxLayout();
    m_leftPanelLayout->setContentsMargins(0, 0, 0, 0);
    m_leftPanelLayout->setSpacing(10);
    m_leftPanelLayout->addWidget(m_deviceTable, 1);
    m_leftPanelLayout->addWidget(m_ptzPanel, 0);
    m_leftPanel->setLayout(m_leftPanelLayout);

    m_bodySplitter = new QSplitter(Qt::Horizontal, this);
    m_bodySplitter->addWidget(m_leftPanel);
    m_bodySplitter->addWidget(m_rightPanel);
    m_bodySplitter->setChildrenCollapsible(false);
    m_bodySplitter->setStretchFactor(0, 3);
    m_bodySplitter->setStretchFactor(1, 2);
    m_bodySplitter->setSizes(QList<int>() << 780 << 420);

    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 18, 18, 18);
    mainLayout->setSpacing(16);
    mainLayout->addLayout(headerLayout);
    mainLayout->addWidget(m_bodySplitter, 1);
    setLayout(mainLayout);
}


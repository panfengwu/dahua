#pragma once

#include <QWidget>

class QLineEdit;
class QLabel;
class QPushButton;
class QComboBox;
class QTableWidget;
class QVBoxLayout;
class QSplitter;

class DahuaQtWindow : public QWidget
{
public:
    explicit DahuaQtWindow(QWidget* parent = nullptr);

private:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void BuildUi();
    void RestoreSavedState();
    void PlaySelectedDevice();
    void SetupTopLevelActions();
    void SetupPtzActions();
    void SetupDeviceActions();
    void SetupBatchActions();
    void SetupSelectionAndSessionActions();
    void RefreshDeviceTable();
    void RefreshAdapterCombo();
    void StartAsyncScan(bool refreshAdapterCombo = false);
    void UpdateScanUiState();
    void UpdateActionState();
    void UpdateSelectedDeviceInfo();
    void ClearSelectedDeviceInfo();
    void TogglePlayWidgetExpanded();
    void UpdatePlaySurfaceGeometry();
    void UpdatePtzToggleGeometry();
    void UpdatePtzPanelGeometry();
    void SetPlaySourceAspectRatio(int width, int height);
    bool IsFullSearchMode() const;

    QTableWidget* m_deviceTable;
    QComboBox* m_adapterCombo;
    QComboBox* m_searchModeCombo;
    QLineEdit* m_searchLocalIps;
    QLineEdit* m_targetSpec;
    QLineEdit* m_selectedIp;
    QLineEdit* m_selectedMask;
    QLineEdit* m_selectedGateway;
    QLineEdit* m_selectedSerial;
    QLineEdit* m_selectedModel;
    QLineEdit* m_playIp;
    QLineEdit* m_port;
    QLineEdit* m_user;
    QComboBox* m_password;
    QLineEdit* m_channel;
    QLabel* m_onlineCountLabel;
    QLabel* m_serialValueLabel;
    QLabel* m_devicePlaceholderLabel;
    QWidget* m_leftPanel;
    QWidget* m_rightPanel;
    QWidget* m_ptzPanel;
    QWidget* m_playWidget;
    QWidget* m_playSurface;
    QVBoxLayout* m_leftPanelLayout;
    QVBoxLayout* m_rightPanelLayout;
    QSplitter* m_bodySplitter;
    QPushButton* m_scanButton;
    QPushButton* m_resetPasswordButton;
    QPushButton* m_playButton;
    QPushButton* m_gridPlayButton;
    QPushButton* m_activateButton;
    QPushButton* m_modifyChannelButton;
    QPushButton* m_modifyIpButton;
    QPushButton* m_restoreFactoryButton;
    QPushButton* m_browserButton;
    QPushButton* m_pushStreamButton;
    QPushButton* m_ptzToggleButton;
    QPushButton* m_ptzUpButton;
    QPushButton* m_ptzDownButton;
    QPushButton* m_ptzLeftButton;
    QPushButton* m_ptzRightButton;
    QPushButton* m_ptzLeftUpButton;
    QPushButton* m_ptzRightUpButton;
    QPushButton* m_ptzLeftDownButton;
    QPushButton* m_ptzRightDownButton;
    QPushButton* m_ptzZoomInButton;
    QPushButton* m_ptzZoomOutButton;
    QPushButton* m_ptzFocusInButton;
    QPushButton* m_ptzFocusOutButton;
    QPushButton* m_ptzIrisInButton;
    QPushButton* m_ptzIrisOutButton;
    QComboBox* m_ptzSpeedCombo;
    QLineEdit* m_ptzPresetEdit;
    QLineEdit* m_ptzTourEdit;
    QPushButton* m_ptzPresetCallButton;
    QPushButton* m_ptzPresetSetButton;
    QPushButton* m_ptzPresetDeleteButton;
    QPushButton* m_ptzTourStartButton;
    QPushButton* m_ptzTourStopButton;
    QPushButton* m_ptzLampButton;
    bool m_isPlayWidgetExpanded;
    bool m_isStartingPlay;
    bool m_isScanning;
    bool m_hasPendingScan;
    bool m_pendingRefreshAdapterCombo;
    int m_restoreLeftPanelWidth;
    int m_restoreRightPanelWidth;
    int m_playSourceWidth;
    int m_playSourceHeight;
};

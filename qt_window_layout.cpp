#include "qt_window.h"

#include <QEvent>
#include <QList>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QWidget>

bool DahuaQtWindow::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == m_playWidget || watched == m_playSurface) && event != nullptr && event->type() == QEvent::MouseButtonDblClick)
    {
        TogglePlayWidgetExpanded();
        return true;
    }

    if (watched == m_playWidget && event != nullptr && event->type() == QEvent::Resize)
    {
        UpdatePlaySurfaceGeometry();
        UpdatePtzPanelGeometry();
        UpdatePtzToggleGeometry();
    }

    return QWidget::eventFilter(watched, event);
}

void DahuaQtWindow::TogglePlayWidgetExpanded()
{
    if (m_playWidget == nullptr || m_deviceTable == nullptr || m_leftPanelLayout == nullptr || m_rightPanelLayout == nullptr || m_bodySplitter == nullptr)
    {
        return;
    }

    if (!m_isPlayWidgetExpanded)
    {
        const QList<int> splitterSizes = m_bodySplitter->sizes();
        if (splitterSizes.size() >= 2)
        {
            m_restoreLeftPanelWidth = splitterSizes[0];
            m_restoreRightPanelWidth = splitterSizes[1];
        }

        m_leftPanelLayout->removeWidget(m_deviceTable);
        m_deviceTable->hide();

        m_rightPanelLayout->removeWidget(m_playWidget);
        m_leftPanelLayout->insertWidget(0, m_playWidget, 1);
        m_leftPanelLayout->removeWidget(m_ptzPanel);
        m_ptzPanel->setParent(m_playSurface);
        if (m_rightPanel != nullptr)
        {
            m_rightPanel->hide();
        }
        m_bodySplitter->setSizes(QList<int>() << width() << 0);
        m_ptzPanel->setVisible(false);
        m_ptzToggleButton->setVisible(true);
        m_ptzToggleButton->setText(QString::fromLocal8Bit("ÔÆÌ¨"));
        m_playWidget->show();
        m_playWidget->setFocus();
        UpdatePlaySurfaceGeometry();
        UpdatePtzPanelGeometry();
        UpdatePtzToggleGeometry();
        m_isPlayWidgetExpanded = true;
        return;
    }

    m_leftPanelLayout->removeWidget(m_playWidget);
    m_rightPanelLayout->insertWidget(2, m_playWidget, 1);
    m_ptzPanel->hide();
    m_ptzPanel->setParent(m_leftPanel);
    m_leftPanelLayout->insertWidget(0, m_deviceTable, 1);
    m_leftPanelLayout->addWidget(m_ptzPanel, 0);
    if (m_rightPanel != nullptr)
    {
        m_rightPanel->show();
    }
    m_bodySplitter->setSizes(QList<int>() << m_restoreLeftPanelWidth << m_restoreRightPanelWidth);
    m_ptzPanel->setVisible(false);
    m_ptzToggleButton->setVisible(false);
    m_ptzToggleButton->setText(QString::fromLocal8Bit("ÔÆÌ¨"));
    m_deviceTable->show();
    m_deviceTable->setFocus();
    UpdatePlaySurfaceGeometry();
    m_isPlayWidgetExpanded = false;
}

void DahuaQtWindow::UpdatePtzToggleGeometry()
{
    if (m_playSurface == nullptr || m_ptzToggleButton == nullptr)
    {
        return;
    }

    const QSize size = m_ptzToggleButton->size();
    const int margin = 14;
    int x = margin;
    int y = margin;

    if (m_isPlayWidgetExpanded && m_ptzPanel != nullptr && m_ptzPanel->isVisible())
    {
        const QRect panelGeometry = m_ptzPanel->geometry();
        x = panelGeometry.left() - size.width() - 8;
        y = panelGeometry.top() + 8;
    }
    else
    {
        const QRect area = m_playSurface->contentsRect();
        x = qMax(margin, area.width() - size.width() - margin);
        y = qMax(margin, area.height() - size.height() - margin);
    }

    m_ptzToggleButton->move(x, y);
    m_ptzToggleButton->raise();
}

void DahuaQtWindow::UpdatePtzPanelGeometry()
{
    if (m_playSurface == nullptr || m_ptzPanel == nullptr || !m_isPlayWidgetExpanded)
    {
        return;
    }

    const QRect area = m_playSurface->contentsRect();
    if (area.width() <= 0 || area.height() <= 0)
    {
        return;
    }

    const int margin = 16;
    const int panelWidth = qMax(210, qMin(area.width() - margin * 2, 232));
    const int panelHeight = qMax(260, area.height() - margin * 2);
    const int x = area.right() - panelWidth - margin + 1;
    const int y = area.top() + margin;
    m_ptzPanel->setGeometry(x, y, panelWidth, panelHeight);
    m_ptzPanel->raise();
}

void DahuaQtWindow::UpdatePlaySurfaceGeometry()
{
    if (m_playWidget == nullptr || m_playSurface == nullptr)
    {
        return;
    }

    const QRect area = m_playWidget->contentsRect();
    if (area.width() <= 0 || area.height() <= 0)
    {
        return;
    }

    const int sourceWidth = 16;
    const int sourceHeight = 9;
    QSize targetSize = QSize(sourceWidth, sourceHeight);
    targetSize.scale(area.size(), m_isPlayWidgetExpanded ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);

    const int x = area.x() + (area.width() - targetSize.width()) / 2;
    const int y = area.y() + (area.height() - targetSize.height()) / 2;
    m_playSurface->setGeometry(x, y, targetSize.width(), targetSize.height());
}

void DahuaQtWindow::SetPlaySourceAspectRatio(int width, int height)
{
    Q_UNUSED(width);
    Q_UNUSED(height);

    m_playSourceWidth = 16;
    m_playSourceHeight = 9;
    UpdatePlaySurfaceGeometry();
}

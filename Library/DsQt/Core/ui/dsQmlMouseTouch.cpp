#include "ui/dsQmlMouseTouch.h"
#include <QCoreApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QScopedValueRollback>
#include <QScreen>
#include <QtMath>
#include <private/qhighdpiscaling_p.h>
#include <qpa/qwindowsysteminterface.h>
#include <utility>

namespace dsqt::ui {
namespace {
const QPointingDevice *touchDevice()
{
    // Registered devices must outlive queued events and Qt's per-device state.
    static QPointer<QPointingDevice> device;
    if (!device) {
        device = new QPointingDevice(QStringLiteral("DsQt mouse touch"),
            0x44535154, QInputDevice::DeviceType::TouchScreen, QPointingDevice::PointerType::Finger,
            QInputDevice::Capability::Position | QInputDevice::Capability::Area
                | QInputDevice::Capability::Pressure,
            5, 0, QString(), QPointingDeviceUniqueId(), QCoreApplication::instance());
        QWindowSystemInterface::registerInputDevice(device);
    }
    return device;
}
}
DsQmlMouseTouch::DsQmlMouseTouch(QObject *parent) : QObject(parent) {}
DsQmlMouseTouch::~DsQmlMouseTouch() { setWindow(nullptr); }

void DsQmlMouseTouch::setWindow(QQuickWindow *window)
{
    if (m_window == window) return;
    cancel();
    if (m_window) m_window->removeEventFilter(this);
    disconnect(m_destroyed);
    m_window = window;
    m_eatRelease = false;
    if (m_window) {
        m_window->installEventFilter(this);
        m_destroyed = connect(m_window, &QObject::destroyed, this, [this] {
            m_count = 0;
            m_eatRelease = false;
            m_window = nullptr;
            setTouchPoints({});
            emit windowChanged();
        });
    }
    emit windowChanged();
}
void DsQmlMouseTouch::setEnabled(bool enabled)
{
    if (m_enabled == enabled) return;
    if (!enabled) cancel();
    m_enabled = enabled;
    emit enabledChanged();
}
void DsQmlMouseTouch::setTouchPoints(QVariantList points)
{
    if (m_touchPoints == points)
        return;
    m_touchPoints = std::move(points);
    emit touchPointsChanged();
}
void DsQmlMouseTouch::cancel()
{
    const int count = std::exchange(m_count, 0);
    setTouchPoints({});
    if (!count || !m_window) return;
    QScopedValueRollback delivering(m_delivering, true);
    QWindowSystemInterface::handleTouchCancelEvent<QWindowSystemInterface::SynchronousDelivery>(
        m_window, touchDevice());
    if (m_window) m_window->setMouseGrabEnabled(false);
}
void DsQmlMouseTouch::sendTouches(const QPointF &position, QEventPoint::State state)
{
    const int count = state == QEventPoint::Released ? std::exchange(m_count, 0) : m_count;
    QList<QWindowSystemInterface::TouchPoint> points;
    QVariantList indicators;
    const QRectF screen = m_window->screen()->geometry();
    for (int i = 0; i < count; ++i) {
        QPointF local = position;
        if (count == 2 && i == 1) local = 2 * m_pinchCenter - position;
        else if (count == 5) {
            const qreal angle = 2 * M_PI * i / count;
            local += 40 * QPointF(qCos(angle), qSin(angle));
        }
        indicators.append(local);
        const QPointF global = m_window->mapToGlobal(local);
        QWindowSystemInterface::TouchPoint point;
        point.id = i;
        point.state = state;
        point.pressure = state == QEventPoint::Released ? 0 : 1;
        // QPA consumes native screen pixels, including on scaled/offset displays.
        point.area = QHighDpi::toNativePixels(QRectF(global - QPointF(2, 2), QSizeF(4, 4)), m_window.data());
        point.normalPosition = QPointF((global.x() - screen.x()) / screen.width(),
                                       (global.y() - screen.y()) / screen.height());
        points.append(point);
    }
    QScopedValueRollback delivering(m_delivering, true);
    QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
        m_window, touchDevice(), points);
    setTouchPoints(m_count ? std::move(indicators) : QVariantList{});
}
bool DsQmlMouseTouch::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_window) return false;
    switch (event->type()) {
    case QEvent::WindowDeactivate:
    case QEvent::Hide:
    case QEvent::Close:
    case QEvent::UngrabMouse:
        if (!m_delivering) cancel();
        return false;
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        // Suppress Qt's fallback mouse events from unhandled injected touches.
        if (mouse->source() != Qt::MouseEventNotSynthesized)
            return m_delivering || m_count > 0;
        if (m_delivering) return false;
        const bool press = event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::MouseButtonDblClick;
        if (press && mouse->button() == Qt::LeftButton && !m_count) {
            m_eatRelease = false;
            if (!m_enabled || !(mouse->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) return false;
            m_count = mouse->modifiers() & Qt::ControlModifier ? 2 : 5;
            const qreal offset = mouse->modifiers() & Qt::ShiftModifier ? 80 : 40;
            m_pinchCenter = mouse->position() + QPointF(offset, offset);
            m_eatRelease = true;
            m_window->setMouseGrabEnabled(true);
            sendTouches(mouse->position(), QEventPoint::Pressed);
        } else if (event->type() == QEvent::MouseMove && m_count) {
            if (mouse->buttons() & Qt::LeftButton) sendTouches(mouse->position(), QEventPoint::Updated);
            else cancel();
        } else if (event->type() == QEvent::MouseButtonRelease && mouse->button() == Qt::LeftButton && m_eatRelease) {
            if (m_count) sendTouches(mouse->position(), QEventPoint::Released);
            m_eatRelease = false;
            if (m_window) m_window->setMouseGrabEnabled(false);
        } else return m_count > 0;
        mouse->accept();
        return true;
    }
    default: return false;
    }
}
} // namespace dsqt::ui

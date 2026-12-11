#pragma once
#include <QEventPoint>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace dsqt::ui {

// Converts modifier + left mouse gestures into window-level touch input.
class DsQmlMouseTouch : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(DsMouseTouch)
    Q_PROPERTY(QQuickWindow *window READ window WRITE setWindow NOTIFY windowChanged FINAL)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged FINAL)
    Q_PROPERTY(QVariantList touchPoints READ touchPoints NOTIFY touchPointsChanged FINAL)
public:
    explicit DsQmlMouseTouch(QObject *parent = nullptr);
    ~DsQmlMouseTouch() override;
    QQuickWindow *window() const { return m_window; }
    void setWindow(QQuickWindow *window);
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    // Active simulated contact positions in window/scene coordinates.
    QVariantList touchPoints() const { return m_touchPoints; }
    Q_INVOKABLE void cancel();
signals:
    void windowChanged();
    void enabledChanged();
    void touchPointsChanged();
protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
private:
    void sendTouches(const QPointF &position, QEventPoint::State state);
    void setTouchPoints(QVariantList points);
    QVariantList m_touchPoints;
    QPointer<QQuickWindow> m_window;
    QMetaObject::Connection m_destroyed;
    QPointF m_pinchCenter;
    int m_count = 0;
    bool m_enabled = true;
    bool m_delivering = false;
    bool m_eatRelease = false;
};
} // namespace dsqt::ui

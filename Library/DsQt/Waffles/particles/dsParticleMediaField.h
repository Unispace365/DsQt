#pragma once
#include <QQuickItem>
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// GPU-sampled image/video particles. Source textures stay on the scene-graph thread.
class DsParticleMediaField : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickItem *sourceItem READ sourceItem WRITE setSourceItem NOTIFY configurationChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY configurationChanged)
    Q_PROPERTY(bool video READ video WRITE setVideo NOTIFY configurationChanged)
    Q_PROPERTY(int particleCount READ particleCount WRITE setParticleCount NOTIFY configurationChanged)
    Q_PROPERTY(qreal particleSize READ particleSize WRITE setParticleSize NOTIFY configurationChanged)
    Q_PROPERTY(qreal flockStrength READ flockStrength WRITE setFlockStrength NOTIFY configurationChanged)
    Q_PROPERTY(qreal formationSeconds READ formationSeconds WRITE setFormationSeconds NOTIFY configurationChanged)
    Q_PROPERTY(qreal dissolveSeconds READ dissolveSeconds WRITE setDissolveSeconds NOTIFY configurationChanged)
    Q_PROPERTY(qreal solidOpacity READ solidOpacity NOTIFY frameAdvanced)
    Q_PROPERTY(Phase phase READ phase NOTIFY phaseChanged)
public:
    enum Phase { Flow, Forming, Formed, Dissolving };
    Q_ENUM(Phase)
    explicit DsParticleMediaField(QQuickItem *parent = nullptr);
    QQuickItem *sourceItem() const { return m_source; }
    void setSourceItem(QQuickItem *value);
    bool running() const { return m_running; }
    void setRunning(bool value);
    bool video() const { return m_video; }
    void setVideo(bool value);
    int particleCount() const { return m_count; }
    void setParticleCount(int value);
    qreal particleSize() const { return m_size; }
    void setParticleSize(qreal value);
    qreal flockStrength() const { return m_flock; }
    void setFlockStrength(qreal value);
    qreal formationSeconds() const { return m_formation; }
    void setFormationSeconds(qreal value);
    qreal dissolveSeconds() const { return m_dissolve; }
    void setDissolveSeconds(qreal value);
    qreal solidOpacity() const;
    Phase phase() const { return m_phase; }
    Q_INVOKABLE void form();
    Q_INVOKABLE qreal dissolve();
    Q_INVOKABLE void refresh() { update(); }
signals:
    void configurationChanged();
    void frameAdvanced();
    void phaseChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;
private:
    void syncClock();
    void tick();
    qreal progress() const;
    QPointer<QQuickItem> m_source;
    QTimer m_timer;
    QElapsedTimer m_clock;
    QMetaObject::Connection m_windowVisibility;
    bool m_running = true, m_video = false;
    int m_count = 135000;
    qreal m_size = .8, m_flock = 1, m_formation = 2.5, m_dissolve = 1.5;
    double m_time = 0, m_phaseTime = 0;
    qreal m_release = 1;
    Phase m_phase = Flow;
};

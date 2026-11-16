#pragma once

#include <QQuickItem>
#include <QColor>
#include <QFont>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <memory>

class DsFluidParticleField : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY configurationChanged)
    Q_PROPERTY(int particleCount READ particleCount WRITE setParticleCount NOTIFY configurationChanged)
    Q_PROPERTY(qreal particleSize READ particleSize WRITE setParticleSize NOTIFY configurationChanged)
    Q_PROPERTY(qreal flowSpeed READ flowSpeed WRITE setFlowSpeed NOTIFY configurationChanged)
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY configurationChanged)
    Q_PROPERTY(QStringList colors READ colors WRITE setColors NOTIFY configurationChanged)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY configurationChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY configurationChanged)
    Q_PROPERTY(qreal formationSeconds READ formationSeconds WRITE setFormationSeconds NOTIFY configurationChanged)
    Q_PROPERTY(qreal dissolveSeconds READ dissolveSeconds WRITE setDissolveSeconds NOTIFY configurationChanged)
    Q_PROPERTY(Phase phase READ phase NOTIFY phaseChanged)
    Q_PROPERTY(qreal elapsedSeconds READ elapsedSeconds NOTIFY frameAdvanced)
    Q_PROPERTY(QVariantList glyphCompletion READ glyphCompletion NOTIFY frameAdvanced)
    Q_PROPERTY(bool simulationHealthy READ simulationHealthy NOTIFY frameAdvanced)
public:
    enum Phase { Flow, Forming, Formed, Dissolving };
    Q_ENUM(Phase)
    explicit DsFluidParticleField(QQuickItem *parent = nullptr);
    ~DsFluidParticleField() override;
    bool running() const;
    void setRunning(bool value);
    int particleCount() const;
    void setParticleCount(int value);
    qreal particleSize() const;
    void setParticleSize(qreal value);
    qreal flowSpeed() const;
    void setFlowSpeed(qreal value);
    qreal brightness() const;
    void setBrightness(qreal value);
    QStringList colors() const;
    void setColors(const QStringList &value);
    QString text() const;
    void setText(const QString &value);
    QColor textColor() const;
    void setTextColor(const QColor &value);
    QFont font() const;
    void setFont(const QFont &value);
    qreal formationSeconds() const;
    void setFormationSeconds(qreal value);
    qreal dissolveSeconds() const;
    void setDissolveSeconds(qreal value);
    Phase phase() const;
    qreal elapsedSeconds() const;
    QVariantList glyphCompletion() const;
    bool simulationHealthy() const;
    Q_INVOKABLE void form();
    Q_INVOKABLE qreal dissolve();
signals:
    void configurationChanged();
    void textChanged();
    void phaseChanged();
    void frameAdvanced();
protected:
    QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &, const QRectF &) override;
private:
    struct State;
    std::unique_ptr<State> d;
    void syncClock();
    void tick();
    void prepareGlyphs();
};

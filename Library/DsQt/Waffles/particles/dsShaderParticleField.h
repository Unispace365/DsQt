#pragma once

#include <QQuickItem>
#include <QStringList>
#include <QFont>
#include <QColor>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>

class DsShaderParticleField : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY configurationChanged)
    Q_PROPERTY(int particleCount READ particleCount WRITE setParticleCount NOTIFY configurationChanged)
    Q_PROPERTY(qreal particleSize READ particleSize WRITE setParticleSize NOTIFY configurationChanged)
    Q_PROPERTY(qreal flowSpeed READ flowSpeed WRITE setFlowSpeed NOTIFY configurationChanged)
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY configurationChanged)
    Q_PROPERTY(QStringList colors READ colors WRITE setColors NOTIFY configurationChanged)
    Q_PROPERTY(qreal colorTransitionSeconds READ colorTransitionSeconds WRITE setColorTransitionSeconds NOTIFY configurationChanged)
    Q_PROPERTY(qreal depthStrength READ depthStrength WRITE setDepthStrength NOTIFY configurationChanged)
    Q_PROPERTY(qreal swarmScale READ swarmScale WRITE setSwarmScale NOTIFY configurationChanged)
    Q_PROPERTY(qreal particleDensity READ particleDensity WRITE setParticleDensity NOTIFY configurationChanged)
    Q_PROPERTY(qreal meanRecruitmentDistance READ meanRecruitmentDistance NOTIFY recruitmentChanged)
    Q_PROPERTY(int textParticleBudget READ textParticleBudget NOTIFY recruitmentChanged)
    Q_PROPERTY(int recruitedParticleCount READ recruitedParticleCount NOTIFY recruitmentChanged)
    Q_PROPERTY(qreal elapsedSeconds READ elapsedSeconds NOTIFY frameAdvanced)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY configurationChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY configurationChanged)
    Q_PROPERTY(qreal formationDelaySeconds READ formationDelaySeconds WRITE setFormationDelaySeconds NOTIFY configurationChanged)
    Q_PROPERTY(qreal formationSeconds READ formationSeconds WRITE setFormationSeconds NOTIFY configurationChanged)
    Q_PROPERTY(qreal dissolveSeconds READ dissolveSeconds WRITE setDissolveSeconds NOTIFY configurationChanged)
    Q_PROPERTY(bool solidFillEnabled READ solidFillEnabled WRITE setSolidFillEnabled NOTIFY configurationChanged)
    Q_PROPERTY(qreal solidFillStart READ solidFillStart WRITE setSolidFillStart NOTIFY configurationChanged)
    Q_PROPERTY(qreal solidFillEnd READ solidFillEnd WRITE setSolidFillEnd NOTIFY configurationChanged)
    Q_PROPERTY(Phase phase READ phase NOTIFY phaseChanged)
    Q_PROPERTY(QVariantList glyphCompletion READ glyphCompletion NOTIFY frameAdvanced)
    Q_PROPERTY(QVariantList glyphOpacity READ glyphOpacity NOTIFY frameAdvanced)
public:
    enum Phase { Flow, Forming, Formed, Dissolving };
    Q_ENUM(Phase)
    QString text() const;
    void setText(const QString &value);
    QFont font() const;
    void setFont(const QFont &value);
    QColor textColor() const;
    void setTextColor(const QColor &value);
    qreal formationDelaySeconds() const;
    void setFormationDelaySeconds(qreal value);
    Q_INVOKABLE QVariantMap setupStatistics() const;
    Q_INVOKABLE void clearSetupCaches();
    qreal formationSeconds() const;
    void setFormationSeconds(qreal value);
    qreal dissolveSeconds() const;
    void setDissolveSeconds(qreal value);
    bool solidFillEnabled() const;
    void setSolidFillEnabled(bool value);
    qreal solidFillStart() const;
    void setSolidFillStart(qreal value);
    qreal solidFillEnd() const;
    void setSolidFillEnd(qreal value);
    Phase phase() const;
    QVariantList glyphCompletion() const;
    QVariantList glyphOpacity() const;
    Q_INVOKABLE QVariantMap flowState() const;
    Q_INVOKABLE void restoreFlowState(const QVariantMap &state);
    Q_INVOKABLE void form();
    Q_INVOKABLE qreal dissolve();
    explicit DsShaderParticleField(QQuickItem *parent = nullptr);
    ~DsShaderParticleField() override;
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
    qreal colorTransitionSeconds() const;
    void setColorTransitionSeconds(qreal value);
    qreal depthStrength() const;
    void setDepthStrength(qreal value);
    qreal swarmScale() const;
    void setSwarmScale(qreal value);
    qreal elapsedSeconds() const;
    qreal particleDensity() const;
    void setParticleDensity(qreal value);
    int textParticleBudget() const;
    qreal meanRecruitmentDistance() const;
    int recruitedParticleCount() const;
signals:
    void textChanged();
    void phaseChanged();
    void configurationChanged();
    void frameAdvanced();
    void recruitmentChanged();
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

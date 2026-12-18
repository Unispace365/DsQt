#include "dsParticleMediaField.h"
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterialShader>
#include <QSGMaterial>
#include <QSGTextureProvider>
#include <QSGDynamicTexture>
#include <QVector4D>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
struct Vertex { float u, v, x, y, seed, depth; };
const QSGGeometry::AttributeSet &attributes() {
    static const QSGGeometry::Attribute a[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 2, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(2, 2, QSGGeometry::FloatType)};
    static const QSGGeometry::AttributeSet set = {3, sizeof(Vertex), a};
    return set;
}
class Material;
class Shader : public QSGMaterialShader {
public:
    Shader() {
        setShaderFileName(VertexStage, QStringLiteral(":/qt/qml/Dsqt/Waffles/shaders/particleMedia.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/qt/qml/Dsqt/Waffles/shaders/particleMedia.frag.qsb"));
    }
    bool updateUniformData(RenderState &, QSGMaterial *, QSGMaterial *) override;
    void updateSampledImage(RenderState &, int, QSGTexture **, QSGMaterial *, QSGMaterial *) override;
};
class Material : public QSGMaterial {
public:
    QVector4D scene, effect;
    QSGTexture *source = nullptr;
    Material() { setFlag(Blending); setFlag(RequiresFullMatrix); }
    QSGMaterialType *type() const override { static QSGMaterialType t; return &t; }
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override { return new Shader; }
    int compare(const QSGMaterial *other) const override { return this == other ? 0 : std::less<const QSGMaterial *>{}(this, other) ? -1 : 1; }
};
bool Shader::updateUniformData(RenderState &s, QSGMaterial *m, QSGMaterial *) {
    auto *material = static_cast<Material *>(m);
    auto *b = s.uniformData(); const auto matrix = s.combinedMatrix(); const float opacity = s.opacity();
    std::memcpy(b->data(), matrix.constData(), 64); std::memcpy(b->data()+64, &opacity, 4);
    std::memcpy(b->data()+80, &material->scene, 16); std::memcpy(b->data()+96, &material->effect, 16);
    return true;
}
void Shader::updateSampledImage(RenderState &s, int binding, QSGTexture **texture, QSGMaterial *m, QSGMaterial *) {
    if (binding == 1) {
        *texture = static_cast<Material *>(m)->source;
        if (*texture) (*texture)->commitTextureOperations(s.rhi(), s.resourceUpdateBatch());
    }
}
class Node : public QSGNode {
public:
    int count = 0;
    QSGTexture *texture = nullptr;
    Node() { setFlag(UsePreprocess); }
    void preprocess() override {
        if (auto *dynamic = dynamic_cast<QSGDynamicTexture *>(texture)) dynamic->updateTexture();
    }
};
float randomValue(quint32 value) {
    value ^= value >> 16; value *= 0x7feb352dU; value ^= value >> 15; value *= 0x846ca68bU; value ^= value >> 16;
    return float(value & 0xffffffU) / float(0x1000000U);
}
qreal bounded(qreal value, qreal lo, qreal hi, qreal fallback) { return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback; }
}

DsParticleMediaField::DsParticleMediaField(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents); m_timer.setInterval(16); m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &DsParticleMediaField::tick);
    connect(this, &QQuickItem::visibleChanged, this, &DsParticleMediaField::syncClock);
    connect(this, &QQuickItem::widthChanged, this, &DsParticleMediaField::syncClock);
    connect(this, &QQuickItem::heightChanged, this, &DsParticleMediaField::syncClock);
    connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow *window) {
        disconnect(m_windowVisibility);
        if (window) m_windowVisibility=connect(window, &QWindow::visibilityChanged, this, &DsParticleMediaField::syncClock);
        syncClock();
    });
    m_clock.start(); syncClock();
}
void DsParticleMediaField::syncClock() {
    const bool play=m_running && isVisible() && window() && window()->isVisible()
        && window()->visibility()!=QWindow::Minimized && width()>0 && height()>0;
    if(play && !m_timer.isActive()) { m_clock.restart(); m_timer.start(); }
    else if(!play) m_timer.stop();
}
void DsParticleMediaField::setSourceItem(QQuickItem *v) { if (m_source == v) return; m_source=v; update(); emit configurationChanged(); }
void DsParticleMediaField::setRunning(bool v) { if (m_running==v) return; m_running=v; syncClock(); update(); emit configurationChanged(); }
void DsParticleMediaField::setVideo(bool v) { if(m_video==v)return; m_video=v; update(); emit configurationChanged(); }
void DsParticleMediaField::setParticleCount(int v) { v=std::clamp(v,1,1000000); if(m_count==v)return; m_count=v; update(); emit configurationChanged(); }
void DsParticleMediaField::setParticleSize(qreal v) { v=bounded(v,.1,8,.8); if(qFuzzyCompare(m_size,v))return; m_size=v; update(); emit configurationChanged(); }
void DsParticleMediaField::setFlockStrength(qreal v) { v=bounded(v,0,1,1); if(qFuzzyCompare(m_flock,v))return; m_flock=v; update(); emit configurationChanged(); }
void DsParticleMediaField::setFormationSeconds(qreal v) { v=bounded(v,.05,60,2.5); if(qFuzzyCompare(m_formation,v))return; m_formation=v; emit configurationChanged(); }
void DsParticleMediaField::setDissolveSeconds(qreal v) { v=bounded(v,.05,30,1.5); if(qFuzzyCompare(m_dissolve,v))return; m_dissolve=v; emit configurationChanged(); }
qreal DsParticleMediaField::progress() const {
    if(m_phase==Flow)return 0;
    if(m_phase==Formed)return 1;
    if(m_phase==Dissolving)return m_release*(1-std::clamp(m_phaseTime/m_dissolve,0.,1.));
    return std::clamp(m_phaseTime/m_formation,0.,1.);
}
qreal DsParticleMediaField::solidOpacity() const { return m_video ? 0 : std::clamp((progress()-.75)*4,0.,1.); }
void DsParticleMediaField::form() { m_phase=Forming; m_phaseTime=0; m_clock.restart(); update(); emit phaseChanged(); emit frameAdvanced(); }
qreal DsParticleMediaField::dissolve() { if(m_phase==Dissolving)return std::max(0.,m_dissolve-m_phaseTime); m_release=progress(); m_phase=Dissolving; m_phaseTime=0; update(); emit phaseChanged(); return m_dissolve; }
void DsParticleMediaField::tick() {
    const double dt=std::min(m_clock.restart()/1000.,.1); m_time+=dt; m_phaseTime+=dt;
    if((m_phase==Forming && m_phaseTime>=m_formation) || (m_phase==Dissolving && m_phaseTime>=m_dissolve)) {
        m_phase=m_phase==Forming ? Formed : Flow; emit phaseChanged();
    }
    update(); emit frameAdvanced();
}
QSGNode *DsParticleMediaField::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    auto *provider=m_source && m_source->isTextureProvider() ? m_source->textureProvider() : nullptr;
    auto *texture=provider ? provider->texture() : nullptr;
    if(!texture || width()<=0 || height()<=0) { delete old; return nullptr; }
    auto *root=static_cast<Node *>(old);
    if(!root || root->count!=m_count) {
        delete root; root=new Node; root->count=m_count;
        const int columns=std::max(1,int(std::sqrt(m_count*16./9.))), rows=(m_count+columns-1)/columns;
        constexpr float corners[4][2]={{-1,-1},{1,-1},{-1,1},{1,1}};
        for(int first=0;first<m_count;first+=8192) {
            const int n=std::min(8192,m_count-first);
            auto *node=new QSGGeometryNode;
            auto *geometry=new QSGGeometry(attributes(),n*4,n*6,QSGGeometry::UnsignedShortType);
            geometry->setDrawingMode(QSGGeometry::DrawTriangles); geometry->setVertexDataPattern(QSGGeometry::StaticPattern);
            geometry->setIndexDataPattern(QSGGeometry::StaticPattern);
            auto *vertices=static_cast<Vertex *>(geometry->vertexData());
            auto *indices=geometry->indexDataAsUShort();
            for(int i=0;i<n;++i) {
                const int id=first+i; const float seed=randomValue(id), depth=randomValue(id+193);
                const float u=((id%columns)+.5f+(seed-.5f)*.3f)/columns;
                const float v=((id/columns)+.5f+(depth-.5f)*.3f)/rows;
                for(int k=0;k<4;++k) vertices[i*4+k]={u,v,corners[k][0],corners[k][1],seed,depth};
                const quint16 firstVertex=quint16(i*4);
                constexpr quint16 order[6]={0,1,2,2,1,3};
                for(int k=0;k<6;++k) indices[i*6+k]=firstVertex+order[k];
            }
            node->setGeometry(geometry); node->setFlag(QSGNode::OwnsGeometry);
            node->setMaterial(new Material); node->setFlag(QSGNode::OwnsMaterial); root->appendChildNode(node);
        }
    }
    root->texture=texture;
    for(auto *n=root->firstChild();n;n=n->nextSibling()) {
        auto *node=static_cast<QSGGeometryNode *>(n); auto *m=static_cast<Material *>(node->material());
        m->source=texture; m->scene=QVector4D(width(),height(),m_time,m_size*width()/616.);
        m->effect=QVector4D(m_flock,progress(),m_video?1:0,solidOpacity()); node->markDirty(QSGNode::DirtyMaterial);
    }
    return root;
}

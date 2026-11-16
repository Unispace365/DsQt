#include "dsShaderParticleField.h"

#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QGlyphRun>
#include <QTextLayout>
#include <QRawFont>
#include <QPainter>
#include <QPainterPath>
#include <QMap>
#include <QRandomGenerator>
#include <QSGOpacityNode>
#include <QSGSimpleTextureNode>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGTexture>
#include <QTimer>
#include <QVector4D>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <random>

namespace {
float ease(float value) {
    value = std::clamp(value, 0.f, 1.f);
    return value * value * (3.f - 2.f * value);
}
struct Glyph {
    QRectF rect;
    QImage image;
    QList<QPointF> targets;
    float start = 0, end = 1;
};
struct Vertex { float x, y, u, v, depth, light, cx, cy, tx, ty, start, end; };
const QSGGeometry::AttributeSet &attributes() {
    static const QSGGeometry::Attribute values[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 4, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(2, 2, QSGGeometry::FloatType),
        QSGGeometry::Attribute::create(3, 4, QSGGeometry::FloatType)
    };
    static const QSGGeometry::AttributeSet set = {4, sizeof(Vertex), values};
    return set;
}
class ParticleMaterial;
class ParticleShader : public QSGMaterialShader {
public:
    ParticleShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/qt/qml/Dsqt/Waffles/shaders/particleField.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/qt/qml/Dsqt/Waffles/shaders/particleField.frag.qsb"));
    }
    bool updateUniformData(RenderState &, QSGMaterial *, QSGMaterial *) override;
    void updateSampledImage(RenderState &, int, QSGTexture **, QSGMaterial *, QSGMaterial *) override;
};
class ParticleMaterial : public QSGMaterial {
public:
    QVector4D scene, appearance, swarm, formation, textColor;
    QSGTexture *palette = nullptr;
    ParticleMaterial() { setFlag(Blending); setFlag(RequiresFullMatrix); }
    QSGMaterialType *type() const override { static QSGMaterialType type; return &type; }
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override { return new ParticleShader; }
    int compare(const QSGMaterial *other) const override {
        if (this == other) return 0;
        return std::less<const QSGMaterial *>{}(this, other) ? -1 : 1;
    }
};
bool ParticleShader::updateUniformData(RenderState &state, QSGMaterial *material, QSGMaterial *) {
    auto *m = static_cast<ParticleMaterial *>(material);
    auto *buffer = state.uniformData();
    const auto matrix = state.combinedMatrix();
    const float opacity = state.opacity();
    // std140: mat4 at 0, float at 64, then aligned vec4s at 80 through 144.
    std::memcpy(buffer->data(), matrix.constData(), 64);
    std::memcpy(buffer->data() + 64, &opacity, 4);
    std::memcpy(buffer->data() + 80, &m->scene, 16);
    std::memcpy(buffer->data() + 96, &m->appearance, 16);
    std::memcpy(buffer->data() + 112, &m->swarm, 16);
    std::memcpy(buffer->data() + 128, &m->formation, 16);
    std::memcpy(buffer->data() + 144, &m->textColor, 16);
    return true;
}
void ParticleShader::updateSampledImage(RenderState &state, int binding, QSGTexture **texture,
                                      QSGMaterial *material, QSGMaterial *) {
    if (binding == 1) {
        *texture = static_cast<ParticleMaterial *>(material)->palette;
        (*texture)->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
    }
}
struct FieldNode : QSGNode {
    QList<QSGGeometryNode *> batches;
    QList<QSGOpacityNode *> glyphs;
    int glyphRevision = -1;
    std::unique_ptr<QSGTexture> palette;
    int revision = -1, paletteRevision = -1;
};
}

struct DsShaderParticleField::State {
    bool running = true;
    int count = 450000, revision = 0, paletteRevision = 0;
    qreal size = 1.2, speed = .5, brightness = 1, transition = 8, depth = 1.35, scale = 1.15;
    qreal elapsed = 0, motion = 0;
    QStringList colors = {QStringLiteral("#ffffff")};
    QString text;
    QFont font;
    QColor textColor = Qt::white;
    qreal formation = 4, dissolution = 1.5, phaseElapsed = 0;
    float dissolveAt = 0;
    Phase phase = Flow;
    bool textDirty = false;
    int glyphRevision = 0;
    QList<Glyph> glyphs;
    std::mt19937 glyphRandom{QRandomGenerator::global()->generate()};
    float random() { return std::generate_canonical<float, 24>(glyphRandom); }
    float completion(const Glyph &g) const {
        if (phase == Flow) return 0;
        if (phase == Formed) return 1;
        const float time = phase == Dissolving ? dissolveAt : float(phaseElapsed / formation);
        const float progress = ease((time - g.start) / (g.end - g.start));
        return phase == Dissolving ? progress * (1 - ease(float(phaseElapsed / dissolution))) : progress;
    }
    float fill(const Glyph &g) const {
        if (phase == Dissolving) {
            const float progress = ease((dissolveAt - g.start) / (g.end - g.start));
            return ease((progress - .75f) / .25f) * (1 - ease(float(phaseElapsed / dissolution) * 4));
        }
        return ease((completion(g) - .75f) / .25f);
    }
    QTimer timer;
    QElapsedTimer clock;
    QMetaObject::Connection visibilityConnection;
};

DsShaderParticleField::DsShaderParticleField(QQuickItem *parent)
    : QQuickItem(parent), d(std::make_unique<State>()) {
    d->font.setFamily(QStringLiteral("Roboto"));
    d->font.setPixelSize(320);
    d->font.setWeight(QFont::Bold);
    setFlag(ItemHasContents);
    setAcceptedMouseButtons(Qt::NoButton);
    d->timer.setInterval(16);
    d->timer.setTimerType(Qt::PreciseTimer);
    connect(&d->timer, &QTimer::timeout, this, &DsShaderParticleField::tick);
    connect(this, &QQuickItem::visibleChanged, this, &DsShaderParticleField::syncClock);
    connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow *w) {
        disconnect(d->visibilityConnection);
        if (w) d->visibilityConnection = connect(w, &QWindow::visibilityChanged, this, [this] { syncClock(); });
        d->textDirty = !d->text.isEmpty();
        prepareGlyphs();
        syncClock();
    });
}
DsShaderParticleField::~DsShaderParticleField() {
    disconnect(this, nullptr, this, nullptr);
    disconnect(d->visibilityConnection);
    d->timer.stop();
}
bool DsShaderParticleField::running() const { return d->running; }
void DsShaderParticleField::setRunning(bool value) {
    if (d->running == value) return;
    d->running = value; syncClock(); emit configurationChanged();
}
int DsShaderParticleField::particleCount() const { return d->count; }
void DsShaderParticleField::setParticleCount(int value) {
    value = std::clamp(value, 100, 1000000);
    if (d->count == value) return;
    d->count = value; ++d->revision; update(); emit configurationChanged();
}
#define REAL_PROPERTY(Name, name, member, low, high) \
qreal DsShaderParticleField::name() const { return d->member; } \
void DsShaderParticleField::set##Name(qreal value) { \
    if (!std::isfinite(value)) return; \
    value = std::clamp(value, qreal(low), qreal(high)); \
    if (qFuzzyCompare(d->member, value)) return; \
    d->member = value; update(); emit configurationChanged(); \
}
REAL_PROPERTY(ParticleSize, particleSize, size, .3, 8)
REAL_PROPERTY(FlowSpeed, flowSpeed, speed, 0, 4)
REAL_PROPERTY(Brightness, brightness, brightness, 0, 3)
REAL_PROPERTY(ColorTransitionSeconds, colorTransitionSeconds, transition, .05, 3600)
REAL_PROPERTY(DepthStrength, depthStrength, depth, 0, 2)
REAL_PROPERTY(SwarmScale, swarmScale, scale, .25, 2.5)
REAL_PROPERTY(FormationSeconds, formationSeconds, formation, .05, 300)
REAL_PROPERTY(DissolveSeconds, dissolveSeconds, dissolution, .05, 60)
#undef REAL_PROPERTY
QStringList DsShaderParticleField::colors() const { return d->colors; }
void DsShaderParticleField::setColors(const QStringList &values) {
    QStringList valid;
    for (const auto &value : values) {
        const QColor color(value);
        if (color.isValid() && color.alpha() > 0) valid.append(value);
    }
    if (valid.isEmpty()) valid.append(QStringLiteral("#ffffff"));
    if (d->colors == valid) return;
    d->colors = valid; ++d->paletteRevision; update(); emit configurationChanged();
}
QString DsShaderParticleField::text() const { return d->text; }
void DsShaderParticleField::setText(const QString &value) {
    if (d->text == value) return;
    d->text = value; d->textDirty = true; prepareGlyphs(); update(); emit textChanged();
}
QFont DsShaderParticleField::font() const { return d->font; }
void DsShaderParticleField::setFont(const QFont &value) {
    if (d->font == value) return;
    d->font = value; d->textDirty = true; prepareGlyphs(); update(); emit configurationChanged();
}
QColor DsShaderParticleField::textColor() const { return d->textColor; }
void DsShaderParticleField::setTextColor(const QColor &value) {
    if (!value.isValid() || d->textColor == value) return;
    d->textColor = value; d->textDirty = true; prepareGlyphs(); update(); emit configurationChanged();
}
DsShaderParticleField::Phase DsShaderParticleField::phase() const { return d->phase; }
QVariantList DsShaderParticleField::glyphCompletion() const {
    QVariantList result;
    for (const auto &g : d->glyphs) result << d->completion(g);
    return result;
}
QVariantList DsShaderParticleField::glyphOpacity() const {
    QVariantList result;
    for (const auto &g : d->glyphs) result << d->fill(g);
    return result;
}
void DsShaderParticleField::form() {
    d->phase = Forming; d->phaseElapsed = 0; d->textDirty = true;
    prepareGlyphs(); syncClock(); update(); emit phaseChanged(); emit frameAdvanced();
}
qreal DsShaderParticleField::dissolve() {
    if (d->phase == Flow) return 0;
    if (d->phase == Dissolving) return std::max(qreal(0), d->dissolution - d->phaseElapsed);
    d->dissolveAt = d->phase == Formed ? 1.f : float(d->phaseElapsed / d->formation);
    d->phaseElapsed = 0; d->phase = Dissolving;
    syncClock(); update(); emit phaseChanged(); emit frameAdvanced();
    return d->dissolution;
}
void DsShaderParticleField::prepareGlyphs() {
    if (!d->textDirty || width() <= 0 || height() <= 0) return;
    d->textDirty = false;
    d->glyphs.clear(); ++d->glyphRevision; ++d->revision;
    if (d->text.trimmed().isEmpty()) return;
    QFont font = d->font;
    int lo = 4, hi = font.pixelSize() > 0 ? font.pixelSize() : 320;
    const qreal maxWidth = width() * .86, maxHeight = height() * .72;
    auto layout = std::make_unique<QTextLayout>();
    auto arrange = [&](int pixels) {
        font.setPixelSize(pixels); layout = std::make_unique<QTextLayout>(d->text, font);
        QTextOption option; option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        option.setAlignment(Qt::AlignHCenter); layout->setTextOption(option);
        layout->beginLayout(); qreal y = 0;
        while (true) {
            auto line = layout->createLine(); if (!line.isValid()) break;
            line.setLineWidth(maxWidth); line.setPosition({0, y}); y += line.height();
        }
        layout->endLayout(); return y;
    };
    while (lo < hi) {
        const int mid = (lo + hi + 1) / 2;
        if (arrange(mid) <= maxHeight) lo = mid; else hi = mid - 1;
    }
    const qreal textHeight = arrange(lo);
    const QPointF origin((width() - maxWidth) / 2, (height() - textHeight) / 2);
    QMap<qsizetype, QPainterPath> clusters;
    for (const auto &run : layout->glyphRuns(-1, -1, QTextLayout::RetrieveGlyphIndexes
            | QTextLayout::RetrieveGlyphPositions | QTextLayout::RetrieveStringIndexes)) {
        const auto indexes = run.glyphIndexes(); const auto positions = run.positions();
        const auto strings = run.stringIndexes();
        for (qsizetype i = 0; i < indexes.size(); ++i) {
            const auto path = run.rawFont().pathForGlyph(indexes[i]).translated(positions[i] + origin);
            if (!path.isEmpty()) {
                auto &cluster = clusters[strings.isEmpty() ? i : strings[i]];
                // Font outlines use non-zero winding: overlapping strokes must remain filled.
                cluster.setFillRule(Qt::WindingFill);
                cluster.addPath(path);
            }
        }
    }
    const qreal dpi = window() ? window()->devicePixelRatio() : 1;
    for (const auto &path : clusters) {
        Glyph g; g.rect = path.boundingRect().adjusted(-1, -1, 1, 1);
        g.image = QImage(QSize(std::max(1, int(std::ceil(g.rect.width() * dpi))),
                              std::max(1, int(std::ceil(g.rect.height() * dpi)))), QImage::Format_ARGB32_Premultiplied);
        g.image.fill(Qt::transparent);
        QPainter painter(&g.image); painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(dpi, dpi); painter.translate(-g.rect.topLeft()); painter.fillPath(path, d->textColor); painter.end();
        // Every glyph uses the same [0, 1] interval, forming and fading as one message.
        // Sample a bounded cloud once per glyph, rather than run path tests for every particle.
        for (int i = 0; i < 1024; ++i) {
            for (int attempt = 0; attempt < 150; ++attempt) {
                const QPointF point = g.rect.topLeft() + QPointF(d->random() * g.rect.width(), d->random() * g.rect.height());
                if (path.contains(point)) { g.targets << QPointF(point.x() / width(), point.y() / height()); break; }
            }
        }
        d->glyphs << std::move(g);
    }
}
qreal DsShaderParticleField::elapsedSeconds() const { return d->elapsed; }
void DsShaderParticleField::syncClock() {
    const bool play = d->running && isVisible() && window() && window()->isVisible()
        && window()->visibility() != QWindow::Minimized && width() > 0 && height() > 0;
    if (play && !d->timer.isActive()) { d->clock.start(); d->timer.start(); }
    else if (!play) d->timer.stop();
}
void DsShaderParticleField::geometryChange(const QRectF &now, const QRectF &old) {
    QQuickItem::geometryChange(now, old);
    if (now.size() != old.size()) {
        ++d->revision; d->textDirty = !d->text.isEmpty(); prepareGlyphs(); syncClock(); update();
    }
}
void DsShaderParticleField::tick() {
    const qreal dt = std::clamp(d->clock.nsecsElapsed() / 1.e9, 0., .1);
    d->clock.restart(); d->elapsed += dt; d->motion += dt * d->speed;
    prepareGlyphs();
    if (d->phase == Forming || d->phase == Dissolving) {
        d->phaseElapsed += dt;
        if (d->phase == Forming && d->phaseElapsed >= d->formation) {
            d->phaseElapsed = d->formation; d->phase = Formed; emit phaseChanged();
        } else if (d->phase == Dissolving && d->phaseElapsed >= d->dissolution) {
            d->phase = Flow; emit phaseChanged();
        }
    }
    update(); emit frameAdvanced();
}
QSGNode *DsShaderParticleField::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    auto *root = static_cast<FieldNode *>(old);
    if (!window() || width() <= 0 || height() <= 0) return root;
    // Software cannot draw the custom particle material, but can still display the solid text.
    const bool software = window()->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
    if (software && d->glyphs.isEmpty()) { delete root; return nullptr; }
    if (!root) root = new FieldNode;
    if (!software && root->paletteRevision != d->paletteRevision) {
        QImage image(d->colors.size(), 1, QImage::Format_RGBA8888_Premultiplied);
        for (qsizetype i = 0; i < d->colors.size(); ++i) image.setPixelColor(i, 0, QColor(d->colors[i]));
        root->palette.reset(window()->createTextureFromImage(image));
        root->palette->setFiltering(QSGTexture::Nearest);
        root->paletteRevision = d->paletteRevision;
    }
    if (!software && root->revision != d->revision) {
        for (auto *batch : root->batches) { root->removeChildNode(batch); delete batch; }
        root->batches.clear();
        std::mt19937 random(0x5a17f10u);
        std::mt19937 targetRandom(0x71a2c8u);
        auto targetUnit = [&] { return std::generate_canonical<float, 24>(targetRandom); };
        auto unit = [&] { return std::generate_canonical<float, 24>(random); };
        constexpr float corners[4][2] = {{-1,-1},{1,-1},{-1,1},{1,1}};
        constexpr quint16 quadIndices[6] = {0,1,2,2,1,3};
        constexpr int batchSize = 8000; // Each static buffer stays below 65536 vertices.
        for (int begin = 0; begin < d->count; begin += batchSize) {
            const int count = std::min(batchSize, d->count - begin);
            auto *batch = new QSGGeometryNode;
            auto *geometry = new QSGGeometry(attributes(), count * 4, count * 6, QSGGeometry::UnsignedShortType);
            geometry->setDrawingMode(QSGGeometry::DrawTriangles);
            geometry->setVertexDataPattern(QSGGeometry::StaticPattern);
            geometry->setIndexDataPattern(QSGGeometry::StaticPattern);
            auto *indices = geometry->indexDataAsUShort();
            auto *vertices = static_cast<Vertex *>(geometry->vertexData());
            for (int i = 0; i < count; ++i) {
                // A connected, uniformly populated volume; the shader gathers it into currents.
                float u, v, depth;
                // Importance-sample connected periodic currents, retaining a populated background.
                for (int attempt = 0;; ++attempt) {
                    u = unit() * 2.f - 1.f; v = unit() * 2.f - 1.f; depth = unit() * 2.f - 1.f;
                    const float signal = std::sin(6.283185307f * u + .9f * std::sin(3.141592654f * v))
                        + .45f * std::sin(6.283185307f * v + .4f * std::cos(3.141592654f * depth));
                    const float density = .08f + .92f * std::exp(-signal * signal * 7.f);
                    if (unit() < density || attempt == 15) break;
                }
                for (quint16 index : quadIndices) *indices++ = quint16(i * 4 + index);
                const float light = .35f + .65f * unit();
                QPointF target; float start = -1, endTime = -1;
                if (!d->glyphs.isEmpty() && targetUnit() >= .23f) {
                    const auto &g = d->glyphs[int(targetUnit() * d->glyphs.size())];
                    if (!g.targets.isEmpty()) {
                        target = g.targets[int(targetUnit() * g.targets.size())]; start = g.start; endTime = g.end;
                    }
                }
                for (const auto &corner : corners) {
                    // Overscan bounds include all shader-displaced particles.
                    *vertices++ = {float((.5f + u * .9f) * width()), float((.5f + v * .9f) * height()),
                                   u, v, depth, light, corner[0], corner[1], float(target.x()), float(target.y()), start, endTime};
                }
            }
            geometry->markVertexDataDirty(); geometry->markIndexDataDirty();
            batch->setGeometry(geometry); batch->setFlag(QSGNode::OwnsGeometry);
            batch->setMaterial(new ParticleMaterial); batch->setFlag(QSGNode::OwnsMaterial);
            root->appendChildNode(batch); root->batches.append(batch);
        }
        root->revision = d->revision;
    }
    if (root->glyphRevision != d->glyphRevision) {
        for (auto *glyph : root->glyphs) { root->removeChildNode(glyph); delete glyph; }
        root->glyphs.clear();
        for (const auto &g : d->glyphs) {
            auto *opacity = new QSGOpacityNode;
            auto *texture = new QSGSimpleTextureNode;
            texture->setTexture(window()->createTextureFromImage(g.image));
            texture->setOwnsTexture(true); texture->setFiltering(QSGTexture::Linear); texture->setRect(g.rect);
            opacity->appendChildNode(texture); root->appendChildNode(opacity); root->glyphs << opacity;
        }
        root->glyphRevision = d->glyphRevision;
    }
    for (qsizetype i = 0; i < root->glyphs.size(); ++i) root->glyphs[i]->setOpacity(d->fill(d->glyphs[i]));
    for (auto *batch : root->batches) {
        auto *material = static_cast<ParticleMaterial *>(batch->material());
        // Shared period of the shader harmonics; retain float precision during long runs.
        material->scene = {float(width()), float(height()), float(std::fmod(d->motion, 1256.6370614359173)), float(d->size)};
        material->appearance = {float(d->brightness), float(std::fmod(d->elapsed / d->transition, d->colors.size())),
                                float(d->colors.size()), 0};
        material->swarm = {float(d->depth), float(d->scale), 0, 0};
        material->formation = {float(d->phaseElapsed / d->formation), float(d->phase),
                               float(d->phaseElapsed / d->dissolution), d->dissolveAt};
        material->textColor = {float(d->textColor.redF()), float(d->textColor.greenF()),
                               float(d->textColor.blueF()), float(d->textColor.alphaF())};
        material->palette = root->palette.get();
        batch->markDirty(QSGNode::DirtyMaterial);
    }
    return root;
}

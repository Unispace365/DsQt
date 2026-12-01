#include "dsFluidParticleField.h"

#include <QElapsedTimer>
#include <QGlyphRun>
#include <QImage>
#include <QMap>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QRawFont>
#include <QSGGeometryNode>
#include <QSGOpacityNode>
#include <QSGSimpleTextureNode>
#include <QSGVertexColorMaterial>
#include <QTextLayout>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <vector>

namespace {
float particleEase(float x) { x = std::clamp(x, 0.f, 1.f); return x*x*(3.f-2.f*x); }
float wrap(float x) { return x - std::floor(x); }
struct Particle { QPointF flow, target, shown; int glyph = -1; float light = 1; };
struct Glyph {
    QPainterPath path;
    QRectF rect;
    QImage image;
    float start = 0, end = 1, progress = 0, fill = 0;
};
struct FieldNode : QSGNode {
    QList<QSGGeometryNode *> batches;
    QList<QSGOpacityNode *> glyphs;
    int revision = -1;
};

// Periodic, semi-Lagrangian velocity advection followed by pressure projection.
// Tracers sample this solved velocity field; there is no per-particle QML/JS work.
struct Fluid {
    static constexpr int W=96, H=64, N=W*H;
    std::vector<float> u=std::vector<float>(N), v=std::vector<float>(N);
    std::vector<float> a=std::vector<float>(N), b=std::vector<float>(N);
    std::vector<float> p=std::vector<float>(N), q=std::vector<float>(N), div=std::vector<float>(N);
    float time=0, aspect=1;
    int at(int x, int y) const { return ((y%H+H)%H)*W + (x%W+W)%W; }
    float sample(const std::vector<float> &f, float x, float y) const {
        x=wrap(x)*W; y=wrap(y)*H;
        const int ix=int(x), iy=int(y); const float fx=x-ix, fy=y-iy;
        return std::lerp(std::lerp(f[at(ix,iy)],f[at(ix+1,iy)],fx),
                         std::lerp(f[at(ix,iy+1)],f[at(ix+1,iy+1)],fx),fy);
    }
    QPointF velocity(QPointF x) const {
        return {sample(u,float(x.x()),float(x.y())),sample(v,float(x.x()),float(x.y()))};
    }
    void step(float dt) {
        time+=dt;
        const float dx=aspect/W, dy=1.f/H, idx2=1/(dx*dx), idy2=1/(dy*dy);
        for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
            const int i=at(x,y);
            float fx=0,fy=0;
            for(int k=0;k<7;++k) {
                const float cx=wrap(.137f*k+.12f*std::sin(time*.13f+k*2.1f));
                const float cy=wrap(.239f*k+.13f*std::cos(time*.11f+k*1.7f));
                float rx=float(x)/W-cx, ry=float(y)/H-cy;
                rx-=std::round(rx); ry-=std::round(ry); rx*=aspect;
                const float force=std::exp(-(rx*rx+ry*ry)*24.f)*(k%2?1.f:-1.f)*.8f;
                fx-=ry*force; fy+=rx*force;
            }
            u[i]=(u[i]+dt*fx/aspect)*std::exp(-dt*.08f);
            v[i]=(v[i]+dt*fy)*std::exp(-dt*.08f);
        }
        a=u; b=v;
        for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
            const int i=at(x,y);
            const float px=float(x)/W-a[i]*dt, py=float(y)/H-b[i]*dt;
            u[i]=sample(a,px,py); v[i]=sample(b,px,py);
        }
        std::fill(p.begin(),p.end(),0.f);
        for(int y=0;y<H;++y) for(int x=0;x<W;++x)
            div[at(x,y)]=(u[at(x+1,y)]-u[at(x-1,y)])*aspect/(2*dx)
                        +(v[at(x,y+1)]-v[at(x,y-1)])/(2*dy);
        for(int iteration=0;iteration<16;++iteration) {
            for(int y=0;y<H;++y) for(int x=0;x<W;++x)
                q[at(x,y)]=((p[at(x-1,y)]+p[at(x+1,y)])*idx2
                           +(p[at(x,y-1)]+p[at(x,y+1)])*idy2-div[at(x,y)])/(2*(idx2+idy2));
            p.swap(q);
        }
        for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
            const int i=at(x,y);
            u[i]-=(p[at(x+1,y)]-p[at(x-1,y)])/(2*dx*aspect);
            v[i]-=(p[at(x,y+1)]-p[at(x,y-1)])/(2*dy);
        }
    }
};
}

struct DsFluidParticleField::State {
    bool running=true, dirty=true, healthy=true, newSequence=true;
    int count=36000, revision=0;
    qreal size=1.6, speed=1, brightness=.85, formation=4, dissolution=1.5, elapsed=0;
    QStringList colors={"#ffffff"};
    QList<QColor> palette={QColor(Qt::white)};
    QString text;
    QColor textColor=Qt::white;
    QFont font;
    Phase phase=Flow;
    QTimer timer;
    QElapsedTimer clock;
    QMetaObject::Connection visibilityConnection;
    std::mt19937 rng{QRandomGenerator::global()->generate()};
    Fluid fluid;
    std::vector<Particle> particles;
    QList<Glyph> glyphs;
    float random() { return std::generate_canonical<float,24>(rng); }
    float completion(const Glyph &g) const {
        if(phase==Flow) return 0;
        if(phase==Formed) return 1;
        if(phase==Dissolving) return g.progress;
        return particleEase((float(elapsed/formation)-g.start)/(g.end-g.start));
    }
    void seed() {
        particles.resize(count);
        for(auto &p:particles) {
            const float x=random(), lane=float(int(random()*8));
            const float y=random()<.22f?random():wrap(lane/8+.14f*std::sin(x*10+lane)
                +.075f*std::cos(x*19-lane)+(random()-.5f)*.025f);
            p.flow={x,y}; p.shown=p.flow; p.light=.35f+.65f*random(); p.glyph=-1;
        }
        dirty=true;
    }
};

DsFluidParticleField::DsFluidParticleField(QQuickItem *parent):QQuickItem(parent),d(std::make_unique<State>()) {
    setFlag(ItemHasContents,true);
    setAcceptedMouseButtons(Qt::NoButton);
    d->font.setFamily(QStringLiteral("Roboto"));
    d->font.setPixelSize(320);
    d->font.setWeight(QFont::Bold);
    d->timer.setInterval(33);
    d->timer.setTimerType(Qt::PreciseTimer);
    connect(&d->timer,&QTimer::timeout,this,&DsFluidParticleField::tick);
    connect(this,&QQuickItem::visibleChanged,this,&DsFluidParticleField::syncClock);
    connect(this,&QQuickItem::windowChanged,this,[this](QQuickWindow *w){
        disconnect(d->visibilityConnection);
        if(w) d->visibilityConnection=connect(w,&QWindow::visibilityChanged,this,[this]{syncClock();});
        d->dirty=true;
        syncClock();
    });
    d->seed();
}
DsFluidParticleField::~DsFluidParticleField() {
    // QQuickItem can emit window/visibility changes from its base destructor.
    disconnect(this, nullptr, this, nullptr);
    disconnect(d->visibilityConnection);
    d->timer.stop();
}
bool DsFluidParticleField::running() const {return d->running;}
void DsFluidParticleField::setRunning(bool v) {if(d->running==v)return;d->running=v;syncClock();emit configurationChanged();}
int DsFluidParticleField::particleCount() const {return d->count;}
void DsFluidParticleField::setParticleCount(int v) {v=std::clamp(v,100,120000);if(d->count==v)return;d->count=v;d->seed();update();emit configurationChanged();}
#define REAL_PROPERTY(Name,name,member,low,high) \
qreal DsFluidParticleField::name() const{return d->member;} \
void DsFluidParticleField::set##Name(qreal v){if(!std::isfinite(v))return;v=std::clamp(v,qreal(low),qreal(high));if(qFuzzyCompare(d->member,v))return;d->member=v;update();emit configurationChanged();}
REAL_PROPERTY(ParticleSize,particleSize,size,.3,8)
REAL_PROPERTY(FlowSpeed,flowSpeed,speed,0,4)
REAL_PROPERTY(Brightness,brightness,brightness,0,3)
REAL_PROPERTY(FormationSeconds,formationSeconds,formation,.05,300)
REAL_PROPERTY(DissolveSeconds,dissolveSeconds,dissolution,.05,60)
#undef REAL_PROPERTY
QStringList DsFluidParticleField::colors() const{return d->colors;}
void DsFluidParticleField::setColors(const QStringList &values) {
    QList<QColor> palette; QStringList valid;
    for(const auto &s:values) {QColor c(s);if(c.isValid()&&c.alpha()>0){palette<<c;valid<<s;}}
    if(palette.isEmpty()){palette<<QColor(Qt::white);valid<<QStringLiteral("#ffffff");}
    if(d->colors==valid)return;
    d->colors=valid;d->palette=palette;update();emit configurationChanged();
}
QString DsFluidParticleField::text() const{return d->text;}
void DsFluidParticleField::setText(const QString &v){if(d->text==v)return;d->text=v;d->dirty=true;update();emit textChanged();}
QColor DsFluidParticleField::textColor() const{return d->textColor;}
void DsFluidParticleField::setTextColor(const QColor &v){if(!v.isValid()||d->textColor==v)return;d->textColor=v;d->dirty=true;update();emit configurationChanged();}
QFont DsFluidParticleField::font() const{return d->font;}
void DsFluidParticleField::setFont(const QFont &v){if(d->font==v)return;d->font=v;d->dirty=true;update();emit configurationChanged();}
DsFluidParticleField::Phase DsFluidParticleField::phase() const{return d->phase;}
qreal DsFluidParticleField::elapsedSeconds() const{return d->elapsed;}
bool DsFluidParticleField::simulationHealthy() const{return d->healthy;}
QVariantList DsFluidParticleField::glyphCompletion() const {
    QVariantList values;for(const auto &g:d->glyphs)values<<d->completion(g);return values;
}
void DsFluidParticleField::syncClock() {
    const bool play=d->running&&isVisible()&&window()&&window()->isVisible()
        &&window()->visibility()!=QWindow::Minimized&&width()>0&&height()>0;
    if(play&&!d->timer.isActive()){d->clock.start();d->timer.start();}
    else if(!play)d->timer.stop();
}
void DsFluidParticleField::geometryChange(const QRectF &now,const QRectF &old) {
    QQuickItem::geometryChange(now,old);
    if(now.size()!=old.size()){d->dirty=true;if(!d->timer.isActive())prepareGlyphs();update();syncClock();}
}
void DsFluidParticleField::form() {
    d->phase=Forming;d->elapsed=0;d->dirty=true;d->newSequence=true;
    prepareGlyphs();syncClock();update();emit phaseChanged();emit frameAdvanced();
}
qreal DsFluidParticleField::dissolve() {
    if(d->phase==Flow)return 0;
    if(d->phase==Dissolving)return std::max(qreal(0),d->dissolution-d->elapsed);
    for(auto &g:d->glyphs){g.progress=d->completion(g);}
    for(auto &p:d->particles)p.flow=p.shown;
    d->elapsed=0;d->phase=Dissolving;
    syncClock();update();emit phaseChanged();return d->dissolution;
}
void DsFluidParticleField::prepareGlyphs() {
    if(!d->dirty||width()<=0||height()<=0)return;
    d->dirty=false;const auto previous=std::move(d->glyphs);d->glyphs.clear();++d->revision;
    for(auto &p:d->particles)p.glyph=-1;
    if(d->text.trimmed().isEmpty())return;
    QFont font=d->font;
    int lo=4,hi=font.pixelSize()>0?font.pixelSize():320;
    const qreal maxWidth=width()*.86,maxHeight=height()*.72;
    auto layout=std::make_unique<QTextLayout>();
    auto arrange=[&](int pixels) {
        font.setPixelSize(pixels);layout=std::make_unique<QTextLayout>(d->text,font);
        QTextOption option;option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        option.setAlignment(Qt::AlignHCenter);layout->setTextOption(option);
        layout->beginLayout();qreal y=0;
        while(true){auto line=layout->createLine();if(!line.isValid())break;
            line.setLineWidth(maxWidth);line.setPosition({0,y});y+=line.height();}
        layout->endLayout();return y;
    };
    while(lo<hi){const int mid=(lo+hi+1)/2;if(arrange(mid)<=maxHeight)lo=mid;else hi=mid-1;}
    const qreal textHeight=arrange(lo);
    const QPointF origin((width()-maxWidth)/2,(height()-textHeight)/2);
    QMap<qsizetype,QPainterPath> clusters;
    for(const auto &run:layout->glyphRuns(-1,-1,QTextLayout::RetrieveGlyphIndexes
        |QTextLayout::RetrieveGlyphPositions|QTextLayout::RetrieveStringIndexes)) {
        const auto indexes=run.glyphIndexes();const auto positions=run.positions();const auto strings=run.stringIndexes();
        for(qsizetype i=0;i<indexes.size();++i){
            const auto path=run.rawFont().pathForGlyph(indexes[i]).translated(positions[i]+origin);
            if(!path.isEmpty())clusters[strings.isEmpty()?i:strings[i]].addPath(path);
        }
    }
    const qreal dpi=window()?window()->devicePixelRatio():1;
    for(const auto &path:clusters){
        Glyph g;g.path=path;g.rect=path.boundingRect().adjusted(-1,-1,1,1);
        g.image=QImage(QSize(std::max(1,int(std::ceil(g.rect.width()*dpi))),
                             std::max(1,int(std::ceil(g.rect.height()*dpi)))),QImage::Format_ARGB32_Premultiplied);
        g.image.fill(Qt::transparent);
        QPainter painter(&g.image);painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(dpi,dpi);painter.translate(-g.rect.topLeft());painter.fillPath(path,d->textColor);painter.end();
        g.end=.4f+.6f*d->random();g.start=std::max(0.f,g.end-(.25f+.6f*d->random()));
        d->glyphs<<g;
    }
    // A fresh random permutation each activation; the final glyph always meets the fixed deadline.
    if(!d->newSequence&&previous.size()==d->glyphs.size()){
        for(qsizetype i=0;i<previous.size();++i){
            d->glyphs[i].start=previous[i].start;d->glyphs[i].end=previous[i].end;
            d->glyphs[i].progress=previous[i].progress;d->glyphs[i].fill=previous[i].fill;
        }
    }else if(!d->glyphs.isEmpty())d->glyphs[int(d->random()*d->glyphs.size())].end=1;
    d->newSequence=false;
    for(auto &p:d->particles){
        if(d->glyphs.isEmpty()||d->random()<.23f)continue;
        p.glyph=int(d->random()*d->glyphs.size());const auto &g=d->glyphs[p.glyph];
        QPointF target;
        bool inside=false;
        for(int tries=0;tries<150;++tries){
            target=g.rect.topLeft()+QPointF(d->random()*g.rect.width(),d->random()*g.rect.height());
            if(g.path.contains(target)){inside=true;break;}
        }
        if(inside)p.target={target.x()/width(),target.y()/height()};else p.glyph=-1;
    }
}
void DsFluidParticleField::tick() {
    const qreal dt=std::clamp(d->clock.nsecsElapsed()/1.e9,0.,.1);d->clock.restart();
    prepareGlyphs();d->elapsed+=dt;
    d->fluid.aspect=float(std::clamp(width()/std::max(qreal(1),height()),.3,4.));
    const float step=float(dt*d->speed);
    if(step>0)d->fluid.step(step);
    for(auto &g:d->glyphs){
        if(d->phase==Forming||d->phase==Formed)g.progress=d->completion(g);
        g.fill=(d->phase==Forming||d->phase==Formed)?particleEase((g.progress-.78f)/.22f)
              :d->phase==Dissolving?g.fill:0;
    }
    const float exit=particleEase(float(d->elapsed/d->dissolution));
    for(auto &p:d->particles){
        const QPointF vel=d->fluid.velocity(p.flow);
        const QPointF mid=p.flow+vel*(step*.5f);
        const QPointF next=p.flow+d->fluid.velocity(mid)*step;
        if(!std::isfinite(next.x())||!std::isfinite(next.y())){d->healthy=false;p.flow={d->random(),d->random()};}
        else p.flow={wrap(float(next.x())),wrap(float(next.y()))};
        p.shown=p.flow;
        if(p.glyph>=0&&(d->phase==Forming||d->phase==Formed)){
            const float t=d->glyphs[p.glyph].progress;p.shown=p.flow*(1-t)+p.target*t;
        }
    }
    if(d->phase==Forming&&d->elapsed>=d->formation){d->phase=Formed;emit phaseChanged();}
    else if(d->phase==Dissolving&&exit>=1){
        d->phase=Flow;
        for(auto &g:d->glyphs)g.fill=0;
        emit phaseChanged();
    }
    update();emit frameAdvanced();
}
QSGNode *DsFluidParticleField::updatePaintNode(QSGNode *old,UpdatePaintNodeData *) {
    auto *root=static_cast<FieldNode *>(old);
    if(!window()||width()<=0||height()<=0)return root;
    if(!root)root=new FieldNode;
    // Keep each geometry below the default renderer's 16-bit batching limit.
    constexpr int particlesPerBatch=4000;
    const int batchCount=(int(d->particles.size())+particlesPerBatch-1)/particlesPerBatch;
    if(root->batches.size()!=batchCount){
        for(auto *node:root->batches){root->removeChildNode(node);delete node;}
        root->batches.clear();
        for(int i=0;i<batchCount;++i){
            auto *node=new QSGGeometryNode;
            auto *geometry=new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(),0);
            geometry->setDrawingMode(QSGGeometry::DrawTriangles);
            geometry->setVertexDataPattern(QSGGeometry::StreamPattern);
            node->setGeometry(geometry);node->setFlag(QSGNode::OwnsGeometry);
            node->setMaterial(new QSGVertexColorMaterial);node->setFlag(QSGNode::OwnsMaterial);
            root->prependChildNode(node);root->batches<<node;
        }
    }
    if(root->revision!=d->revision){
        for(auto *node:root->glyphs){root->removeChildNode(node);delete node;}root->glyphs.clear();
        for(const auto &g:d->glyphs){
            auto *opacity=new QSGOpacityNode;
            auto *texture=new QSGSimpleTextureNode;
            texture->setTexture(window()->createTextureFromImage(g.image));
            texture->setOwnsTexture(true);texture->setFiltering(QSGTexture::Linear);texture->setRect(g.rect);
            opacity->appendChildNode(texture);root->appendChildNode(opacity);root->glyphs<<opacity;
        }
        root->revision=d->revision;
    }
    const float exit=particleEase(float(d->elapsed/d->dissolution));
    const float radius=float(d->size)*1.2f;
    for(int batch=0;batch<batchCount;++batch){
        auto *node=root->batches[batch];
        auto *geometry=node->geometry();
        const int begin=batch*particlesPerBatch;
        const int end=std::min(begin+particlesPerBatch,int(d->particles.size()));
        const int vertices=(end-begin)*12;
        if(geometry->vertexCount()!=vertices)geometry->allocate(vertices);
        auto *out=geometry->vertexDataAsColoredPoint2D();
        for(int i=begin;i<end;++i){
            const auto &p=d->particles[i];QColor c=d->palette[i%d->palette.size()];
            float alpha=std::clamp(float(d->brightness)*p.light,0.f,1.f);
            if(p.glyph>=0){
                if(d->phase==Forming||d->phase==Formed)alpha*=1-d->glyphs[p.glyph].fill;
                else if(d->phase==Dissolving)alpha*=particleEase(exit*5);
            }
            const float x=float(p.shown.x()*width()),y=float(p.shown.y()*height());
            const int a=int(alpha*c.alpha());
            const float corners[4][2]={{x-radius,y-radius},{x+radius,y-radius},{x+radius,y+radius},{x-radius,y+radius}};
            for(int j=0;j<4;++j){
                (out++)->set(x,y,c.red()*a/255,c.green()*a/255,c.blue()*a/255,a);
                (out++)->set(corners[j][0],corners[j][1],0,0,0,0);
                (out++)->set(corners[(j+1)%4][0],corners[(j+1)%4][1],0,0,0,0);
            }
        }
        geometry->markVertexDataDirty();node->markDirty(QSGNode::DirtyGeometry);
    }
    for(qsizetype i=0;i<root->glyphs.size();++i){
        const auto &g=d->glyphs[i];
        root->glyphs[i]->setOpacity(d->phase==Dissolving?g.fill*(1-particleEase(exit*5)):g.fill);
    }
    return root;
}

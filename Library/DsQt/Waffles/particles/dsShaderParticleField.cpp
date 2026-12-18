#include "dsShaderParticleField.h"

#include <QColor>
#include <QDataStream>
#include <QGuiApplication>
#include <QPointer>
#include <list>
#include <mutex>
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
#include <QThreadPool>
#include <atomic>
#include <QVector4D>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <random>
#include <vector>
#include <limits>

namespace {
float ease(float value) {
    value = std::clamp(value, 0.f, 1.f);
    return value * value * (3.f - 2.f * value);
}
struct Glyph {
    QRectF rect;
    QImage image;
    QPainterPath path;
    qreal rasterScale = 1;
    int paintAlpha = 255;
    QList<QPointF> targets;
    float start = 0, end = 1;
    qreal inkArea = 0;
    qsizetype cluster = 0;
    QByteArray cacheKey;
};
struct Seed { float u,v,depth,light; };
template<typename T> struct CpuLru {
    struct Entry { QByteArray key; std::shared_ptr<const T> value; size_t bytes; };
    std::list<Entry> entries;
    size_t bytes=0,limit;size_t maxEntries;
    CpuLru(size_t limit,size_t maxEntries):limit(limit),maxEntries(maxEntries){}
    std::shared_ptr<const T> get(const QByteArray &key) {
        for(auto i=entries.begin();i!=entries.end();++i)if(i->key==key) {
            auto value=i->value;entries.splice(entries.begin(),entries,i);return value;
        }
        return {};
    }
    void put(QByteArray key,std::shared_ptr<const T> value,size_t cost) {
        if(cost>limit)return;
        while(!entries.empty() && (bytes+cost>limit || entries.size()>=maxEntries)) {
            bytes-=entries.back().bytes;entries.pop_back();
        }
        entries.push_front({std::move(key),std::move(value),cost});bytes+=cost;
    }
    void clear(){entries.clear();bytes=0;}
};
struct CpuSetupCaches {
    std::mutex mutex;
    std::shared_ptr<const std::vector<Seed>> seeds;
    std::mt19937 seedRandom{0x5a17f10u};
    CpuLru<QList<Glyph>> layouts{64*1024*1024,32};
    CpuLru<std::vector<QPointF>> destinations{16*1024*1024,256};
    quint64 fontGeneration=1;
};
CpuSetupCaches &setupCaches(){static CpuSetupCaches caches;return caches;}
struct SetupTiming {
    bool seedHit=false,geometryReused=false;
    int generatedSeeds=0,destinationHits=0,destinationMisses=0;
    double seedMs=0,geometryMs=0,pickupMs=0,destinationMs=0,matchingMs=0;
};
std::shared_ptr<const std::vector<Seed>> seedData(int count,SetupTiming &timing) {
    QElapsedTimer clock;clock.start();auto &cache=setupCaches();std::lock_guard lock(cache.mutex);
    timing.seedHit=cache.seeds && cache.seeds->size()>=size_t(count);
    if(!timing.seedHit) {
        auto data=std::make_shared<std::vector<Seed>>();
        if(cache.seeds)*data=*cache.seeds;
        data->reserve(size_t(count));
        auto unit=[&]{return std::generate_canonical<float,24>(cache.seedRandom);};
        while(data->size()<size_t(count)) {
            float u,v,depth;
            for(int attempt=0;;++attempt) {
                u=unit()*2.f-1.f;v=unit()*2.f-1.f;depth=unit()*2.f-1.f;
                const float signal=std::sin(6.283185307f*u+.9f*std::sin(3.141592654f*v))
                    +.45f*std::sin(6.283185307f*v+.4f*std::cos(3.141592654f*depth));
                const float density=.08f+.92f*std::exp(-signal*signal*7.f);
                if(unit()<density || attempt==15)break;
            }
            data->push_back({u,v,depth,.35f+.65f*unit()});++timing.generatedSeeds;
        }
        cache.seeds=std::move(data);
    }
    timing.seedMs=clock.nsecsElapsed()/1.e6;return cache.seeds;
}
QByteArray glyphLayoutKey(const QString &text,const QFont &font,const QColor &color,QSizeF size,qreal dpi) {
    QByteArray key;QDataStream stream(&key,QIODevice::WriteOnly);
    auto &cache=setupCaches();std::lock_guard lock(cache.mutex);
    stream<<text<<font<<color<<size<<dpi<<cache.fontGeneration;return key;
}
size_t layoutCost(const QList<Glyph> &glyphs) {
    size_t cost=4096;
    for(const auto &g:glyphs)cost+=size_t(g.image.sizeInBytes())+size_t(g.path.elementCount())*64
        +size_t(g.targets.size())*sizeof(QPointF)+size_t(g.cacheKey.size())+512;
    return cost;
}
void invalidateFontCaches() {
    auto &cache=setupCaches();std::lock_guard lock(cache.mutex);
    cache.layouts.clear();cache.destinations.clear();++cache.fontGeneration;
}
// Approximate the GPU flow only when choosing nearby borrowers, never per frame.
QPointF projectedFlow(float u, float v, float depthSeed, float aspect,
                     float motion, float depthStrength, float scale) {
    const float t = std::fmod(motion, 1256.6370614359173f) * .5f;
    auto fract = [](float x) { return x - std::floor(x); };
    const float cx = fract(u * .5f + .5f + .8f * t / 6.283185307f + .20f * std::sin(t * .4f)) * 2 - 1;
    const float cy = fract(v * .5f + .5f + .5f * t / 6.283185307f + .14f * std::cos(t * .5f)) * 2 - 1;
    const float cz = fract(depthSeed * .5f + .5f + .3f * t / 6.283185307f + .12f * std::sin(t * .6f)) * 2 - 1;
    float z = cz * 2.8f, x = cx * aspect * 4.65f * (1 - .14f * z), y = cy * 4.65f * (1 - .14f * z);
    auto warp = [&](float frequency, float time, float amplitude, float ox, float oy, float oz) {
        const float qx = x * frequency / scale + ox, qy = y * frequency / scale + oy, qz = z * frequency / scale + oz;
        const float dx = std::sin(qy * 1.7f + time) + std::cos(qz * 1.3f - time * .7f);
        const float dy = std::sin(qz * 1.5f + time * .8f) + std::cos(qx * 1.6f + time * .6f);
        const float dz = std::sin(qx * 1.4f - time * .9f) + std::cos(qy * 1.8f + time * .5f);
        x += amplitude * dx; y += amplitude * dy; z += amplitude * dz;
    };
    warp(.8f, t, .70f, 0, 0, 0);
    warp(1.8f, t * .7f, .28f, 1.7f, 3.1f, 2.4f);
    warp(5.f, t * .9f, .05f, 0, 0, 0);
    const float perspective = 6.5f / (6.5f - std::clamp(z * depthStrength, -5.5f, 4.8f));
    return {.5f + x * perspective / (aspect * 4.8f), .5f + y * perspective / 4.8f};
}
struct RecruitmentCandidate {
    int particle = 0, glyph = -1;
    QPointF position, target;
    qreal score = 0;
    bool used = false;
};
qreal squaredDistance(const QPointF &a, const QPointF &b) {
    const auto delta = a - b;
    return delta.x() * delta.x() + delta.y() * delta.y();
}
// These coarse samples rank pickup locality only, never final destinations.
QPointF nearestInk(const Glyph &glyph, const QPointF &point, qreal width, qreal height) {
    QPointF best; qreal distance = std::numeric_limits<qreal>::max();
    const int step = std::max(1, int(glyph.targets.size() / 32));
    for (int i = 0; i < glyph.targets.size(); i += step) {
        const auto &uv = glyph.targets[i];
        const qreal score = squaredDistance(point, {uv.x() * width, uv.y() * height});
        if (score < distance) { distance = score; best = uv; }
    }
    return best;
}
// Integral ink coverage permits quota-sized spatial stratification without
// scanning the whole mask for every destination. This runs only at recruitment.
bool preparationCancelled(const std::atomic_bool *flag) {return flag && flag->load(std::memory_order_relaxed);}
struct InkDistribution {
    const Glyph &glyph;
    int stride;
    std::vector<quint64> sums;
    std::mt19937 random;
    InkDistribution(const Glyph &g, unsigned seed, const std::atomic_bool *cancel)
        : glyph(g), stride(g.image.width()+1),
          sums(size_t(stride)*size_t(g.image.height()+1),0), random(seed) {
        // Placement follows geometric coverage, independently of text opacity.
        // A translucent fully covered pixel has alpha <255, so sampling its
        // colored image would run path.contains() for every interior pixel.
        QImage coverage;const QImage *mask=&g.image;
        if(g.paintAlpha!=255) {
            coverage=QImage(g.image.size(),QImage::Format_ARGB32_Premultiplied);
            if(coverage.isNull())throw std::bad_alloc();
            coverage.fill(Qt::transparent);
            QPainter painter(&coverage);painter.setRenderHint(QPainter::Antialiasing);
            painter.scale(g.rasterScale,g.rasterScale);painter.translate(-g.rect.topLeft());
            painter.fillPath(g.path,Qt::white);painter.end();mask=&coverage;
        }
        for(int y=0;y<g.image.height();++y) {
            if(preparationCancelled(cancel))return;
            quint64 row=0;
            const auto *pixels=reinterpret_cast<const QRgb *>(mask->constScanLine(y));
            for(int x=0;x<g.image.width();++x) {
                const int alpha=qAlpha(pixels[x]);
                const QPointF center=g.rect.topLeft()+QPointF((x+.5)/g.rasterScale,(y+.5)/g.rasterScale);
                if(alpha && (alpha==255 || g.path.contains(center))) row+=alpha;
                sums[size_t(y+1)*stride+x+1]=sums[size_t(y)*stride+x+1]+row;
            }
        }
    }
    quint64 mass(const QRect &r) const {
        const size_t a=size_t(r.y())*stride+r.x(),b=a+r.width();
        const size_t c=size_t(r.y()+r.height())*stride+r.x(),d=c+r.width();
        return (sums[d]-sums[b])-(sums[c]-sums[a]);
    }
    qreal unit() { return std::generate_canonical<qreal,53>(random); }
    QPoint pixel(const QRect &r, qreal pick) const {
        int lo=r.y(),hi=r.y()+r.height()-1;
        while(lo<hi) {const int mid=(lo+hi)/2;
            if(qreal(mass({r.x(),r.y(),r.width(),mid-r.y()+1}))>pick)hi=mid;else lo=mid+1;}
        const int y=lo;
        if(y>r.y())pick-=qreal(mass({r.x(),r.y(),r.width(),y-r.y()}));
        lo=r.x();hi=r.x()+r.width()-1;
        while(lo<hi) {const int mid=(lo+hi)/2;
            if(qreal(mass({r.x(),y,mid-r.x()+1,1}))>pick)hi=mid;else lo=mid+1;}
        return {lo,y};
    }
    QPointF inside(const QPoint &pixel, qreal u, qreal v) const {
        const QPointF center=glyph.rect.topLeft()+QPointF((pixel.x()+.5)/glyph.rasterScale,
                                                        (pixel.y()+.5)/glyph.rasterScale);
        QPointF delta((u-.5)/glyph.rasterScale,(v-.5)/glyph.rasterScale);
        for(int i=0;i<16;++i) {
            const QPointF point=center+delta;
            if(glyph.path.contains(point))return point;
            delta*=.5;
        }
        return center;
    }
    bool split(const QRect &r, bool xAxis, QRect &left, QRect &right) const {
        const int origin=xAxis?r.x():r.y(),length=xAxis?r.width():r.height();
        if(length<2)return false;
        const auto total=mass(r);
        auto part=[&](int edge){return xAxis?QRect(r.x(),r.y(),edge-r.x(),r.height())
                                          :QRect(r.x(),r.y(),r.width(),edge-r.y());};
        int lo=origin+1,hi=origin+length-1;
        while(lo<hi) {const int mid=(lo+hi)/2;
            if(mass(part(mid))>=total/2)hi=mid;else lo=mid+1;}
        int edge=-1;double error=std::numeric_limits<double>::max();
        for(int candidate:{lo-1,lo})if(candidate>origin && candidate<origin+length) {
            const auto amount=mass(part(candidate));
            if(amount && amount<total) {
                const double score=std::abs(double(amount)-double(total)*.5);
                if(score<error){error=score;edge=candidate;}
            }
        }
        if(edge<0)return false;
        left=part(edge);
        right=xAxis?QRect(edge,r.y(),r.x()+r.width()-edge,r.height())
                   :QRect(r.x(),edge,r.width(),r.y()+r.height()-edge);
        return true;
    }
    void append(const QRect &r,int count,std::vector<QPointF> &points) {
        const auto amount=mass(r);
        if(count==1) {const QPoint p=pixel(r,unit()*qreal(amount));
            points.push_back(inside(p,.1+.8*unit(),.1+.8*unit()));return;}
        QRect left,right;const bool xAxis=r.width()>=r.height();
        if(split(r,xAxis,left,right) || split(r,!xAxis,left,right)) {
            const int n=std::clamp(int(std::llround(double(count)*mass(left)/amount)),1,count-1);
            append(left,n,points);append(right,count-n,points);return;
        }
        // Several targets may occupy a single raster pixel at high densities.
        // Subdivide its interior instead of assigning repeated pixel centres.
        const QPoint p=pixel(r,qreal(amount)*.5);
        const int columns=int(std::ceil(std::sqrt(double(count)))),rows=(count+columns-1)/columns;
        for(int i=0;i<count;++i)points.push_back(inside(p,(i%columns+.15+.7*unit())/columns,
                                                                       (i/columns+.15+.7*unit())/rows));
    }
};
void distributeDestinations(std::vector<RecruitmentCandidate> &candidates,
                            const QList<Glyph> &glyphs,qreal width,qreal height,SetupTiming &timing,const std::atomic_bool *cancel) {
    std::vector<std::vector<size_t>> groups(size_t(glyphs.size()));
    for(size_t i=0;i<candidates.size();++i)if(candidates[i].used)groups[size_t(candidates[i].glyph)].push_back(i);
    for(size_t g=0;g<groups.size();++g) {
        if(preparationCancelled(cancel))return;
        auto &borrowers=groups[g];if(borrowers.empty())continue;
        const auto &glyph=glyphs[qsizetype(g)];
        QElapsedTimer targetClock;targetClock.start();
        QByteArray targetKey=glyph.cacheKey+"/quota/"+QByteArray::number(qulonglong(borrowers.size()));
        std::shared_ptr<const std::vector<QPointF>> cached;
        {auto &cache=setupCaches();std::lock_guard lock(cache.mutex);cached=cache.destinations.get(targetKey);}
        std::vector<QPointF> destinations;
        if(cached){destinations=*cached;++timing.destinationHits;}
        else {
        ++timing.destinationMisses;
        InkDistribution ink(glyph,0x817c9e23u+unsigned(g)*0x9e3779b9u,cancel);
        if(preparationCancelled(cancel))return;
        destinations.reserve(borrowers.size());
        const QRect bounds= glyph.image.rect();
        if(ink.mass(bounds))ink.append(bounds,int(borrowers.size()),destinations);
        else {
            // Subpixel-thin ink can contain no raster centre. Use known inside
            // samples with a shrinking random offset to retain valid targets.
            for(size_t i=0;i<borrowers.size();++i) {
                const auto uv=glyph.targets[qsizetype(i%size_t(glyph.targets.size()))];
                const QPointF base(uv.x()*width,uv.y()*height);
                QPointF delta((ink.unit()-.5)/glyph.rasterScale,(ink.unit()-.5)/glyph.rasterScale);
                for(int attempt=0;attempt<20 && !glyph.path.contains(base+delta);++attempt)delta*=.5;
                destinations.push_back(glyph.path.contains(base+delta)?base+delta:base);
            }
        }
        {auto &cache=setupCaches();std::lock_guard lock(cache.mutex);
            if(!cache.destinations.get(targetKey))cache.destinations.put(targetKey,
                std::make_shared<const std::vector<QPointF>>(destinations),destinations.size()*sizeof(QPointF)+targetKey.size()+256);}
        }
        timing.destinationMs+=targetClock.nsecsElapsed()/1.e6;
        targetClock.restart();
        // Balanced spatial matching assigns every destination once, preserves
        // locality and avoids an all-pairs search or any per-frame CPU work.
        std::function<void(size_t,size_t)> match=[&](size_t first,size_t last) {
            if(preparationCancelled(cancel))return;
            if(last-first==1) {
                auto &c=candidates[borrowers[first]];const auto &p=destinations[first];
                c.target={p.x()/width,p.y()/height};return;
            }
            qreal minX=destinations[first].x(),maxX=minX,minY=destinations[first].y(),maxY=minY;
            for(size_t i=first+1;i<last;++i){minX=std::min(minX,destinations[i].x());maxX=std::max(maxX,destinations[i].x());
                minY=std::min(minY,destinations[i].y());maxY=std::max(maxY,destinations[i].y());}
            const bool xAxis=maxX-minX>=maxY-minY;const size_t mid=first+(last-first)/2;
            auto coordinate=[&](const QPointF &p){return xAxis?p.x():p.y();};
            std::nth_element(borrowers.begin()+first,borrowers.begin()+mid,borrowers.begin()+last,[&](size_t a,size_t b){
                const qreal x=coordinate(candidates[a].position),y=coordinate(candidates[b].position);
                return x!=y?x<y:candidates[a].particle<candidates[b].particle;});
            std::nth_element(destinations.begin()+first,destinations.begin()+mid,destinations.begin()+last,
                [&](const QPointF &a,const QPointF &b){const qreal x=coordinate(a),y=coordinate(b);
                    return x!=y?x<y:(xAxis?a.y()<b.y():a.x()<b.x());});
            match(first,mid);match(mid,last);
        };
        match(0,borrowers.size());timing.matchingMs+=targetClock.nsecsElapsed()/1.e6;
    }
}
void chooseBorrowers(std::vector<RecruitmentCandidate> &candidates, const QList<Glyph> &glyphs,
                     int budget, qreal width, qreal height,SetupTiming &timing,const std::atomic_bool *cancel) {
    QElapsedTimer pickupClock;pickupClock.start();
    if (!budget) return;
    std::vector<std::vector<size_t>> groups(size_t(glyphs.size()));
    std::vector<int> quotas(size_t(glyphs.size()), 0), selected(size_t(glyphs.size()), 0);
    qreal area = 0; int usable = 0;
    for (const auto &g : glyphs) if (!g.targets.isEmpty()) { area += g.inkArea; ++usable; }
    const int minimum = budget >= usable ? 1 : 0;
    int allocated = 0;
    for (int g = 0; g < glyphs.size(); ++g) if (!glyphs[g].targets.isEmpty()) {
        quotas[g] = minimum + int((budget - minimum * usable) * glyphs[g].inkArea / area);
        allocated += quotas[g];
    }
    for (int g = 0; allocated < budget; g = (g + 1) % int(glyphs.size()))
        if (!glyphs[g].targets.isEmpty()) { ++quotas[g]; ++allocated; }
    for (size_t i = 0; i < candidates.size(); ++i) {
        if((i&1023)==0 && preparationCancelled(cancel))return;
        auto &candidate = candidates[i];
        const QPointF point(candidate.position.x() * width, candidate.position.y() * height);
        qreal distance = std::numeric_limits<qreal>::max();
        for (int g = 0; g < glyphs.size(); ++g) if (quotas[g]) {
            const auto &r = glyphs[g].rect;
            const QPointF edge(std::clamp(point.x(), r.left(), r.right()), std::clamp(point.y(), r.top(), r.bottom()));
            const qreal score = squaredDistance(point, edge);
            if (score < distance) { distance = score; candidate.glyph = g; }
        }
        candidate.target = nearestInk(glyphs[candidate.glyph], point, width, height);
        candidate.score = squaredDistance(point, {candidate.target.x() * width, candidate.target.y() * height});
        groups[size_t(candidate.glyph)].push_back(i);
    }
    auto closer = [&](size_t a, size_t b) {
        if (candidates[a].score != candidates[b].score) return candidates[a].score < candidates[b].score;
        return candidates[a].particle < candidates[b].particle;
    };
    for (int g = 0; g < glyphs.size(); ++g) {
        auto &group = groups[size_t(g)]; const size_t count = std::min(group.size(), size_t(quotas[g]));
        if (count < group.size()) std::nth_element(group.begin(), group.begin() + count, group.end(), closer);
        for (size_t i = 0; i < count; ++i) { candidates[group[i]].used = true; ++selected[g]; }
    }
    // Sparse currents may leave a letter's local pool short. Borrow the nearest
    // unused seeds instead, preserving the area-based quota and the total budget.
    for (int g = 0; g < glyphs.size(); ++g) if (selected[g] < quotas[g]) {
        std::vector<size_t> unused; unused.reserve(candidates.size());
        const auto &r = glyphs[g].rect;
        for (size_t i = 0; i < candidates.size(); ++i) if (!candidates[i].used) {
            if((i&1023)==0 && preparationCancelled(cancel))return;
            auto &c = candidates[i]; const QPointF p(c.position.x() * width, c.position.y() * height);
            c.score = squaredDistance(p, {std::clamp(p.x(), r.left(), r.right()), std::clamp(p.y(), r.top(), r.bottom())});
            unused.push_back(i);
        }
        const size_t count = std::min(unused.size(), size_t(quotas[g] - selected[g]));
        if (count < unused.size()) std::nth_element(unused.begin(), unused.begin() + count, unused.end(), closer);
        for (size_t i = 0; i < count; ++i) {
            auto &c = candidates[unused[i]]; c.used = true; c.glyph = g;
            c.target = nearestInk(glyphs[g], {c.position.x() * width, c.position.y() * height}, width, height);
        }
    }
    timing.pickupMs=pickupClock.nsecsElapsed()/1.e6;
    distributeDestinations(candidates,glyphs,width,height,timing,cancel);
}

// Only immutable CPU data crosses to the worker. No item, window, font or QSG
// object is captured; cancellation/destruction never waits on a render-sync job.
struct RecruitmentJob {
    std::atomic_bool done{false}, cancelled{false};
    int revision=0,count=0,budget=0,recruited=0;
    QSizeF size;
    float motion=0,depth=0,scale=1,speed=0;
    QList<Glyph> glyphs;
    std::shared_ptr<const std::vector<Seed>> seeds;
    SetupTiming timing;
    QImage lookup,targets;
    qreal meanDistance=0;
    double milliseconds=0;
    QString error;
};
QThreadPool &recruitmentPool() {
    // Initialized by the item constructor on the GUI thread and owned by the
    // application, so workers finish before its supporting Qt services shut down.
    static QPointer<QThreadPool> pool;
    if(!pool){pool=new QThreadPool(qGuiApp);pool->setMaxThreadCount(2);}
    return *pool;
}
constexpr int targetTextureWidth=1024;
QRgb packed24(quint32 value) {return qRgb((value>>16)&255,(value>>8)&255,value&255);}
QRgb packedUnit(float value) {
    return packed24(quint32(std::llround(double(std::clamp(value,0.f,1.f))*16777215.)));
}
void prepareRecruitment(const std::shared_ptr<RecruitmentJob> &job) {
    QElapsedTimer clock;clock.start();
    try {
        const int poolSize=std::min(job->count,job->budget*16);
        std::vector<RecruitmentCandidate> candidates;candidates.reserve(size_t(poolSize));
        QElapsedTimer projection;projection.start();
        for(int i=0;i<poolSize;++i) {
            if((i&1023)==0 && job->cancelled.load(std::memory_order_relaxed))break;
            const int particle=int((qint64(i+1)*job->count+poolSize-1)/poolSize)-1;
            const auto &seed=(*job->seeds)[size_t(particle)];RecruitmentCandidate candidate;candidate.particle=particle;
            candidate.position=projectedFlow(seed.u,seed.v,seed.depth,float(job->size.width()/job->size.height()),
                job->motion,job->depth,job->scale);
            candidates.push_back(candidate);
        }
        const double projectionMs=projection.nsecsElapsed()/1.e6;
        if(!job->cancelled.load(std::memory_order_relaxed)) {
            chooseBorrowers(candidates,job->glyphs,job->budget,job->size.width(),job->size.height(),job->timing,&job->cancelled);
            job->timing.pickupMs+=projectionMs;
        }
        if(!job->cancelled.load(std::memory_order_relaxed)) {
            // Opaque RGB data avoids premultiplication/color-alpha ambiguity. A
            // four-byte per-seed lookup references four RGB24 fixed-point values
            // per borrower. UV/timing precision is better than 1/16 million.
            job->lookup=QImage(targetTextureWidth,(job->count+targetTextureWidth-1)/targetTextureWidth,QImage::Format_RGB32);
            job->targets=QImage(targetTextureWidth,((job->budget+1)*4+targetTextureWidth-1)/targetTextureWidth,QImage::Format_RGB32);
            if(job->lookup.isNull() || job->targets.isNull())throw std::bad_alloc();
            job->lookup.fill(qRgb(0,0,0));job->targets.fill(qRgb(0,0,0));
            qreal distance=0;
            for(const auto &candidate:candidates)if(candidate.used) {
                const int slot=++job->recruited;
                auto *map=reinterpret_cast<QRgb *>(job->lookup.scanLine(candidate.particle/targetTextureWidth));
                map[candidate.particle%targetTextureWidth]=packed24(quint32(slot));
                const auto &glyph=job->glyphs[candidate.glyph];
                const float values[]={float(candidate.target.x()),float(candidate.target.y()),glyph.start,glyph.end};
                for(int c=0;c<4;++c) {
                    const int index=slot*4+c;
                    reinterpret_cast<QRgb *>(job->targets.scanLine(index/targetTextureWidth))[index%targetTextureWidth]=packedUnit(values[c]);
                }
                distance+=std::sqrt(squaredDistance({candidate.position.x()*job->size.width(),candidate.position.y()*job->size.height()},
                    {candidate.target.x()*job->size.width(),candidate.target.y()*job->size.height()}));
            }
            job->meanDistance=job->recruited?distance/job->recruited:0;
        }
    } catch(const std::exception &error) {job->error=QString::fromUtf8(error.what());}
    job->milliseconds=clock.nsecsElapsed()/1.e6;
    job->done.store(true,std::memory_order_release);
}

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
    QVector4D scene, appearance, swarm, formation, textColor, solidFill;
    QSGTexture *palette = nullptr, *lookup = nullptr, *targets = nullptr;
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
    // std140: mat4 at 0, float at 64, then aligned vec4s at 80 through 160.
    std::memcpy(buffer->data(), matrix.constData(), 64);
    std::memcpy(buffer->data() + 64, &opacity, 4);
    std::memcpy(buffer->data() + 80, &m->scene, 16);
    std::memcpy(buffer->data() + 96, &m->appearance, 16);
    std::memcpy(buffer->data() + 112, &m->swarm, 16);
    std::memcpy(buffer->data() + 128, &m->formation, 16);
    std::memcpy(buffer->data() + 144, &m->textColor, 16);
    std::memcpy(buffer->data() + 160, &m->solidFill, 16);
    return true;
}
void ParticleShader::updateSampledImage(RenderState &state, int binding, QSGTexture **texture,
                                      QSGMaterial *material, QSGMaterial *) {
    auto *m=static_cast<ParticleMaterial *>(material);
    if(binding==1)*texture=m->palette;
    else if(binding==2)*texture=m->lookup?m->lookup:m->palette;
    else if(binding==3)*texture=m->targets?m->targets:m->palette;
    else return;
    (*texture)->commitTextureOperations(state.rhi(),state.resourceUpdateBatch());
}
struct GlyphDraw {
    QSGGeometryNode *node = nullptr; // Owned by the scene graph.
    std::unique_ptr<QSGTexture> texture;
};
struct FieldNode : QSGNode {
    QSGOpacityNode *particles = new QSGOpacityNode;
    FieldNode() { appendChildNode(particles); }
    QList<QSGGeometryNode *> batches;
    QList<QSGOpacityNode *> glyphs; // Software renderer fallback only.
    std::vector<GlyphDraw> glyphDraws;
    int glyphRevision = -1;
    std::unique_ptr<QSGTexture> palette,lookup,targets;
    int dataRevision=-1;
    int revision = -1, paletteRevision = -1;
    int geometryCount=0;QSizeF geometrySize;
};
}

struct DsShaderParticleField::State {
    bool running = true;
    int count = 450000, revision = 0, paletteRevision = 0, recruited = 0;
    qreal size = 1.2, speed = .12, brightness = 1, transition = 8, depth = 1.35, scale = 1.15;
    qreal elapsed = 0, motion = 0, meanRecruitmentDistance = 0;
    qreal particleDensity = 1;
    QStringList colors = {QStringLiteral("#ffffff")};
    QString text;
    QFont font;
    QColor textColor = Qt::white;
    qreal formation = 4, formationDelay = 0, activeDelay = 0, dissolution = 1.5, phaseElapsed = 0, formationStart = 0;
    std::shared_ptr<RecruitmentJob> job;
    bool preparing=false, startPending=false;
    int appliedRevision=-1;
    QTimer preparationPoll;
    QByteArray layoutKey;bool layoutCacheHit=false;double layoutMs=0,layoutTotalMs=0;int layoutHits=0,layoutMisses=0;QVariantMap setupStats;
    bool solidFillEnabled = true;
    qreal solidFillStart = .75, solidFillEnd = 1;
    float dissolveAt = 0;
    Phase phase = Flow;
    bool textDirty = false;
    int glyphRevision = 0;
    QList<Glyph> glyphs;
    QMap<qsizetype, QPair<float, float>> glyphTimings;
    std::mt19937 glyphRandom{QRandomGenerator::global()->generate()};
    float random() { return std::generate_canonical<float, 24>(glyphRandom); }
    bool waiting() const {return phase==Forming && (phaseElapsed<0 || startPending);}
    float formationProgress() const {return float(std::max(qreal(0),phaseElapsed-formationStart)/std::max(qreal(.05),formation-formationStart));}
    void applyTimings() {
        if(glyphs.isEmpty())return;
        if(glyphTimings.isEmpty()) {
            QList<int> ranks;for(int i=0;i<glyphs.size();++i)ranks<<i;
            std::shuffle(ranks.begin(),ranks.end(),glyphRandom);
            for(int i=0;i<glyphs.size();++i)glyphTimings.insert(glyphs[i].cluster,
                {.35f*random(),.55f+.45f*float(ranks[i]+1)/float(glyphs.size())});
        }
        for(auto &g:glyphs){const auto time=glyphTimings.value(g.cluster,{0.f,1.f});g.start=time.first;g.end=time.second;}
    }
    float completion(const Glyph &g) const {
        if (phase == Flow || waiting()) return 0;
        if (phase == Formed) return 1;
        const float time = phase == Dissolving ? dissolveAt : formationProgress();
        const float progress = ease((time - g.start) / (g.end - g.start));
        return phase == Dissolving ? progress * (1 - ease(float(phaseElapsed / dissolution))) : progress;
    }
    float fill(const Glyph &g) const {
        if (!solidFillEnabled || phase == Flow || waiting()) return 0;
        const float progress = phase == Dissolving
            ? ease((dissolveAt - g.start) / (g.end - g.start)) : completion(g);
        const float start = float(std::min(solidFillStart, solidFillEnd));
        const float end = float(std::max(solidFillStart, solidFillEnd));
        const float solid = start == end ? float(progress >= end) : ease((progress - start) / (end - start));
        return phase == Dissolving ? solid * (1 - ease(float(phaseElapsed / dissolution) * 4)) : solid;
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
    static QPointer<QGuiApplication> fontHookApp;
    if(fontHookApp!=qGuiApp) {
        fontHookApp=qGuiApp;
        QObject::connect(qGuiApp,&QGuiApplication::fontDatabaseChanged,qGuiApp,[]{invalidateFontCaches();});
    }
    connect(qGuiApp,&QGuiApplication::fontDatabaseChanged,this,[this]{
        d->textDirty=!d->text.isEmpty();prepareGlyphs();update();
    });
    recruitmentPool();
    setFlag(ItemHasContents);
    setAcceptedMouseButtons(Qt::NoButton);
    d->timer.setInterval(16);
    d->timer.setTimerType(Qt::PreciseTimer);
    connect(&d->timer, &QTimer::timeout, this, &DsShaderParticleField::tick);
    d->preparationPoll.setInterval(8);
    connect(&d->preparationPoll,&QTimer::timeout,this,[this] {
        if(!d->job || d->job->done.load(std::memory_order_acquire)) {
            d->preparationPoll.stop();update();
        }
    });
    connect(this,&DsShaderParticleField::configurationChanged,this,[this] {
        if(d->job && d->job->revision==d->revision && d->phase==Forming
                && (d->preparing || d->phaseElapsed<0)
                && (d->job->depth!=float(d->depth) || d->job->scale!=float(d->scale) || d->job->speed!=float(d->speed))) {
            ++d->revision;update();
        }
    });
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
    d->timer.stop();d->preparationPoll.stop();
    if(d->job)d->job->cancelled.store(true,std::memory_order_relaxed);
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
    d->count = value; ++d->revision; update(); emit configurationChanged(); emit recruitmentChanged();
}
#define REAL_PROPERTY(Name, name, member, low, high) \
qreal DsShaderParticleField::name() const { return d->member; } \
void DsShaderParticleField::set##Name(qreal value) { \
    if (!std::isfinite(value)) return; \
    value = std::clamp(value, qreal(low), qreal(high)); \
    if (qFuzzyCompare(d->member, value)) return; \
    d->member = value; update(); emit configurationChanged(); \
}
qreal DsShaderParticleField::particleSize() const { return d->size; }
void DsShaderParticleField::setParticleSize(qreal value) {
    if (!std::isfinite(value)) return;
    value = std::clamp(value, qreal(.3), qreal(8));
    if (qFuzzyCompare(d->size, value)) return;
    d->size = value;
    if (!d->glyphs.isEmpty()) ++d->revision;
    update(); emit configurationChanged(); emit recruitmentChanged();
}
REAL_PROPERTY(FlowSpeed, flowSpeed, speed, 0, 4)
REAL_PROPERTY(Brightness, brightness, brightness, 0, 3)
REAL_PROPERTY(ColorTransitionSeconds, colorTransitionSeconds, transition, .05, 3600)
REAL_PROPERTY(DepthStrength, depthStrength, depth, 0, 2)
REAL_PROPERTY(SwarmScale, swarmScale, scale, .25, 2.5)
REAL_PROPERTY(FormationDelaySeconds, formationDelaySeconds, formationDelay, 0, 300)
REAL_PROPERTY(FormationSeconds, formationSeconds, formation, .05, 300)
REAL_PROPERTY(DissolveSeconds, dissolveSeconds, dissolution, .05, 60)
#undef REAL_PROPERTY
bool DsShaderParticleField::solidFillEnabled() const { return d->solidFillEnabled; }
void DsShaderParticleField::setSolidFillEnabled(bool value) {
    if (d->solidFillEnabled == value) return;
    d->solidFillEnabled = value; update(); emit configurationChanged(); emit frameAdvanced();
}
qreal DsShaderParticleField::solidFillStart() const { return d->solidFillStart; }
void DsShaderParticleField::setSolidFillStart(qreal value) {
    if (!std::isfinite(value)) return;
    value = std::clamp(value, qreal(0), qreal(1));
    if (d->solidFillStart == value) return;
    d->solidFillStart = value; update(); emit configurationChanged(); emit frameAdvanced();
}
qreal DsShaderParticleField::solidFillEnd() const { return d->solidFillEnd; }
void DsShaderParticleField::setSolidFillEnd(qreal value) {
    if (!std::isfinite(value)) return;
    value = std::clamp(value, qreal(0), qreal(1));
    if (d->solidFillEnd == value) return;
    d->solidFillEnd = value; update(); emit configurationChanged(); emit frameAdvanced();
}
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
    d->glyphTimings.clear();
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
qreal DsShaderParticleField::particleDensity() const { return d->particleDensity; }
void DsShaderParticleField::setParticleDensity(qreal value) {
    if (!std::isfinite(value)) return;
    value = std::clamp(value, qreal(.1), qreal(16));
    if (d->particleDensity == value) return;
    d->particleDensity = value;
    if (!d->glyphs.isEmpty()) ++d->revision;
    update(); emit configurationChanged(); emit recruitmentChanged();
}
int DsShaderParticleField::textParticleBudget() const {
    qreal area = 0;
    for (const auto &g : d->glyphs) if (!g.targets.isEmpty()) area += g.inkArea;
    // Approximate one overlapping sprite per ink-sized footprint. The safety
    // limits keep a visible flow even with a tiny field or very large lettering.
    const qreal estimate = std::ceil(1.25 * d->particleDensity * area / (d->size * d->size));
    return std::min(d->count / 2, int(std::min(qreal(65536), estimate)));
}
qreal DsShaderParticleField::meanRecruitmentDistance() const { return d->meanRecruitmentDistance; }
int DsShaderParticleField::recruitedParticleCount() const { return d->phase == Flow || d->waiting() || d->appliedRevision!=d->revision ? 0 : d->recruited; }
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
QVariantMap DsShaderParticleField::flowState() const {
    return {{QStringLiteral("elapsed"), d->elapsed}, {QStringLiteral("motion"), d->motion}};
}
void DsShaderParticleField::restoreFlowState(const QVariantMap &state) {
    bool elapsedOk = false, motionOk = false;
    const qreal elapsed = state.value(QStringLiteral("elapsed")).toDouble(&elapsedOk);
    const qreal motion = state.value(QStringLiteral("motion")).toDouble(&motionOk);
    if (!elapsedOk || !motionOk || !std::isfinite(elapsed) || !std::isfinite(motion)
            || elapsed < 0 || motion < 0) return;
    d->elapsed = elapsed; d->motion = motion;
    if(d->phase==Forming && d->waiting())++d->revision;
    if (d->clock.isValid()) d->clock.restart();
    update(); emit frameAdvanced();
}
QVariantMap DsShaderParticleField::setupStatistics() const {
    auto result=d->setupStats;
    result.insert("preparing",d->preparing);result.insert("requestedRevision",d->revision);
    result.insert("appliedRevision",d->appliedRevision);
    result.insert("layoutCacheHit",d->layoutCacheHit);result.insert("layoutMs",d->layoutMs);
    result.insert("layoutHits",d->layoutHits);result.insert("layoutMisses",d->layoutMisses);result.insert("layoutTotalMs",d->layoutTotalMs);
    result.insert("activeDelaySeconds",d->activeDelay);result.insert("waiting",d->waiting());
    auto &cache=setupCaches();std::lock_guard lock(cache.mutex);
    result.insert("seedBytes",qulonglong(cache.seeds?cache.seeds->size()*sizeof(Seed):0));
    result.insert("layoutEntries",qulonglong(cache.layouts.entries.size()));result.insert("destinationEntries",qulonglong(cache.destinations.entries.size()));
    result.insert("layoutBytes",qulonglong(cache.layouts.bytes));result.insert("destinationBytes",qulonglong(cache.destinations.bytes));
    return result;
}
void DsShaderParticleField::clearSetupCaches() {
    auto &cache=setupCaches();std::lock_guard lock(cache.mutex);
    cache.seeds.reset();cache.seedRandom.seed(0x5a17f10u);cache.layouts.clear();cache.destinations.clear();++cache.fontGeneration;
}
void DsShaderParticleField::form() {
    d->glyphTimings.clear();d->formationStart=0;
    d->preparing=window() && window()->rendererInterface()->graphicsApi()!=QSGRendererInterface::Software && !d->text.trimmed().isEmpty();
    d->startPending=d->preparing;
    d->phase = Forming; d->activeDelay=d->formationDelay;d->phaseElapsed = -d->activeDelay; d->textDirty = true;
    prepareGlyphs(); syncClock(); update(); emit phaseChanged(); emit recruitmentChanged(); emit frameAdvanced();
}
qreal DsShaderParticleField::dissolve() {
    if (d->phase == Flow) return 0;
    if(d->waiting()) {
        if(d->job)d->job->cancelled.store(true,std::memory_order_relaxed);
        d->preparing=false;d->startPending=false;++d->revision;d->phase=Flow;d->phaseElapsed=0;
        update();emit phaseChanged();emit recruitmentChanged();emit frameAdvanced();return 0;
    }
    if (d->phase == Dissolving) return std::max(qreal(0), d->dissolution - d->phaseElapsed);
    if(d->preparing && d->job) {
        d->job->cancelled.store(true,std::memory_order_relaxed);d->preparing=false;
    }
    d->dissolveAt = d->phase == Formed ? 1.f : d->formationProgress();
    d->phaseElapsed = 0; d->phase = Dissolving;
    syncClock(); update(); emit phaseChanged(); emit frameAdvanced();
    return d->dissolution;
}
void DsShaderParticleField::prepareGlyphs() {
    if (!d->textDirty || width() <= 0 || height() <= 0) return;
    QElapsedTimer layoutClock;layoutClock.start();d->textDirty=false;
    const qreal dpi=window()?window()->devicePixelRatio():1;
    const QByteArray key=glyphLayoutKey(d->text,d->font,d->textColor,size(),dpi);
    ++d->revision;
    if(key==d->layoutKey && !d->glyphs.isEmpty()) {
        d->layoutCacheHit=true;++d->layoutHits;d->applyTimings();d->layoutMs=layoutClock.nsecsElapsed()/1.e6;d->layoutTotalMs+=d->layoutMs;emit recruitmentChanged();return;
    }
    d->glyphs.clear();++d->glyphRevision;d->layoutKey=key;
    if(d->text.trimmed().isEmpty()){d->layoutCacheHit=false;d->layoutMs=layoutClock.nsecsElapsed()/1.e6;emit recruitmentChanged();return;}
    std::shared_ptr<const QList<Glyph>> cached;
    {auto &cache=setupCaches();std::lock_guard lock(cache.mutex);cached=cache.layouts.get(key);}
    if(cached){d->glyphs=*cached;d->layoutCacheHit=true;++d->layoutHits;d->applyTimings();d->layoutMs=layoutClock.nsecsElapsed()/1.e6;d->layoutTotalMs+=d->layoutMs;emit recruitmentChanged();return;}
    d->layoutCacheHit=false;++d->layoutMisses;
    QFont font = d->font;
    int lo = 4, hi = font.pixelSize() > 0 ? font.pixelSize() : 320;
    const qreal maxWidth = width() * .86, maxHeight = height() * .72;
    // QTextLayout uses U+2028 for hard line breaks inside a layout. Normalize
    // CMS/Windows line endings without changing the public text or cache key.
    QString layoutText = d->text;
    layoutText.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    layoutText.replace(QChar('\r'), QChar('\n'));
    layoutText.replace(QChar('\n'), QChar::LineSeparator);
    auto layout = std::make_unique<QTextLayout>();
    auto arrange = [&](int pixels) {
        font.setPixelSize(pixels); layout = std::make_unique<QTextLayout>(layoutText, font);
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
    for (auto it = clusters.cbegin(); it != clusters.cend(); ++it) {
        const auto &path = it.value();
        Glyph g;g.path=path;g.rasterScale=dpi;g.paintAlpha=d->textColor.alpha();g.cluster=it.key();
        g.cacheKey=key+"/glyph/"+QByteArray::number(it.key());
        const auto timing = d->glyphTimings.value(it.key(), {0.f, 1.f});
        g.start = timing.first; g.end = timing.second; g.rect = path.boundingRect().adjusted(-1, -1, 1, 1);
        g.image = QImage(QSize(std::max(1, int(std::ceil(g.rect.width() * dpi))),
                              std::max(1, int(std::ceil(g.rect.height() * dpi)))), QImage::Format_ARGB32_Premultiplied);
        g.image.fill(Qt::transparent);
        QPainter painter(&g.image); painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(dpi, dpi); painter.translate(-g.rect.topLeft()); painter.fillPath(path, d->textColor); painter.end();
        qint64 coverage = 0;
        for (int y = 0; y < g.image.height(); ++y) {
            const auto *pixels = reinterpret_cast<const QRgb *>(g.image.constScanLine(y));
            for (int x = 0; x < g.image.width(); ++x) coverage += qAlpha(pixels[x]);
        }
        g.inkArea = coverage / (qreal(std::max(1, d->textColor.alpha())) * dpi * dpi);
        // Coarse samples rank nearby borrowers; final destinations fill the ink by quota.
        for (int i = 0; i < 1024; ++i) {
            for (int attempt = 0; attempt < 150; ++attempt) {
                const QPointF point = g.rect.topLeft() + QPointF(d->random() * g.rect.width(), d->random() * g.rect.height());
                if (path.contains(point)) { g.targets << QPointF(point.x() / width(), point.y() / height()); break; }
            }
        }
        d->glyphs << std::move(g);
    }
    {auto &cache=setupCaches();std::lock_guard lock(cache.mutex);
        if(!cache.layouts.get(key))cache.layouts.put(key,std::make_shared<const QList<Glyph>>(d->glyphs),layoutCost(d->glyphs));}
    d->applyTimings();d->layoutMs=layoutClock.nsecsElapsed()/1.e6;d->layoutTotalMs+=d->layoutMs;
    emit recruitmentChanged();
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
        const bool wasWaiting=d->waiting();
        d->phaseElapsed += dt;
        if(wasWaiting && !d->waiting())emit recruitmentChanged();
        if (d->phase == Forming && !d->startPending && d->phaseElapsed >= std::max(d->formation,d->formationStart+.05)) {
            d->phaseElapsed = std::max(d->formation,d->formationStart+.05); d->phase = Formed; emit phaseChanged();
        } else if (d->phase == Dissolving && d->phaseElapsed >= d->dissolution) {
            d->phase = Flow; emit phaseChanged(); emit recruitmentChanged();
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
        QElapsedTimer totalClock;totalClock.start();SetupTiming timing;
        const auto seeds=seedData(d->count,timing);
        QElapsedTimer geometryClock;geometryClock.start();
        constexpr int batchSize=8000;
        constexpr float corners[4][2]={{-1,-1},{1,-1},{-1,1},{1,1}};
        constexpr quint16 quadIndices[6]={0,1,2,2,1,3};
        timing.geometryReused=root->geometryCount==d->count && root->geometrySize==size();
        if(!timing.geometryReused) {
            for(auto *batch:root->batches){root->particles->removeChildNode(batch);delete batch;}
            root->batches.clear();
            const int rows=(d->count+targetTextureWidth-1)/targetTextureWidth;
            for(int begin=0;begin<d->count;begin+=batchSize) {
                const int count=std::min(batchSize,d->count-begin);
                auto *batch=new QSGGeometryNode;
                auto *geometry=new QSGGeometry(attributes(),count*4,count*6,QSGGeometry::UnsignedShortType);
                geometry->setDrawingMode(QSGGeometry::DrawTriangles);geometry->setVertexDataPattern(QSGGeometry::StaticPattern);
                geometry->setIndexDataPattern(QSGGeometry::StaticPattern);
                auto *vertices=static_cast<Vertex *>(geometry->vertexData());auto *indices=geometry->indexDataAsUShort();
                for(int i=0;i<count;++i) {
                    const int particle=begin+i;const auto &seed=(*seeds)[size_t(particle)];
                    for(quint16 index:quadIndices)*indices++=quint16(i*4+index);
                    for(const auto &corner:corners)*vertices++={float((.5f+seed.u*.9f)*width()),
                        float((.5f+seed.v*.9f)*height()),seed.u,seed.v,seed.depth,seed.light,corner[0],corner[1],
                        float(particle%targetTextureWidth+.5f)/targetTextureWidth,float(particle/targetTextureWidth+.5f)/rows,-1,-1};
                }
                geometry->markVertexDataDirty();geometry->markIndexDataDirty();
                batch->setGeometry(geometry);batch->setFlag(QSGNode::OwnsGeometry);
                batch->setMaterial(new ParticleMaterial);batch->setFlag(QSGNode::OwnsMaterial);
                root->particles->appendChildNode(batch);root->batches.append(batch);
            }
            root->geometryCount=d->count;root->geometrySize=size();
        }
        timing.geometryMs=geometryClock.nsecsElapsed()/1.e6;
        if(d->job)d->job->cancelled.store(true,std::memory_order_relaxed);
        const int budget=d->phase==Flow?0:textParticleBudget();
        // A settings refresh retains the current GPU targets until its replacement
        // is ready; changing density must not restart a letter or return its seeds.
        if(!timing.geometryReused || !budget){root->lookup.reset();root->targets.reset();}
        root->dataRevision=-1;
        if(!root->targets)d->recruited=0;
        d->preparing=budget>0;
        d->setupStats={{"seedCacheHit",timing.seedHit},{"generatedSeeds",timing.generatedSeeds},{"seedMs",timing.seedMs},
            {"geometryReused",timing.geometryReused},{"geometryMs",timing.geometryMs},
            {"nativeVertexUploadBytes",timing.geometryReused?0:qint64(d->count)*4*qint64(sizeof(Vertex))},
            {"revision",d->revision},{"totalMs",totalClock.nsecsElapsed()/1.e6}};
        if(budget) {
            auto job=std::make_shared<RecruitmentJob>();job->revision=d->revision;job->count=d->count;job->budget=budget;
            job->size=size();job->glyphs=d->glyphs;job->seeds=seeds;job->timing=timing;
            job->motion=float(std::fmod(d->motion+std::max(qreal(0),-d->phaseElapsed)*d->speed,1256.6370614359173));
            job->depth=float(d->depth);job->scale=float(d->scale);job->speed=float(d->speed);d->job=job;
            recruitmentPool().start([job] {prepareRecruitment(job);});
            QMetaObject::invokeMethod(this,[this]{d->preparationPoll.start();},Qt::QueuedConnection);
        } else {d->job.reset();d->startPending=false;d->appliedRevision=d->revision;}
        root->revision=d->revision;
    }
    if(!software && d->job && d->job->revision==d->revision && root->dataRevision!=d->revision
            && d->job->done.load(std::memory_order_acquire)) {
        const auto &job=*d->job;QElapsedTimer apply;apply.start();
        if(!job.error.isEmpty())qWarning()<<"Particle recruitment preparation failed:"<<job.error;
        if(job.error.isEmpty() && !job.cancelled.load(std::memory_order_relaxed)) {
            root->lookup.reset(window()->createTextureFromImage(job.lookup));
            root->targets.reset(window()->createTextureFromImage(job.targets));
            root->lookup->setFiltering(QSGTexture::Nearest);root->targets->setFiltering(QSGTexture::Nearest);
            d->recruited=job.recruited;d->meanRecruitmentDistance=job.meanDistance;
            if(d->phase==Forming && d->startPending)d->formationStart=std::max(qreal(0),d->phaseElapsed);
        }
        d->preparing=false;d->startPending=false;d->appliedRevision=d->revision;root->dataRevision=d->revision;
        const auto &timing=job.timing;
        d->setupStats.insert("pickupMs",timing.pickupMs);d->setupStats.insert("destinationHits",timing.destinationHits);
        d->setupStats.insert("destinationMisses",timing.destinationMisses);d->setupStats.insert("destinationMs",timing.destinationMs);
        d->setupStats.insert("matchingMs",timing.matchingMs);d->setupStats.insert("pickupMotion",job.motion);
        d->setupStats.insert("preparationMs",job.milliseconds);d->setupStats.insert("preparationError",job.error);
        d->setupStats.insert("targetUploadBytes",qint64(job.lookup.sizeInBytes()+job.targets.sizeInBytes()));
        d->setupStats.insert("applyMs",apply.nsecsElapsed()/1.e6);
        QMetaObject::invokeMethod(this,[this]{emit recruitmentChanged();emit frameAdvanced();},Qt::QueuedConnection);
    }
    if (root->glyphRevision != d->glyphRevision) {
        for (auto *glyph : root->glyphs) { root->removeChildNode(glyph); delete glyph; }
        root->glyphs.clear();
        for(auto &draw:root->glyphDraws){root->removeChildNode(draw.node);delete draw.node;}
        root->glyphDraws.clear();
        for (const auto &g : d->glyphs) {
            if(software) {
                auto *opacity = new QSGOpacityNode;
                auto *texture = new QSGSimpleTextureNode;
                texture->setTexture(window()->createTextureFromImage(g.image));
                texture->setOwnsTexture(true); texture->setFiltering(QSGTexture::Linear); texture->setRect(g.rect);
                opacity->appendChildNode(texture); root->appendChildNode(opacity); root->glyphs << opacity;
            } else {
                // Fade through a uniform, keeping the hardware draw tree stable and
                // avoiding per-letter scene graph opacity propagation/visibility changes.
                GlyphDraw draw;draw.texture.reset(window()->createTextureFromImage(g.image));
                draw.texture->setFiltering(QSGTexture::Linear);draw.node=new QSGGeometryNode;
                auto *geometry=new QSGGeometry(attributes(),4,6,QSGGeometry::UnsignedShortType);
                geometry->setDrawingMode(QSGGeometry::DrawTriangles);
                geometry->setVertexDataPattern(QSGGeometry::StaticPattern);
                geometry->setIndexDataPattern(QSGGeometry::StaticPattern);
                auto *vertices=static_cast<Vertex *>(geometry->vertexData());
                const auto uv=draw.texture->normalizedTextureSubRect();
                const QPointF positions[]={g.rect.topLeft(),g.rect.topRight(),g.rect.bottomLeft(),g.rect.bottomRight()};
                const QPointF texCoords[]={uv.topLeft(),uv.topRight(),uv.bottomLeft(),uv.bottomRight()};
                for(int i=0;i<4;++i)vertices[i]={float(positions[i].x()),float(positions[i].y()),0,0,0,0,
                    float(texCoords[i].x()),float(texCoords[i].y()),0,0,-1,-1};
                constexpr quint16 indices[]={0,1,2,2,1,3};
                std::memcpy(geometry->indexData(),indices,sizeof(indices));
                geometry->markVertexDataDirty();geometry->markIndexDataDirty();
                draw.node->setGeometry(geometry);draw.node->setFlag(QSGNode::OwnsGeometry);
                auto *material=new ParticleMaterial;material->palette=draw.texture.get();
                material->appearance={0,0,0,1};
                draw.node->setMaterial(material);draw.node->setFlag(QSGNode::OwnsMaterial);
                root->appendChildNode(draw.node);root->glyphDraws.push_back(std::move(draw));
            }
        }
        root->glyphRevision = d->glyphRevision;
    }
    for (qsizetype i = 0; i < root->glyphs.size(); ++i) root->glyphs[i]->setOpacity(d->fill(d->glyphs[i]));
    for(size_t i=0;i<root->glyphDraws.size();++i) {
        auto *node=root->glyphDraws[i].node;
        auto *material=static_cast<ParticleMaterial *>(node->material());
        material->appearance.setX(d->fill(d->glyphs[qsizetype(i)]));
        node->markDirty(QSGNode::DirtyMaterial);
    }
    // Unrecruited seeds keep their native flow through formation and hold.
    for (auto *batch : root->batches) {
        auto *material = static_cast<ParticleMaterial *>(batch->material());
        // Shared period of the shader harmonics; retain float precision during long runs.
        material->scene = {float(width()), float(height()), float(std::fmod(d->motion, 1256.6370614359173)), float(d->size)};
        material->appearance = {float(d->brightness), float(std::fmod(d->elapsed / d->transition, d->colors.size())),
                                float(d->colors.size()), 0};
        material->swarm = {float(d->depth), float(d->scale), root->targets?float(root->targets->textureSize().height()):0.f, 0};
        material->formation = {d->formationProgress(), float(d->waiting() || !root->targets?Flow:d->phase),
                               float(d->phaseElapsed / d->dissolution), d->dissolveAt};
        material->textColor = {float(d->textColor.redF()), float(d->textColor.greenF()),
                               float(d->textColor.blueF()), float(d->textColor.alphaF())};
        material->solidFill = {float(std::min(d->solidFillStart, d->solidFillEnd)),
                               float(std::max(d->solidFillStart, d->solidFillEnd)),
                               d->solidFillEnabled ? 1.f : 0.f, 0};
        material->palette = root->palette.get();material->lookup=root->lookup.get();material->targets=root->targets.get();
        batch->markDirty(QSGNode::DirtyMaterial);
    }
    return root;
}

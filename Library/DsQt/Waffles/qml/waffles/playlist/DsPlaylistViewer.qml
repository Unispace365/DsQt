pragma ComponentBehavior: Bound

import QtQuick
import Dsqt.Waffles

// Full-stage viewer that plays a playlist of templated slides. Created by DsWaffleStage.openPlaylist
// into the stage's `presentation` layer (z=1), behind the media-viewer layer.
//
// Rendering uses TWO stacked slots so slides can transition (crossfade / slide) rather than cut:
// `_front` shows the current slide; on advance the incoming slide loads into `_back`, the chosen
// transition animates, then `_back` is promoted to front. Templates are chosen from
// `templateByTypeUid` (app-supplied; unmapped slides fall back to DsMediaTemplate).
//
// Transitions:
//   - Built-in: "none" (cut), "fade" (crossfade), "slideLeft", "slideRight".
//   - Per-slide: slide.transition overrides the playlist `defaultTransition`; slide.disableTransition
//     forces "none".
//   - Custom: register customTransitions[name] = function(front, back, durationMs, done) — it
//     animates the two slot Items and MUST call done() when finished. Lets apps add transitions in
//     QML/JS or drive a C++ implementation.
Item {
    id: pv
    anchors.fill: parent

    // Ordered slide descriptors (from DsContentLauncherModel.slidesFor):
    //   { uid, title, kind, typeUid, media, thumbnail, holdTime, disableTransition, transition, record }
    property var slides: []
    property var playlistItem: null
    // ambient = auto-advance on a timer; interactive = manual next/prev.
    property bool ambient: false
    // Pauses slide media and ambient auto-advance; navigation and hotspots remain available.
    property bool paused: false
    property bool playbackSuspended: false
    // typeUid → Component map for slide templates (app-supplied; uids are schema-specific).
    property var templateByTypeUid: ({})
    property Item templateStage: null
    readonly property bool particleFlowWaiting: pv._front.templateItem
        && "_managedFlow" in pv._front.templateItem && pv._front.templateItem._managedFlow
        && !pv._front.templateItem._ownsParticleFlow
    readonly property bool continuousParticleFlow: pv._front.templateItem
        && "continuousParticleFlow" in pv._front.templateItem && pv._front.templateItem.continuousParticleFlow
    property Component fallbackTemplate: Component { DsMediaTemplate {} }

    // --- Transitions ---
    property string defaultTransition: "fade"
    property int    transitionDuration: 500
    // name → function(front, back, durationMs, done). Built-ins handled internally.
    property var    customTransitions: ({})

    property int index: 0
    readonly property int count: pv.slides ? pv.slides.length : 0
    function _slideAt(i) { return (pv.slides && i >= 0 && i < pv.slides.length) ? pv.slides[i] : null; }
    readonly property var currentSlide: pv._slideAt(pv.index)

    signal closeRequested()
    // A slide template may emit playlistRequested(item, record, or uid) for a presentation link.
    signal playlistRequested(var target)
    signal contentRequested(var target)
    signal mediaRequested(var item, var placement)
    focus: true

    // --- Enter/exit crossfade (the WHOLE viewer's opacity, independent of the per-slide
    // transitions). The stage starts a new playlist fading in OVER the still-opaque outgoing one for
    // a clean ambient↔interactive crossfade with no background flash; dismiss() fades it back out. ---
    property int  fadeMs: 400
    property bool _dismissing: false
    opacity: 0
    NumberAnimation {
        id: viewerFade
        target: pv
        property: "opacity"
        duration: pv.fadeMs
        easing.type: Easing.InOutQuad
    }
    function _fadeTo(value) {
        viewerFade.stop();
        if (pv.continuousParticleFlow) {
            pv.opacity = value;
        } else {
            viewerFade.from = pv.opacity;
            viewerFade.to = value;
            viewerFade.start();
        }
    }
    onContinuousParticleFlowChanged: {
        if (pv.continuousParticleFlow && !pv._dismissing) {
            viewerFade.stop();
            pv.opacity = 1;
        }
    }
    property bool _destroyAfterDismiss: false
    signal dismissalReady()
    function prepareDismiss() {
        if (pv._dismissing) return;
        pv._reusingTemplate = false;
        const continuous = pv.continuousParticleFlow;
        const exitMs = pv._front.beginExit();
        pv._dismissing = true;
        advanceTimer.stop();
        if (continuous) {
            particleClose.start();
        } else {
            pv.fadeMs = Math.max(pv.fadeMs, exitMs);
            pv._fadeTo(0);
            fadeClose.interval = pv.fadeMs + 50;
            fadeClose.start();
        }
    }
    function _finishDismiss() {
        pv.dismissalReady();
        if (pv._destroyAfterDismiss) pv.destroy();
    }
    function dismiss() {
        pv._destroyAfterDismiss = true;
        pv.prepareDismiss();
    }
    Timer {
        id: particleClose
        interval: 16
        repeat: true
        onTriggered: {
            if (!pv.continuousParticleFlow || pv._front.templateItem.exitComplete) {
                particleClose.stop();
                pv._finishDismiss();
            }
        }
    }
    Timer { id: fadeClose; onTriggered: pv._finishDismiss() }

    // --- Navigation (loops by wrapping) ---
    function goTo(i) {
        if (pv.count === 0) return;
        const ni = ((i % pv.count) + pv.count) % pv.count;
        if (ni !== pv.index) pv.index = ni;   // → onIndexChanged → _advanceTo
    }
    function next() { pv.goTo(pv.index + 1); }
    function prev() { pv.goTo(pv.index - 1); }

    // Replace CMS descriptors without navigating away from an unchanged slide/template.
    function refreshSlides(updatedSlides, updatedPlaylist) {
        if (pv._dismissing) return;
        if (pv._transitioning) {
            pv._pendingRefresh = { slides: updatedSlides || [], playlist: updatedPlaylist };
            return;
        }
        // A newer refresh can arrive before the deferred transition refresh runs.
        pv._pendingRefresh = null;
        const previous = pv._front.slideData;
        const nextSlides = updatedSlides || [];
        const found = previous && previous.uid ? nextSlides.findIndex(slide => slide.uid === previous.uid) : -1;
        const nextIndex = found >= 0 ? found : Math.max(0, Math.min(pv.index, nextSlides.length - 1));
        const nextSlide = nextSlides[nextIndex] || null;
        const sameTemplate = previous && nextSlide && previous.uid === nextSlide.uid
            && pv._templateFor(previous) === pv._templateFor(nextSlide);
        const templateItem = sameTemplate ? pv._front.templateItem : null;
        const previousCount = pv.count;
        if (templateItem && typeof templateItem.prepareContentRefresh === "function")
            templateItem.prepareContentRefresh();
        pv._refreshingContent = true;
        pv.playlistItem = updatedPlaylist;
        pv.slides = nextSlides;
        pv.index = nextIndex;
        if (sameTemplate) pv._front.slideData = nextSlide;
        pv._refreshingContent = false;
        if (templateItem && typeof templateItem.finishContentRefresh === "function")
            templateItem.finishContentRefresh();
        if (!nextSlide) {
            advanceTimer.stop();
            if (!pv.ambient && pv.templateStage && typeof pv.templateStage.prepareSlideViewers === "function")
                pv.templateStage.prepareSlideViewers(null);
            pv._front.slideData = null;
            pv._back.slideData = null;
            pv._front.slotActive = false;
        } else if (!sameTemplate) {
            pv._advanceTo();
        } else if (previousCount <= 1 || pv.count <= 1 || previous.holdTime !== nextSlide.holdTime) {
            pv._restartAdvance();
        }
    }
    function _applyPendingRefresh() {
        if (pv._transitioning || !pv._pendingRefresh) return;
        const pending = pv._pendingRefresh;
        pv._pendingRefresh = null;
        pv.refreshSlides(pending.slides, pending.playlist);
    }

    function _templateFor(slide) {
        if (slide && slide.typeUid && pv.templateByTypeUid[slide.typeUid])
            return pv.templateByTypeUid[slide.typeUid];
        return pv.fallbackTemplate;
    }
    function _transitionName(slide) {
        if (slide && slide.disableTransition) return "none";
        if (slide && slide.transition) return "" + slide.transition;
        return pv.defaultTransition;
    }

    // --- Two slots (front shows current; back receives the incoming slide during a transition). ---
    property Item _front: slotA
    property Item _back:  slotB
    property real _effectiveTransitionDuration: pv.transitionDuration
    property bool _transitioning: false
    property bool _reusingTemplate: false
    property bool _initialized: false
    property bool _refreshingContent: false
    property var _pendingRefresh: null
    on_TransitioningChanged: if (!pv._transitioning && pv._pendingRefresh) Qt.callLater(pv._applyPendingRefresh)

    component Slot: Item {
        id: slot
        width: pv.width
        height: pv.height
        property var slideData: null
        property bool slotActive: false
        readonly property Item templateItem: templateLoader.status === Loader.Ready ? templateLoader.item : null
        function beginExit() {
            return slot.templateItem && typeof slot.templateItem.beginExit === "function"
                ? Math.max(0, Number(slot.templateItem.beginExit()) || 0) : 0;
        }
        Loader {
            id: templateLoader
            anchors.fill: parent
            sourceComponent: slot.slideData ? pv._templateFor(slot.slideData) : null
            onLoaded: {
                if (!item) return;
                if ("stage" in item) item.stage = Qt.binding(() => pv.templateStage);
                if ("active" in item) item.active = Qt.binding(() => pv.visible && slot.slotActive && !pv._dismissing);
                if ("managesStageViewers" in item) item.managesStageViewers = Qt.binding(() => !pv.ambient);
                if ("slideChangeDuration" in item) item.slideChangeDuration = Qt.binding(() =>
                    pv._transitionName(pv._slideAt(pv.index)) === "none" ? 0 : pv.transitionDuration);
                if ("paused" in item) item.paused = Qt.binding(() => pv.paused);
                if ("playbackSuspended" in item) item.playbackSuspended = Qt.binding(() => pv.playbackSuspended);
                if ("remainingSeconds" in item) item.remainingSeconds = Qt.binding(() =>
                    slot === pv._front && advanceTimer.running
                        ? Math.max(0, advanceTimer.interval / 1000 - pv._advanceElapsed) : -1);
                item.slide = Qt.binding(() => slot.slideData);
            }
        }
        Connections {
            target: templateLoader.status === Loader.Ready ? templateLoader.item : null
            ignoreUnknownSignals: true
            function onSlideChangeFinished() {
                if (slot !== pv._front || !pv._reusingTemplate || pv._dismissing) return;
                pv._reusingTemplate = false;
                pv._transitioning = false;
                pv._restartAdvance();
            }
            function onContentRequested(target) {
                if (slot.slotActive && pv.visible && !pv._dismissing)
                    pv.contentRequested(target);
            }
            function onMediaRequested(item, placement) {
                if (slot.slotActive && pv.visible && !pv._dismissing)
                    pv.mediaRequested(item, placement);
            }
            function onPlaylistRequested(target) {
                if (slot.slotActive && pv.visible && !pv._dismissing)
                    pv.playlistRequested(target);
            }
        }
    }
    Slot { id: slotA }
    Slot { id: slotB }

    // Built-in transition animation (x + opacity channels for both slots).
    ParallelAnimation {
        id: transAnim
        property var pendingDone: null
        NumberAnimation { id: aBackX;  target: null; property: "x";       duration: pv._effectiveTransitionDuration; easing.type: Easing.InOutQuad }
        NumberAnimation { id: aBackO;  target: null; property: "opacity"; duration: pv._effectiveTransitionDuration }
        NumberAnimation { id: aFrontX; target: null; property: "x";       duration: pv._effectiveTransitionDuration; easing.type: Easing.InOutQuad }
        NumberAnimation { id: aFrontO; target: null; property: "opacity"; duration: pv._effectiveTransitionDuration }
        onFinished: { let cb = transAnim.pendingDone; transAnim.pendingDone = null; if (cb) cb(); }
    }

    Component.onCompleted: {
        pv._front.slideData = pv._slideAt(pv.index);
        pv._front.slotActive = true;
        pv._front.opacity = 1; pv._front.x = 0; pv._front.z = 0;
        pv._back.opacity = 0;  pv._back.slotActive = false; pv._back.z = 1;
        pv._initialized = true;
        pv.forceActiveFocus();
        pv._restartAdvance();
        pv._fadeTo(1);
    }

    // Advance to slides[index]. NOTE: read the slide via _slideAt(pv.index) directly, NOT via the
    // derived `currentSlide` binding — inside onIndexChanged that binding can still hold the previous
    // value (handler runs before the binding re-evaluates), which made every advance lag one slide.
    onIndexChanged: if (pv._initialized && !pv._refreshingContent) pv._advanceTo()

    function _advanceTo() {
        const slide = pv._slideAt(pv.index);
        if (!slide) return;
        if (pv._transitioning && !pv._reusingTemplate) { transAnim.stop(); pv._finishTransition(); }   // snap to finish, then go

        advanceTimer.stop();
        if (!pv.ambient && pv.templateStage && typeof pv.templateStage.prepareSlideViewers === "function")
            pv.templateStage.prepareSlideViewers(slide);
        const item = pv._front.templateItem;
        if (pv.visible && item && typeof item.beginSlideChange === "function"
                && typeof item.slideChangeFinished === "function"
                && pv._templateFor(slide) === pv._templateFor(pv._front.slideData)) {
            // Compatible slides share the opaque field, clock and GPU buffers. Only letters change.
            pv._reusingTemplate = true;
            pv._transitioning = true;
            item.beginSlideChange();
            pv._front.slideData = slide;
            return;
        }
        pv._reusingTemplate = false;
        pv._transitioning = false;
        const exitMs = pv._front.beginExit();
        const name = exitMs > 0 ? "fade" : pv._transitionName(slide);
        pv._effectiveTransitionDuration = Math.max(pv.transitionDuration, exitMs);
        pv._back.slideData = slide;
        pv._back.slotActive = true;

        if (name === "none" || !pv.visible || pv._effectiveTransitionDuration <= 0) {
            pv._back.z = 1; pv._front.z = 0;   // incoming on top, swap instantly
            pv._back.opacity = 1; pv._back.x = 0;
            pv._finishTransition();
            pv._restartAdvance();
            return;
        }
        pv._transitioning = true;
        pv._runTransition(name, pv._front, pv._back,
                          function () { pv._finishTransition(); pv._restartAdvance(); });
    }

    function _runTransition(name, front, back, done) {
        if (name && pv.customTransitions[name]) {
            back.z = 1; front.z = 0;
            pv.customTransitions[name](front, back, pv.transitionDuration, done);
            return;
        }
        transAnim.stop();
        const w = pv.width;
        aBackX.target = back;  aBackO.target = back;
        aFrontX.target = front; aFrontO.target = front;

        switch (name) {
        case "slideLeft":   // incoming enters from the right, outgoing exits left
            back.z = 1; front.z = 0;
            back.opacity = 1; front.opacity = 1; back.x = w; front.x = 0;
            aBackO.from = 1; aBackO.to = 1;  aFrontO.from = 1; aFrontO.to = 1;
            aBackX.from = w; aBackX.to = 0;  aFrontX.from = 0; aFrontX.to = -w;
            break;
        case "slideRight":  // incoming enters from the left, outgoing exits right
            back.z = 1; front.z = 0;
            back.opacity = 1; front.opacity = 1; back.x = -w; front.x = 0;
            aBackO.from = 1; aBackO.to = 1;  aFrontO.from = 1; aFrontO.to = 1;
            aBackX.from = -w; aBackX.to = 0; aFrontX.from = 0; aFrontX.to = w;
            break;
        case "fade":
        default:
            // Incoming sits UNDER at full opacity — a solid base, so no background bleeds through
            // where the two slides overlap. The outgoing fades out ON TOP, so it also dissolves away
            // cleanly over the incoming's letterbox (fit) gaps instead of hard-cutting to the
            // background. (Unknown transition names fall through to this.)
            back.z = 0; front.z = 1;
            back.opacity = 1; back.x = 0; front.x = 0;
            aBackO.from = 1; aBackO.to = 1;  aBackX.from = 0; aBackX.to = 0;
            aFrontO.from = 1; aFrontO.to = 0; aFrontX.from = 0; aFrontX.to = 0;
            break;
        }
        transAnim.pendingDone = done;
        transAnim.start();
    }

    // Promote _back → _front and reset the old front (now back) off-screen/hidden.
    function _finishTransition() {
        pv._reusingTemplate = false;
        pv._front.slotActive = false;
        pv._front.opacity = 0; pv._front.x = 0; pv._front.slideData = null;
        const oldFront = pv._front;
        pv._front = pv._back;
        pv._back = oldFront;
        pv._front.opacity = 1; pv._front.x = 0; pv._front.slotActive = true;
        pv._transitioning = false;
    }

    // --- Advance engine ---
    property real fallbackHold: 8
    property real _advanceElapsed: 0
    FrameAnimation {
        running: advanceTimer.running
        onTriggered: pv._advanceElapsed += frameTime
    }
    Timer {
        id: advanceTimer
        repeat: false
        interval: Math.max(1, (pv.currentSlide && pv.currentSlide.holdTime > 0
                                ? pv.currentSlide.holdTime : pv.fallbackHold),
                           pv._front.templateItem && "minimumHoldSeconds" in pv._front.templateItem
                                ? pv._front.templateItem.minimumHoldSeconds : 0) * 1000
        onTriggered: pv.next()
    }
    onParticleFlowWaitingChanged: if (pv._initialized) pv._restartAdvance()
    function _restartAdvance() {
        advanceTimer.stop();
        pv._advanceElapsed = 0;
        if (!pv._dismissing && !pv._transitioning && pv.ambient && pv.visible && !pv.paused && !pv.playbackSuspended && !pv.particleFlowWaiting && pv.count > 1 && pv.currentSlide)
            advanceTimer.start();
    }
    onAmbientChanged: pv._restartAdvance()
    onVisibleChanged: pv._restartAdvance()
    onPausedChanged:  pv._restartAdvance()

    // Interactive keyboard navigation (← / →, PageUp/Down). Ambient ignores manual keys.
    Keys.onPressed: (e) => {
        if (pv.ambient) return;
        if (e.key === Qt.Key_Right || e.key === Qt.Key_PageDown) { pv.next(); e.accepted = true; }
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_PageUp) { pv.prev(); e.accepted = true; }
    }
}

pragma ComponentBehavior: Bound
import QtQuick
import QtTest
import Dsqt.Waffles
import "../../../DsQt/Waffles/qml/waffles/ControllerPlacement.js" as Placement

Item {
    id: root
    width: 1920
    height: 1080
    Component { id: fullscreen; FullscreenController {} }
    Component { id: presentation; PresentationController {} }
    Component { id: whiteboard; Whiteboard { width: root.width; height: root.height; shown: false } }
    Component { id: stageComponent; DsWaffleStage { width: root.width; height: root.height; launcherButtonVisible: false; launcher: null } }

    TestCase {
        name: "ControllerPlacement"
        when: windowShown

        function test_positions_data() {
            return [
                {tag: "top", x: 400, y: 20}, {tag: "bottom", x: 400, y: 480},
                {tag: "left", x: 20, y: 250}, {tag: "right", x: 780, y: 250},
                {tag: "top-left", x: 20, y: 20}, {tag: "top-right", x: 780, y: 20},
                {tag: "bottom-left", x: 20, y: 480}, {tag: "bottom-right", x: 780, y: 480}
            ];
        }
        function test_positions(data) {
            const p = Placement.position(1000, 600, 200, 100, data.tag, 20);
            compare(p.x, data.x);
            compare(p.y, data.y);
            for (const bias of [0, 0.25, 0.5, 1, -0.5, 1.5]) {
                const point = Placement.position(1000, 600, 200, 100, data.tag, 20, bias);
                const clamped = Math.max(0, Math.min(1, bias));
                compare(point.x, Math.round(data.x + (400 - data.x) * clamped));
                compare(point.y, Math.round(data.y + (250 - data.y) * clamped));
            }
        }
        function test_smallBoundsAndFallback() {
            const p = Placement.position(50, 40, 100, 80, "bottom-right", 120);
            compare(p.x, 0);
            compare(p.y, 0);
            compare(Placement.resolve("invalid", "left"), "left");
            compare(Placement.resolveCenterBias(undefined, 0.4), 0.4);
            compare(Placement.resolveCenterBias(NaN, 0.4), 0.4);
            compare(Placement.resolveCenterBias(Infinity), 0);
            compare(Placement.resolveCenterBias("invalid"), 0);
            compare(Placement.resolveCenterBias(-1), 0);
            compare(Placement.resolveCenterBias(2), 1);
            const centered = Placement.position(50, 40, 100, 80, "top-left", 120, 1);
            compare(centered.x, 0);
            compare(centered.y, 0);
        }
        function test_inheritanceAndOverrides() {
            const stage = createTemporaryObject(stageComponent, root);
            verify(stage);
            stage.controllerPosition = "top-left";
            stage.controllerCenterBias = 0.25;
            compare(stage.fullscreenControllerCenterBias, 0.25);
            compare(stage.presentationControllerCenterBias, 0.25);
            compare(stage.whiteboardControllerCenterBias, 0.25);
            stage.presentationControllerCenterBias = 0.75;
            stage.controllerCenterBias = 0.5;
            compare(stage.fullscreenControllerCenterBias, 0.5);
            compare(stage.presentationControllerCenterBias, 0.75);
            compare(stage.whiteboardControllerCenterBias, 0.5);
            stage._showController(null);
            verify(stage._fsController);
            compare(stage._fsController.openingCenterBias, 0.5);
            compare(stage.fullscreenControllerPosition, "top-left");
            compare(stage.presentationControllerPosition, "top-left");
            compare(stage.whiteboardControllerPosition, "top-left");
            stage.presentationControllerPosition = "right";
            stage.controllerPosition = "bottom-right";
            compare(stage.fullscreenControllerPosition, "bottom-right");
            compare(stage.presentationControllerPosition, "right");
            compare(stage.whiteboardControllerPosition, "bottom-right");
            const board = stage.openWhiteboard();
            verify(board);
            compare(board.controllerPosition, "bottom-right");
            compare(board.controllerCenterBias, 0.5);
            compare(board.controls[0].openingCenterBias, 0.5);
            stage.controllerCenterBias = 2;
            compare(stage.fullscreenControllerCenterBias, 1);
            compare(stage.whiteboardControllerCenterBias, 1);
            compare(board.controllerCenterBias, 1);
            stage.controllerCenterBias = -1;
            compare(stage.fullscreenControllerCenterBias, 0);
            compare(stage.whiteboardControllerCenterBias, 0);
            stage.controllerPosition = "invalid";
            compare(stage.fullscreenControllerPosition, "bottom");
            compare(board.controllerPosition, "bottom");
        }
        function test_openingAndReopening_data() {
            const rows = [];
            for (const type of ["fullscreen", "presentation", "whiteboard"])
                for (const placement of ["top", "bottom", "left", "right", "top-left", "top-right", "bottom-left", "bottom-right"])
                    for (const bias of [0, 0.5, 1, -0.5, 1.5])
                        rows.push({tag: type + "-" + placement + "-" + bias,
                            type: type, placement: placement, bias: bias});
            return rows;
        }
        function test_openingAndReopening(data) {
            const board = data.type === "whiteboard";
            const component = board ? whiteboard : data.type === "fullscreen" ? fullscreen : presentation;
            const item = createTemporaryObject(component, root);
            verify(item);
            if (board) {
                item.controllerPosition = data.placement;
                item.controllerCenterBias = data.bias;
            } else {
                item.openingPosition = data.placement;
                item.openingCenterBias = data.bias;
            }
            item.shown = true;
            wait(0);
            const controls = board ? item.controls[0] : item;
            const left = board ? 0 : controls.tabSize / 2;
            const width = board ? controls.width : controls.barWidth + left;
            const height = board ? controls.height : Math.max(controls.barHeight, controls.tabSize);
            const margin = board ? controls.metric("whiteboardEdgeMargin", 32)
                : data.type === "fullscreen" ? controls.dp(120) : controls.sizing.metric("presentationBottomMargin", 120);
            let expected = Placement.position(root.width, root.height, width, height, data.placement, margin, data.bias);
            compare(controls.x - left, expected.x);
            compare(controls.y - (board ? 0 : height / 2), expected.y);
            if (board) controls.moveTo(300, 300);
            else { controls.x = 300; controls.y = 300; }
            item.shown = false;
            const nextBias = data.bias === 1 ? 0 : 1;
            if (board) item.controllerCenterBias = nextBias;
            else item.openingCenterBias = nextBias;
            expected = Placement.position(root.width, root.height, width, height, data.placement, margin, nextBias);
            item.shown = true;
            wait(0);
            compare(controls.x - left, expected.x);
            compare(controls.y - (board ? 0 : height / 2), expected.y);
            verify(controls.x - left >= 0);
            verify(controls.x - left + width <= root.width);
            verify(controls.y - (board ? 0 : height / 2) >= 0);
            verify(controls.y + (board ? height : height / 2) <= root.height);
        }
    }
}

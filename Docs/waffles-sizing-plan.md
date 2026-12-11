# Waffles sizing plan

## Policy

`DsTheme` supplies appearance tokens and global sizing defaults. Each
`DsWaffleStage` resolves those defaults through its own `DsSizing` context.
Components continue to read appearance tokens from `DsTheme` and use the
inherited `DsSizing` context for dimensions and typography. Reuse named
metrics for authored element overrides and add local multipliers where the
component needs them. Public properties that expose resolved logical pixels
keep that meaning.

Stage UI scale and typography settings replace the global defaults when
specified. Component UI/font multipliers multiply the inherited values;
font offsets add. Resolve a font as
`max(1, round(max(1, authoredSize * fontScale + fontSizeOffset) * uiScale))`.
Resolve geometry as `round(authoredSize * uiScale)`. Round once at the end.

Optional canvas-fit compensation divides interface metrics by a positive,
host-supplied canvas-fit factor. It defaults off. The factor excludes user
zoom and OS device pixel ratio. No OS display detection or automatic physical
sizing is included. Media geometry, whiteboard strokes and authored slide
composition retain their own sizing policies.

## Delivery slices

Status: all six delivery slices are implemented, including keyboard typography
and presentation controls.

1. **Shared context and launcher (first slice).** Add `DsSizing`, global font
   defaults, stage overrides, optional compensation and launcher inheritance.
   Preserve launcher `textScale` and resolved dimension properties; add local
   UI scale, font offset and named metrics. Headers, rows, icons and empty-state
   messages follow the same context. Grow rows/tabs for text and retain scrolling
   and elision. Document units, precedence, examples and focused behavior checks.
2. **Viewer chrome and stage buttons.** Replace raw dimensions with named
   button/icon/padding/minimum-target metrics. Use the owning stage context for
   visuals and hit regions. Keep media opening sizes, bounds, aspect fitting and
   fullscreen geometry separate; account for controls' minimum space.
3. **Quick menu.** Supply resolved radii, ring thickness, icons, labels and center
   button metrics through the Waffles wrapper. Keep Core independent of Waffles;
   scale hit regions along with visuals.
4. **Whiteboard toolbar.** Keep the theme colors and glass. Inherit the stage's
   `DsSizing` for toolbar controls, icons, spacing and tooltip fonts. Keep
   minimum targets and scroll the row when it runs out of space. Brush sizes
   remain in canvas coordinates.
5. **Keyboard.** Keep theme appearance and aspect-based geometry. The docked
   keyboard inherits the launcher context and the floating keyboard inherits
   the stage context. Apply inherited font scale, font +/− and named overrides
   to the bundled style's keys, hints, previews, candidates and alternate
   characters. Resolve text against the actual keyboard width so UI scaling
   and canvas fit are applied once.
6. **Presentation templates.** Use stage sizing for playback controls and open
   the controller only on request. Preserve the existing composition sizing
   for authored text by default. An opted-in slide or template applies only
   the effective signed font offset to its authored text.

## Verification

For the first slice, build with the configured Qt 6.12/MSVC kit and run focused
tests for default dimensions, live global/stage/local composition, independent
stages, fit compensation, invalid factors, signed font offsets, element metrics,
font-aware row height and launcher close/reopen behavior. Run relevant existing
launcher and content-state regression tests. Build output and test reports live
under `Library/build`, not alongside source files.

Later slices require narrow behavior checks plus visual and interaction checks
for large fonts, constrained windows, touch targets, keyboard popups, overflow,
media controls and template composition. Real touchscreen acceptance remains a
separate delivery check.

## First-slice validation

The Qt 6.12.0 MSVC x64 Debug build passed. The focused sizing suite reported
7 cases, selected existing launcher regressions 41 cases, and content-state
regressions 19 cases, all passing (counts include suite setup/cleanup).
Default and large-text launcher/search snapshots were inspected using the
offscreen software backend; text wrapping and bounds were usable. This does
not validate GPU glass, effects, or physical touchscreen behavior. No binding
loops or QML assignment errors were reported in these final test runs.

## Viewer-chrome and stage-button validation

The Qt 6.12.0 MSVC x64 Debug build passed. The expanded focused sizing suite
reported 11 cases, selected viewer/PDF/fullscreen/idle regressions 53 cases, and
content-state regressions 19 cases, all passing with no skips (counts include
suite setup/cleanup). The focused suite checks independent stages, inherited
and individual metrics, font-aware title/counter sizing, unchanged media
geometry, compensated button sizes, close/fullscreen actions, horizontal media
scrolling, vertical corner-button scrolling and launcher reopening.

Default and large-font chrome snapshots were inspected with the offscreen
software renderer. GPU glass/effects and physical touchscreen acceptance remain
unverified. The media regression run required materializing `sample.pdf` and
`earth.gif` from the local Git LFS cache; their Git revisions are unchanged.
Runtime logs include remaining example-icon LFS warnings and Qt Virtual Keyboard
teardown diagnostics; no binding loops or errors in the migrated chrome QML
were reported.

## Quick-menu close repair

The close button's bundled SVGs were unmaterialized LFS pointers, and its target
collapsed with the failed image. Core assets were restored from the local cache.
Core now rejects pointer SVGs during configuration; regression checks decode the
bundled menu images and cover mouse/touch taps at the enlarged target edges.
The close control now has a contrasting 72-unit circular target, a 40-unit normal
icon and a 64-unit pressed visual, with explicit size overrides. All 24 selected
menu regression cases pass. Full per-stage circular-menu sizing is implemented in the next slice below.

## Quick-menu sizing and E-menu debug controls

The Waffles quick-menu wrapper resolves geometry, hit regions, labels, action
icons, close controls, strokes, edge clamping and touch-cluster distances through
its stage context. Local menu multipliers and authored element/action overrides
remain available. Minimum radii grow to accommodate the close target and text.
Core consumes resolved configuration and retains standalone defaults.

`DsAppBase.sizingDebugView` supplies an optional window from a separate module.
ECPresenter connects `DsSizingDebugWindow` to its active stage. Open it through
E → Tools → Waffles Sizing. Session-only overrides preview UI/font scales,
signed font offsets, compensation and individual metrics. Reset clears previews
without replacing authored settings bindings. Global defaults still come from
DsTheme/settings; this window targets the connected stage.

Validation: Qt 6.12/MSVC x64 Debug and Release builds passed. The final sizing
suite passed 14 cases, including compensated menu geometry, live element/action
overrides, preview reset via its button, and the actual E-menu window lifecycle.
The selected menu regressions passed 24 cases. A separate Direct3D 11 bundled-menu
render check passed 3 cases and its screenshot was inspected. Counts include
suite setup/cleanup. The debug-window layout was also inspected. No binding loops
or QML assignment errors appeared in the final sizing run. Optional Bridge/Touch
module warnings in that isolated test fixture are expected.

The refreshed local SDK was installed in ECPresenter's `build/dsqt-validation`;
its Release app rebuilt and was packaged into
`build/verification/stage-sizing-debug-20261209/Release`. The deployment check
passed with no missing dependencies, architecture errors, external Qt modules,
startup errors or image errors. Physical touchscreen acceptance remains pending.

## Whiteboard toolbar validation

The Qt 6.12/MSVC x64 Debug sizing suite passed 15 cases and the selected
whiteboard and menu regression suite passed 7 cases, including setup and
cleanup. Checks cover canvas-fit compensation, live stage and toolbar metric
overrides, touch scrolling without drawing, keyboard focus of offscreen tools,
and closing and reopening the board with its chosen stroke width. The mouse
and touch regressions also cover dragging the toolbar and drawing on the board.
The focused toolbar check passed under Direct3D 11, and the narrow toolbar
with keyboard focus on Close was inspected.

## Keyboard typography validation

The Qt 6.12/MSVC x64 Debug sizing suite passed 16 cases with the embedded Qt
Virtual Keyboard plugin enabled. The keyboard case checks both hosts at half
canvas fit, a launcher font multiplier, signed font offsets, per-role overrides,
large key label fitting, the E-menu preview context and switching between docked
and floating keyboards in both directions. The stage waits for the outgoing
panel's destruction before allowing its replacement to register with Qt.

Floating keyboard drag and input blocking passed with simulated mouse and
touch. Launcher search and on-screen key entry passed with mouse and with
touch in separate runs. The touch case missed the initial Search tab tap
when run after the mouse case in the same offscreen process. The same touch
case passed in isolation.

## Presentation controls and template typography validation

The Qt 6.12/MSVC x64 Debug sizing suite and selected playlist regressions each
passed 17 cases, including setup and cleanup. Checks cover hidden startup and
playlist replacement, showing and hiding the controller with its shortcut,
stage compensation and named metrics, navigating with the Next button, and
positive and negative authored font adjustments. The fixture also checks that
the default slide retains its font size and content bounds.

The focused test passed with Direct3D 11, and the scaled controller was
inspected. Playback checks used the fixture video restored from its local Git
LFS cache. The paused-playlist test emitted a delayed media-viewer warning
while still passing.

# Mouse touch simulation

`DsAppBase` enables mouse touch simulation by default. Set `mouseTouchEnabled: false`
to disable it. Other Qt Quick windows can opt in with `DsMouseTouch { window: myWindow }`
from `Dsqt.Core`.

- Hold **Shift** and press/drag the left mouse button for five contacts on a 40-pixel
  radius around the cursor. The quick menu receives these through its normal touch
  cluster handling; there is no separate Shift-click menu shortcut.
- Hold **Ctrl** and press/drag for two contacts mirrored around a fixed center,
  matching DsCinder. Move away from the center to zoom in, toward it to zoom out,
  or around it to rotate. The center begins 40 pixels right and down from the cursor.
- **Ctrl+Shift** uses two contacts with twice the initial spacing, as in DsCinder.

Numbered cyan rings show the active simulated contacts and follow the gesture.
They disappear on release or cancellation. Set `mouseTouchIndicatorsVisible: false`
to hide them in `DsAppBase`. For a custom window, bind `DsMouseTouchOverlay.points`
to `DsMouseTouch.touchPoints` and size the overlay to the window.

The mode stays fixed until the left mouse button is released, even if the modifier
is released first. Focus loss, window hiding, lost mouse capture, disabling the
simulator, or calling `cancel()` cancels the gesture without selecting a menu item.
Ordinary mouse clicks and right-click quick-menu access continue to work normally.

The simulator uses Qt's private QPA input API (`Qt6::GuiPrivate`) to feed contacts
through the normal Qt Quick touch delivery pipeline. Build with matching Qt private
headers. Coordinates are converted to native screen pixels for high-DPI displays.

Verification: `test_ds_mouse_touch` covers point counts/positions, modifier release,
mirrored movement, a real `PinchHandler`, ordinary clicks, and cancellation/restart.
The Playlist tests exercise five-finger quick-menu activation and cancellation using
the same simulator installed on their test window.

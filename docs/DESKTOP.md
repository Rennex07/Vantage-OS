# Desktop

The first boot uses 800×480 horizontal. In Console, run `mode portrait` for
480×800, `mode horizontal` or `mode landscape` for 800×480, or `mode` to
check the current layout. The desktop, Console keyboard, and Pi input
coordinates update immediately.

Changes save as soon as you run the command. The simulator saves to the
host user's preferences. The Pi saves to `/ram/.display-mode` when persistent
SD storage is mounted. Without SD storage, Pi mode changes last for the
current boot. Simulator launch flags `--portrait` and `--landscape` override
the starting layout for that launch.

The simulator uses the same layout coordinates as Pi and draws to a 1600×960
or 960×1600 raster. Drag the window edge to resize while preserving its
aspect ratio. Text uses antialiased JetBrains Mono masks. Desktop icons are
drawn from outlines, and the wallpaper comes from the full-color source.
The simulator assets and font license are in `sim/assets`. Run
`tools/desktop_assets.py` with the original wallpaper, the JetBrains Mono
Regular font, and the asset directory to regenerate the simulator bitmaps.

Home shows the Contours wallpaper, top status bar, and a centered frosted
dock with four rounded-square icons.

Tap the system icons in the upper right or press **I** from Home to open
Quick Settings. The Wi-Fi, Bluetooth, and USB tiles show device status and open
their corresponding views. Press Escape or tap outside the panel to close it.
The dock opens Console, Files, Network, and Bluetooth from left to right.
Keys **1–4** also open them. Files, Network, and Bluetooth use side-by-side
panels. The landscape keyboard has four rows and sits below the transcript in
Console. Tap **123** for numbers and punctuation, **Shift** for alternate
punctuation, and **ABC** to return to letters.

## Workspaces

Tap **1**, **2**, or **3** in the status bar or Console header to switch
workspaces. **F1**, **F2**, and **F3** do the same with a PC or Pi USB keyboard.
On a multitouch screen, swipe left or right with **three fingers** to switch
to the next or previous workspace. Pinch inward with **two fingers** to zoom
out. Drag the large preview sideways, scroll, or tap a workspace number in
the overview to browse. Tap the centered preview or press **Enter** to open
it. The active workspace number and **F4** also open the overview. Press
**Esc** to return to your workspace.
In Console, start gestures above the on-screen keyboard.

Each workspace remembers its foreground view and has its own Console
transcript, working directory, and editor. Console jobs continue when their
workspace is hidden. The Wi-Fi and USB devices are shared, and a Wi-Fi
password prompt returns to Network when you switch away.
The overview saves a thumbnail when you leave a workspace. The Windows
simulator uses Precision Touchpad APIs when available, with **Ctrl+scroll
down** and **F4** as alternatives for opening the overview. **F1–F3** go
directly to a workspace.

## Motion

An app or popup first compresses at its entry point. The compact surface moves
at a fixed size, then expands at its destination. Closing reverses those
phases. Workspaces slide along the direction of the switch.
The tray toggle can reverse an in-progress Quick Settings animation.
Popup transitions take about 336 ms. The surface reveals the content within
its rounded bounds as it unfolds. Text and icons keep their final scale
with a short offset that settles as the content appears. The renderer captures
the two scenes once and composites them during the transition. The event loop
requests frame ticks while a transition is active and waits when idle.

On Pi, the wallpaper, larger glass passes, and transition composition can use
all four cores through the scheduler's synchronous worker batches. Workers
return the surface before scanout. The V3D backend can present the completed
frame when it passes the boot self-test and the scanout page is eligible.

## Drawing glass

Draw the backdrop first, call `sys_canvas_glass` on the target rectangle,
then draw text and icons over it. For example:

```c
CanvasGlass panel = {
    .x = 180, .y = 32, .width = 292, .height = 224,
    .radius = 18, .blur = CANVAS_BLUR_STRONG,
    .tint = RGB(38, 29, 58), .opacity = 102, .rim = 1
};
sys_canvas_glass(&panel);
```

The function takes a snapshot of the pixels it needs from the current canvas
and applies a separable binomial approximation of Gaussian blur before
painting the rounded rectangle. `CANVAS_BLUR_SOFT` suits narrow strips, and
`CANVAS_BLUR_HEAVY` gives the dock a broader blur than the status panel.
Set `opacity` and `rim` to zero for blur alone, or set `CANVAS_BLUR_NONE`
to draw the translucent tint and rim without blur. The radius can be zero for
a rectangle or half the height for a pill, up to 64 pixels and no more than
half either dimension. Requests outside the canvas or with invalid settings
return zero. The effect samples the current draw surface, so redraw the
backdrop before repeating it at the same position.

`CANVAS_BLUR_FROSTED` gives large panels a wider blur. Use
`CANVAS_RIM_FROSTED` for the thicker white outline on back and Home controls.

`sys_canvas_overlay` draws transparent 8×16 bitmap-font text or a 16×16
single-color icon mask. `CANVAS_OVERLAY_SYMBOL` draws an antialiased desktop
symbol at the chosen size. `sys_canvas_wallpaper` draws the wallpaper at the
current canvas size. The Pi embeds the RGB565 assets from `kernel/ui/assets`
as indexed images within its shared executable mapping.

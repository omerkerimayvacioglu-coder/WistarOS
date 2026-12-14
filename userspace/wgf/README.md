# WGF userspace library

`wgf.h` is WistarOS's public C drawing API. It provides XRGB8888 surfaces,
clipped primitives, antialiased text, vector icons, damage tracking, and
present callbacks.
`wgf_app.h` adds the WistarOS app adapter: initialize a GUI surface, present
dirty pixels through the kernel GUI syscall, and receive typed input events.

The build produces `userspace/libwgf.a` once and links it into every app in
`apps/`. Notepad, File Manager, File Reader, and File Writer all use the same
surface, event, text, icon, and present APIs. The font coverage atlas is
generated from Adwaita Sans and distributed under the SIL Open Font License;
the license is in `assets/fonts/ADWAITA-SANS-OFL.txt`.

Each foreground app draws into its own page-aligned userspace surface. The
kernel validates and copies damage into the display backbuffer, composites the
pointer, and submits one merged region through the kernel GPU driver. Apps
never access GPU MMIO or DMA queues. WGF rasterizes glyphs and shapes on the
CPU; VirtIO-GPU 2D transfers and presents pixels. Hardware shape/text
rasterization requires a future 3D/virgl backend.

Example setup:

```c
static wgf_app_t app;
if (wgf_app_init(&app, pixels, width, height, pitch) != WGF_OK)
    return -1;

wgf_context_t *canvas = wgf_app_context(&app);
wgf_rect_t rect = { 20, 20, 120, 40 };
wgf_fill_rect(canvas, &rect, 0xff315e5b);
wgf_app_present(&app);
```

The kernel build does not link the WGF renderer or app framework. It reuses
the read-only font atlas for desktop text; only the rectangle layout in
`include/wgf_rect.h` crosses the syscall/driver boundary. The old
`graphics/gui.c` sources remain outside the kernel build as legacy code.

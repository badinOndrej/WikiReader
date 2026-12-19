#include "app.h"

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
#ifndef WIKI_SIMULATOR
    // Request 24-bit RGB framebuffer on color PocketBook devices (Kaleido);
    // monochrome PocketBooks fall back cleanly to their native 8-bit canvas.
    InitInkview(TASK_FB_RGB24);
#endif
    InkViewMain(main_handler);
    return 0;
}

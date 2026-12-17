// PocketOS — toolchain smoke test. Replaced by the real app in Phase 0.
#include <3ds.h>
#include <citro2d.h>

int main()
{
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();

    C3D_RenderTarget* top    = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget* bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);

    C2D_TextBuf buf = C2D_TextBufNew(256);
    C2D_Text title, hint;
    C2D_TextParse(&title, buf, "PocketOS");
    C2D_TextParse(&hint, buf, "Toolchain OK - press START to exit");
    C2D_TextOptimize(&title);
    C2D_TextOptimize(&hint);

    const u32 bgTop    = C2D_Color32(0xEE, 0xF3, 0xF8, 0xFF);
    const u32 bgBottom = C2D_Color32(0xD8, 0xE4, 0xEE, 0xFF);
    const u32 accent   = C2D_Color32(0x1C, 0xB5, 0xD8, 0xFF);
    const u32 ink      = C2D_Color32(0x2A, 0x34, 0x40, 0xFF);

    while (aptMainLoop())
    {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;

        touchPosition touch;
        hidTouchRead(&touch);
        bool touching = hidKeysHeld() & KEY_TOUCH;

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

        C2D_TargetClear(top, bgTop);
        C2D_SceneBegin(top);
        C2D_DrawRectSolid(0, 0, 0, 400, 20, accent);
        C2D_DrawText(&title, C2D_WithColor, 140, 100, 0, 1.2f, 1.2f, ink);

        C2D_TargetClear(bottom, bgBottom);
        C2D_SceneBegin(bottom);
        C2D_DrawText(&hint, C2D_WithColor, 20, 110, 0, 0.6f, 0.6f, ink);
        if (touching)
            C2D_DrawCircleSolid(touch.px, touch.py, 0, 8, accent);

        C3D_FrameEnd(0);
    }

    C2D_TextBufDelete(buf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}

// What a picture wider than 4:3 needs besides RT64's Aspect Ratio Expand, which widens the 3D: a camera's view drawn to
// the window's edges, its 3D moving with the board under it. The engine's patches/camera_view.c says how; here are
// Mario Party 2's two functions that start a camera's view, src/20C70.c's func_800204C0_210C0 (its viewport and
// projection) and func_8002064C_2124C (its scissor). A board pans its 3D by moving its camera's viewport
// (src/51630.c's func_80053230_53E30, which sets camera 0's with CameraViewportSet and the background's scroll with
// func_80050E84_51A84).
//
// A camera keeps its scissor as four floats, which the game writes in 10.2 fixed point, and camera_view.c takes whole
// pixels. A camera whose scissor's sides are whole pixels, the whole screen's or the border's, is widened, its top and
// bottom to the pixel at or above the game's where they have a part of one. So is a view inside a scene's margin
// (margin_view): Shell Shocked's four quarters, which the game draws inside a margin of 24 pixels at the screen's
// sides, black under a TV's overscan, and which a wide window drew inside a margin as much wider, reach the window's
// sides, the 3D seeing further to each side, the lines between them and above and below them the game's, and so does
// the winner's view as it grows over the others at the end and once it fills the margin, and so do the two halves of
// Filet Relay and Dungeon Dash, side by side, each from the window's side to its centre. Any other keeps the game's
// scissor as it writes it, and, but for a cut of nearly the whole screen's width (OVERSCAN), starts a pass of RT64's
// own (new_pass). RT64 widens a 3D view with the window only where it spans the width of all that the pass it is drawn
// in draws, and the frame's first pass holds the clear of the whole screen to the background's colour
// (func_800295D4_2A1D4, after the depth buffer's): the first camera's first models, drawn in it, were fitted to 4:3
// under a scissor widened with the rest. Shell Shocked's top-left quarter, the first of its four cameras, drew its
// floor and sky three quarters as wide as the quarter, at its right side, with black at its left where the fence, drawn
// in a later pass, went on across. The other quarters, and the first one's later models, were each in a pass of their
// own already. A scene drawn at 4:3 (board_back.c) starts none, so its 3D stays inside 4:3, and nor does overlay 0x48's
// camera, 8 pixels inside the screen at each side, which camera_view.c keeps at 4:3. A view of a scene drawn at 4:3
// whose side is cut exactly OVERSCAN in from the screen's, where the game cuts its cameras' outer sides (x 8, 312), is
// drawn to the screen's side instead, as camera_view.c draws a camera cut OVERSCAN in all round in a 4:3 scene: what a
// TV hid there, a wide window shows beside 4:3's edge, and the 3D ended 8 pixels short of it, dark strips beside it.
//
// Some of what the game draws in 2D, its sprites (SprDisp), it draws only where DispCheck finds them on the screen: a
// corner of the sprite's quad (SprDispCheck's, in screen pixels) inside 320x240, or an edge across it. DispCheck here
// keeps a sprite whose quad's bounds reach a screen half as wide again at each side (x from -160 to 480: a picture up
// to 8:3, wider than 21:9), and on the right as far again (to 640) for one the engine's src/hud.cpp has moved right
// by as far as the window reaches past 4:3 (us.toml's SprDisp hook, for PutSprite, which cuts a texture rectangle off
// at x 0); a sprite past 4:3's sides is drawn only where the window is wider than 4:3. A board's
// ground is no sprite but its background's tiles (background.c).

#include "patches.h"
#include "rt64_extended_gbi.h"
#include "../lib/mario-party-engine/patches/camera_view.h"
#include "../lib/mario-party-engine/patches/board_back.h"

#define SCREEN_WIDTH 320
// A scissor at least this close to both of the screen's sides, in pixels: a cut of the whole screen, not one view of
// several.
#define OVERSCAN 8
#define SCREEN_HEIGHT 240
#define WIDE_LEFT -160.0f
#define WIDE_RIGHT 640.0f
// The depth buffer, where the game points the RDP's depth image every time it sets it (func_800295D4_2A1D4).
#define DEPTH_IMAGE 0x003D0800
// The frames in flight, each with its own viewport and matrices in a camera.
#define FRAMES 4

typedef struct {
    Mtx projection;
    Mtx modelview;
} CameraMatrices;

// A camera (src/20C70.c's, 0x2B8 bytes): what func_800204C0_210C0 and func_8002064C_2124C read.
typedef struct {
    /* 0x000 */ u16 persp_norm; // guPerspective's, from func_800203DC_20FDC
    /* 0x002 */ u8 unk_002[0x30 - 0x02];
    /* 0x030 */ f32 viewport_scale[3]; // CameraViewportSet's, in quarter pixels
    /* 0x03C */ f32 viewport_trans[3];
    /* 0x048 */ u8 unk_048[0x58 - 0x48];
    /* 0x058 */ Vp viewports[FRAMES]; // the frame's (D_800FFFD6_100BD6) as func_800204C0_210C0 writes it
    /* 0x098 */ f32 scissor[4];       // CameraScissorSet's: left, top, right, bottom
    /* 0x0A8 */ u8 unk_0A8[0xB8 - 0xA8];
    /* 0x0B8 */ CameraMatrices matrices[FRAMES];
} Camera;

_Static_assert(__builtin_offsetof(Camera, viewports) == 0x58, "Camera's viewports");
_Static_assert(__builtin_offsetof(Camera, scissor) == 0x98, "Camera's scissor");
_Static_assert(sizeof(Camera) == 0x2B8, "Camera's size");

extern Camera* D_800C9B80_CA780;

// How much wider than the game draws it the scene playing draws its 3D, about the screen's middle (widescreen_overlay):
// Deep Sea Salvage's (overlay 0x3C) rocks, at both sides of its sea, are 3D that ends about 2 pixels short of 4:3's
// edges, where a TV's overscan hid it, and the 2D sea behind them showed in strips 3 to 6 of a 1280x720 window's
// pixels wide beside them, down the whole height of the rocks. 2% wider reaches 4:3's edges with a pixel to spare,
// and what goes past them is under the black at its sides; the sea's 3D and the subs in it are drawn as much wider.
#define DEEP_SEA_WIDER 1.02f
static f32 scene_wider = 1.0f;

void mp_model_camera(s32 camera, Mtx* view, Mtx* projection);
// The frame being built, of FRAMES.
extern s16 D_800FFFD6_100BD6;

// A scissor's edge as the game writes it, in 10.2 fixed point.
static s32 fixed(f32 edge) {
    return (s32)(edge * 4.0f) & 0xFFF;
}

static s32 widened(Camera* camera) {
    s32 left = fixed(camera->scissor[0]);
    s32 right = fixed(camera->scissor[2]);

    return !((left | right) & 3) && camera_view_widened(left >> 2, right >> 2);
}

// The margin a scene draws all its views inside, in pixels at each side of the screen, black where a TV's overscan hid
// it (widescreen_overlay): Shell Shocked's (overlay 0x22), 24, its four quarters x 24 to 159 and 161 to 296, and the
// winner's view, grown over the others as it ends, to 26 or 24 to 296. 0 in any other scene.
#define SHELL_SHOCKED_MARGIN 24
static s32 scene_margin = 0;
// Whether the scene splits the screen into two views side by side, each a team's, its cameras' scissors x 0 to 160
// and 160 to 320 (widescreen_overlay): Filet Relay's (overlay 0x16) and Dungeon Dash's (0x1F). What the game draws
// over the line between them, Filet Relay's meter column and Dungeon Dash's chain, stays in the middle.
static s32 scene_halves = FALSE;

// A camera's left and right edges in whole pixels, in a scene with a margin: stretched from the screen's middle so
// that the margin's edges are the screen's sides, which a wide window draws at its own (margin_scissor). A quarter's
// outer edge goes to the side, its edge 1 pixel from the middle stays there (159 is 158.8), so the line between the
// quarters is the game's, and the winner's view grows to the window's sides through every step, its left edge 2 pixels
// inside where the game draws it at 26. A camera of the whole screen (widened) is widened before this is asked. A
// picture no wider than 4:3 (Original, or the window's own shape) keeps the game's margin, as a TV showed it.
// A half of a scene split side by side (scene_halves) is the same with no margin: its edges the game's, its outer one
// at the screen's side and so at the window's, its inner one at the screen's middle and so at the window's centre,
// each half as wide as half the window, its 3D centred in it and seeing further to each side.
// The picture's shape the game plays by (src/game/recomp_api.cpp): 16:9 during netplay, whatever the window.
f32 mp_play_aspect_ratio(void);
static s32 margin_view(Camera* camera, s32* left, s32* right) {
    f32 stretch, edges[2];
    s32 i;

    if (((scene_margin == 0) && !scene_halves) || board_back_4x3() || (mp_play_aspect_ratio() <= 4.0f / 3.0f + 0.01f)) {
        return FALSE;
    }
    if (scene_halves) {
        *left = fixed(camera->scissor[0]);
        *right = fixed(camera->scissor[2]);
        if (((*left | *right) & 3) || !camera_view_split(*left >> 2, *right >> 2)) {
            return FALSE;
        }
        *left >>= 2;
        *right >>= 2;
        return TRUE;
    }
    stretch = (f32)(SCREEN_WIDTH / 2) / (SCREEN_WIDTH / 2 - scene_margin);
    edges[0] = fixed(camera->scissor[0]) / 4.0f;
    edges[1] = fixed(camera->scissor[2]) / 4.0f;
    for (i = 0; i < 2; i++) {
        edges[i] = SCREEN_WIDTH / 2 + (edges[i] - SCREEN_WIDTH / 2) * stretch;
        edges[i] = (edges[i] < 0.0f) ? 0.0f : (edges[i] > SCREEN_WIDTH) ? SCREEN_WIDTH : edges[i];
    }
    *left = (s32)(edges[0] + 0.5f);
    *right = (s32)(edges[1] + 0.5f);
    return *left < *right;
}

// Dungeon Dash's haze: each half of the screen has a sprite over it (func_801077C8_1C3348_DungeonDash), a 32x32 frame
// scaled 5 by 7.5 to the half's 160x240 at x 0 or 160, drawn at alpha 0x20, which greys the dungeon's dark to 32 and
// lightens its floor by as much. Where a half reaches the window's side (margin_view), its 3D past 4:3 had none and was
// darker, with a straight edge down it at 4:3's. From us.toml's hook at the start of the function that runs the haze's
// object every frame (func_801078BC_1C343C_DungeonDash), the half's sprite reaches the window's side with it, its inner
// edge still at the screen's middle, and goes back to the game's place and size where the half does.
#define HAZE_FRAME 32.0f
extern void SprPosSet(s16 group, s16 index, s16 x, s16 y);
extern void SprScaleSet(s16 group, s16 index, f32 x, f32 y);

void widescreen_dash_haze(u8* object) {
    s32 side = object[0x4D];
    s16 sprite = ((s16*)0x8010B2B2)[side];
    s32 out = 0;

    if (scene_halves && !board_back_4x3() && (mp_play_aspect_ratio() > 4.0f / 3.0f + 0.01f)) {
        out = (s32)(SCREEN_HEIGHT / 2 * mp_play_aspect_ratio() - SCREEN_WIDTH / 2 + 0.999f);
    }
    SprPosSet(sprite, 0, (side == 0) ? -out : SCREEN_WIDTH / 2, 0);
    SprScaleSet(sprite, 0, (SCREEN_WIDTH / 2 + out) / HAZE_FRAME, SCREEN_HEIGHT / HAZE_FRAME);
}

RECOMP_PATCH void func_800204C0_210C0(s16 index, Gfx** gfx) {
    Camera* camera = &D_800C9B80_CA780[index];
    CameraMatrices* matrices = &camera->matrices[D_800FFFD6_100BD6];
    Vp* viewport = &camera->viewports[D_800FFFD6_100BD6];
    s32 left, right, view;

    // @recomp The scene's 3D as much wider as it is drawn (scene_wider).
    viewport->vp.vscale[0] = (s16)(camera->viewport_scale[0] * scene_wider);
    viewport->vp.vscale[1] = (s16)camera->viewport_scale[1];
    viewport->vp.vscale[2] = (s16)camera->viewport_scale[2];
    viewport->vp.vtrans[0] = (s16)camera->viewport_trans[0];
    viewport->vp.vtrans[1] = (s16)camera->viewport_trans[1];
    viewport->vp.vtrans[2] = (s16)camera->viewport_trans[2];

    // @recomp A widened camera's viewport in the middle, what it was moved by in its projection. A view inside a
    // scene's margin (margin_view) on the engine's split screen's viewport from the window's centre, its middle first
    // moved as far as the middle of the piece the engine widens is from the game's, so that its 3D stays centred in it:
    // Shell Shocked's top-left quarter, x 24 to 159 about its viewport's middle at 92, as the piece from 0 to 159,
    // about 80.
    view = widened(camera);
    if (!view && margin_view(camera, &left, &right)) {
        viewport->vp.vtrans[0] +=
            (s16)(2 * (left + right) - (fixed(camera->scissor[0]) + fixed(camera->scissor[2])) / 2);
        view = CAMERA_VIEW_SPLIT;
    }
    camera_view_projection(gfx, index, viewport, camera->persp_norm, &matrices->projection, view);
    gSPMatrix((*gfx)++, (u32)&matrices->modelview + 0x80000000, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    // @recomp A cut of the camera to another shot, its models not interpolated across it.
    mp_model_camera(index, &matrices->modelview, &matrices->projection);
}

// The pass RT64 draws in ended, and a new one started at the next thing drawn: RT64 starts one where the depth image
// changes, as it does where the game clears the depth buffer. The depth image, set away and back, is the same.
static void new_pass(Gfx** gfx) {
    gDPPipeSync((*gfx)++);
    gDPSetDepthImage((*gfx)++, 0);
    gDPSetDepthImage((*gfx)++, DEPTH_IMAGE);
}

// A view inside a scene's margin cut at its edges as the engine's split screen cuts a piece of it
// (camera_view_split_scissor), which draws a triangle of no area under the whole screen's scissor first so that RT64's
// pass is the screen's width: with it, three of Shell Shocked's four quarters, and the winner's view, drew their floors
// black with coloured dashes in place of the checks, in Original as in Expand: only the first quarter's were right.
// Each view here starts a pass of its own (new_pass) instead. An edge from the window's centre, as far from the
// screen's middle as across the console's screen times how much wider than 4:3 the views are drawn (the window's, or
// the scene's widest where that is narrower, as the engine's projection takes it); at the screen's side, while they are
// as wide as the window, the window's edge itself.
static s32 margin_edge(s32 x, f32 times, f32 window, u16* origin) {
    if ((times >= window) && ((x == 0) || (x == SCREEN_WIDTH))) {
        *origin = (x == 0) ? G_EX_ORIGIN_LEFT : G_EX_ORIGIN_RIGHT;
        return 0;
    }
    *origin = G_EX_ORIGIN_CENTER;
    return (s32)((x - SCREEN_WIDTH / 2) * times);
}

static void margin_scissor(Gfx** gfx, s32 left, s32 top, s32 right, s32 bottom) {
    f32 window = mp_play_aspect_ratio() / (4.0f / 3.0f);
    f32 widest = board_back_widest() / (4.0f / 3.0f);
    f32 times = ((widest > 1.0f) && (widest < window)) ? widest : window;
    u16 left_origin, right_origin;
    s32 left_x = margin_edge(left, times, window, &left_origin);
    s32 right_x = margin_edge(right, times, window, &right_origin);

    new_pass(gfx);
    gEXEnable((*gfx)++);
    gEXSetScissor((*gfx)++, G_SC_NON_INTERLACE, left_origin, right_origin, left_x, top, right_x, bottom);
}

RECOMP_PATCH void func_8002064C_2124C(s16 index, Gfx** gfx) {
    Camera* camera = &D_800C9B80_CA780[index];
    s32 left = fixed(camera->scissor[0]);
    s32 top = fixed(camera->scissor[1]);
    s32 right = fixed(camera->scissor[2]);
    s32 bottom = fixed(camera->scissor[3]);
    s32 margin_left, margin_right;

    // @recomp The whole screen, or the border, to the window's edges.
    if (widened(camera)) {
        camera_view_scissor(gfx, left >> 2, top >> 2, right >> 2, bottom >> 2);
        return;
    }
    // @recomp A view inside a scene's margin to the window's sides, its edge at the screen's middle where the game has
    // it.
    if (margin_view(camera, &margin_left, &margin_right)) {
        margin_scissor(gfx, margin_left, top >> 2, margin_right, bottom >> 2);
        return;
    }

    // @recomp A view of a scene drawn at 4:3, at each side cut exactly OVERSCAN in from the screen's, to the screen's.
    if (board_back_4x3()) {
        if (left == OVERSCAN * 4) {
            left = 0;
        }
        if (right == (SCREEN_WIDTH - OVERSCAN) * 4) {
            right = SCREEN_WIDTH * 4;
        }
    }
    // @recomp Its 3D widened as its own, not fitted to 4:3 with what the frame drew before it.
    if (!board_back_4x3() && (left > OVERSCAN * 4 || right < (SCREEN_WIDTH - OVERSCAN) * 4)) {
        new_pass(gfx);
    }
    gDPSetScissorFrac((*gfx)++, G_SC_NON_INTERLACE, left, top, right, bottom);
}

// A sprite's projected quad, its corners in screen pixels: on the screen (1) or not (0), against the wide screen above.
RECOMP_PATCH s32 DispCheck(Vec2f* corners) {
    f32 left = corners[0].unk_00;
    f32 right = left;
    f32 top = corners[0].unk_04;
    f32 bottom = top;
    s32 i;

    for (i = 1; i < 4; i++) {
        f32 x = corners[i].unk_00;
        f32 y = corners[i].unk_04;
        if (x < left) left = x;
        if (x > right) right = x;
        if (y < top) top = y;
        if (y > bottom) bottom = y;
    }
    return (left < WIDE_RIGHT) && (right >= WIDE_LEFT) && (top < SCREEN_HEIGHT) && (bottom >= 0.0f);
}

// The scenes the game draws at 4:3 whatever the window's width, by their overlay (OvlLoad, overlays.c, calls
// widescreen_overlay as each loads): the engine keeps black at the window's sides while one plays (board_back.h's
// board_back_scene_widest, at 4:3), its src/wipe.cpp drawing it over whatever the scene's 3D reaches past 4:3 at the end of each
// frame (us.toml's hook at func_800286FC_292FC's gDPFullSync), and the camera's view and the HUD stay inside 4:3.
// - 0x05, Give Me a Brake (Western Land's item minigame): its desert, the cacti and fence with it, is a picture of the
//   screen's size, and the frame's white clear showed past it.
// - 0x06, the item minigame of block stacks in a ring, knocked down with a mallet (the decomp's MalletGoRound; Hammer
//   Slammer by its players' name): the ruins around the ring end at 4:3's edges, and Baby Bowser, who leaps off their
//   top left corner as an item is won, stood on in the black past it.
// - 0x09, Bumper Balloon Cars: its arena, the sand and the fence and stands around it, is a 2D picture of the screen's
//   size, and the cars that drive on the sand are 3D, kept to it as it is at 4:3. Stretched over a wide window, the
//   sand went on far past where the cars turn back.
// - 0x0A, Rakin' 'Em In: the ground around the 3D table, the dark pit it stands in and four empty stumps, is a 2D
//   picture of the screen's size, the stumps behind the players' at 4:3. Stretched over a wide window, the pit was
//   nearly three times the table's width and the empty stumps stood out at the window's sides.
// - 0x0E, Bowl Over: two views, one over the other, and a sky drawn as rectangles 320 wide behind the top one's 3D:
//   the bottom view was widened past 4:3 and the top one's sky not, black beside it.
// - 0x11, Move to the Music: the night sky, the moon and the towers are a 2D picture of the screen's size, and the 3D
//   steps ran on past it over the black.
// - 0x17, Archerival: the counter, the bushes and the brick wall the targets stand behind are a 2D picture of the
//   screen's size. Stretched over a wide window, only the wall's middle was drawn, blank grey boxes beside it, and the
//   targets bunched over the middle.
// - 0x19, Bobsled Run: two views, one over the other, each a team's: the bottom one was widened nearly to the window's
//   edges and the top one not, its walls ending at 4:3 over the frame's clear, a dark blue. At 4:3, the top one ended
//   8 pixels inside 4:3's sides too, where the game cuts it (x 8 to 312), and is drawn to them.
// - 0x1B, Balloon Burst: each team's platform and its gauges are in a 2D picture of the screen's size, and the
//   players stand on it in 3D. Stretched over a wide window, the platforms moved out from under the players.
// - 0x18, Toad Bandstand: a stage of the screen's size, and past 4:3 the leaves around Toad, seen close as he conducts.
// - 0x1D, Speed Hockey: the rink, its walls and the sockets of each team's score lights along the top wall are a 2D
//   picture of the screen's size, and a team's lit lights are sprites drawn on it apart. Stretched over a wide window,
//   the lit lights stayed at 4:3's places, over the inner sockets' edges, and the outer sockets stood empty.
// - 0x1E, Cake Factory: its wall is a 2D picture of the screen's size, and its conveyor belts ran on past it.
// - 0x20, Magnet Carta: the coin room, the star floor the carts drive on and each team's scoreboard are a 2D picture of
//   the screen's size, and a board's score is drawn on it apart. Stretched over a wide window, the boards stood empty
//   at the window's sides, their scores still at 4:3's edges, and the floor went on past where the carts turn back.
// - 0x21, Face Lift: four faces on a 2D picture of the screen's size, and the pieces they are made of past it.
// - 0x23, Crazy Cutters: its picture is 80 tiles of 32x32, each a copy of the frame, which stay at 4:3, and its stage
//   past 4:3, the logs and spiked bars, was drawn over the black.
// - 0x24, Toad in the Box: a stage of the screen's size, and its curtains and floor past it.
// - 0x2C, Tipsy Tourney: four quarters on a starry picture of the screen's size, and past it the boards' wooden frames
//   over white. At 4:3, the frames ended 8 pixels inside 4:3's sides, where the game cuts the quarters at their outer
//   sides (x 8 and 312), and are drawn to them.
// - 0x2E, Hexagon Heat: the lava's far edge is narrower than 4:3, and past 4:3 the lava's near part went on beside
//   black corners as wide as the window.
// - 0x38, Quicksand Cache: the rock ring around the sand is built about as wide as 4:3, its corners short of it.
// - 0x39, Bowser's Big Blast: the room's side walls end at 4:3's edges.
// - 0x3A, Torpedo Targets: two views, one over the other, each a team's: the bottom one was widened past 4:3 and the
//   top one not, its subs drawn past its sides into the black. At 4:3, the top one ended 8 pixels inside 4:3's sides,
//   where the game cuts both views (x 8 to 312), with dark strips beside it, and is drawn to them.
// - 0x3C, Deep Sea Salvage: the sky, the sea and the reef far off are a 2D picture of the screen's size, and the sea
//   the players swim in, tinted, and its rocks are 3D that ends at 4:3's edges. Stretched over a wide window, the
//   picture's sea went on past them beside the water's tinted box. The rocks end 2 pixels short of 4:3's edges too,
//   and its 3D is drawn 2% wider to reach them (scene_wider).
// - 0x70, a board's results after each minigame: the board dimmed behind the table is a map of the screen's size
//   (func_801042D8_410738_Results), which the engine judges 4:3 by its edges each frame; it is 4:3 by its overlay too,
//   so nothing the HUD aligns to the window's edges is drawn over the black at its sides in any frame.
// - 0x57, the boot's logos (Nintendo 64, Nintendo, Hudson): each a 2D picture of the screen's size on black, which a
//   wide window stretched to its width.
static const u8 overlays_4x3[] = { 0x05, 0x06, 0x09, 0x0A, 0x0E, 0x11, 0x17, 0x18, 0x19, 0x1B, 0x1D, 0x1E, 0x20,
                                   0x21, 0x23, 0x24, 0x2C, 0x2E, 0x38, 0x39, 0x3A, 0x3C, 0x57, 0x70 };

// The minigames whose 3D ends short of a wide window's edges, and the widest each is drawn, its width over its height:
// where its stage ends at its narrowest across the minigame's play, at a 32:9 window. The engine draws one to the
// window's edges up to that width and black past it (board_back_scene_widest), the camera's view stopping there, so a
// window no wider shows it as before, and a wider one shows black bars rather than the frame's clear around the stage.
// - 0x02, Roll Out the Barrels: the side walls' outer edges, 2.1, past them the clear's teal.
// - 0x25, Mecha-Marathon: the grass field's edges, 2.05 (its far corner, a wedge of black at the top left, shows at
//   4:3 too).
// - 0x2A, Bumper Balls: the lava's far edge, 1.65, the lava widened past it as it plays (widescreen_bumper_lava).
// - 0x2F, Skateboard Scamper: the start room's end wall, 1.8; the hall the players run fills a 32:9 window.
// - 0x32, Sneak 'n' Snore: the outer wall's bottom edge, 1.45, past it the clear's grey.
// - 0x3B, Destruction Duet: the cave's arch, 1.5.
typedef struct {
    u8 overlay;
    f32 widest;
} ShortScene;

static const ShortScene short_scenes[] = {
    { 0x02, 2.1f }, { 0x25, 2.05f }, { 0x2A, 1.65f }, { 0x2F, 1.8f }, { 0x32, 1.45f }, { 0x3B, 1.5f },
};

void widescreen_overlay(s32 overlay) {
    f32 widest = 0.0f;
    u32 i;

    for (i = 0; i < sizeof(overlays_4x3); i++) {
        if (overlays_4x3[i] == overlay) {
            widest = 4.0f / 3.0f;
        }
    }
    for (i = 0; i < sizeof(short_scenes) / sizeof(short_scenes[0]); i++) {
        if (short_scenes[i].overlay == overlay) {
            widest = short_scenes[i].widest;
        }
    }
    board_back_scene_widest(widest);
    scene_wider = (overlay == 0x3C) ? DEEP_SEA_WIDER : 1.0f;
    scene_margin = (overlay == 0x22) ? SHELL_SHOCKED_MARGIN : 0;
    scene_halves = (overlay == 0x16) || (overlay == 0x1F);
}

// The seas of short_scenes that are widened in x so that they reach a wide window's edges (lib/mario-party-engine's
// board_back_stage_widened, which moves the scene's widest out with them): a sea with nothing standing at its edges,
// which reads the same wider. A room's walls, a stage built for 4:3 and a painted backdrop keep their cap, but for the
// opening's theater (widescreen_theater_stage), whose curtains end in a plain colour and hide what is widened.

// The model instances (0xC0 bytes each), their scale at 0x34, which the object manager copies an object's onto only for
// its first model.
typedef struct {
    u8 unk_00[0x34];
    Vec scale;
    u8 unk_40[0xC0 - 0x40];
} ModelInstance;
extern ModelInstance* D_800FC834_FD434;

// Bumper Balls' lava (file 0x3A000C), the stage's second model, under the arena and as wide as its far edge at 1.65:
// us.toml's hook calls this each frame from the stage's frame function, which scrolls the lava's textures and never
// writes its scale. The lava is the first of the minigame's three arenas, which the game picks by a byte at
// 0x800FA656 as it starts (func_80102800_2111A0_BumperBalls); the other two keep the cap: the snowy peak's mountains
// are a backdrop, and the island's sea is a part inside one of its models that the game finds by name and rewrites
// each frame, not a model of its own to scale.
void widescreen_bumper_lava(omObjData* stage) {
    D_800FC834_FD434[stage->model[1]].scale.x = board_back_stage_widened(1.65f);
}

// A board's opening (overlay 0x55), the parade under the board's name: Toad and the players run across the screen,
// off at one side, and come back in the board's costumes, each to a spot in a line and then off at the other side
// (func_80102B58_361A48_name_55 starts a process for each: Toad's func_80102F34_361E24_name_55 and the players'
// func_8010308C_361F7C_name_55, or func_801036B4_3625A4_name_55 and func_8010390C_3627FC_name_55 on board 5). The
// places they run between are in the overlay's data, x past 4:3's sides where they turn back, change and stop. A
// wide window showed all of that: Toad stopped in the window's left side and the players piled up beside him running
// on the spot. (The runners vanishing short of the window's edges with their shadows left running on was RT64's, not
// the game's, which still draws them: it dropped a pass made only of triangles past 4:3's sides, and the runners have
// an RSP task of their own. CMakeLists.txt turns RT64_DRAW_PAST_SIDES on for that.)
//
// The camera (func_801053B0_3642A0_name_55) is at z -900 looking along z, 45 degrees high, so at a place's z a
// window wider than 4:3 shows (z + 900) * tan(22.5 degrees) * (its aspect - 4/3) more at each side. us.toml's hook
// calls widescreen_parade as func_80102B58_361A48_name_55 starts, before its processes read them, and it moves each
// x past 4:3 out by that much from the game's. Each run gets longer by the same at its start and its end, so the
// characters turn back as far past the window's edge as past 4:3's, in the same order and as far apart as at 4:3;
// the spots in the line are on the screen and stay. The overlay is loaded again each time, but this writes x from
// the game's, not from what is there.
#define PARADE_CAMERA_Z -900.0f
#define TAN_22_5 0.41421356f

typedef struct {
    u32 address; // a place's x, of 3 floats
    f32 x;       // the game's
    f32 z;
} ParadePlace;

static const ParadePlace parade_places[] = {
    // Toad's run in, and each player's start and end of theirs, in their own clothes.
    { 0x8010B7D0, 500.0f, 200.0f },   { 0x8010B7DC, -600.0f, 200.0f },  { 0x8010B7E8, 700.0f, 200.0f },
    { 0x8010B7F4, -850.0f, 200.0f },  { 0x8010B800, 950.0f, 200.0f },   { 0x8010B80C, -1050.0f, 200.0f },
    { 0x8010B818, 1200.0f, 200.0f },  { 0x8010B824, -1300.0f, 200.0f }, { 0x8010B830, 1450.0f, 200.0f },
    { 0x8010B83C, -1550.0f, 200.0f },
    // In costume: Toad's start and end, the players' starts, and where they all go off.
    { 0x8010B848, -900.0f, 0.0f },    { 0x8010B854, 700.0f, 0.0f },     { 0x8010B860, -900.0f, 0.0f },
    { 0x8010B878, -900.0f, 0.0f },    { 0x8010B890, -900.0f, 0.0f },    { 0x8010B8A8, -900.0f, 0.0f },
    { 0x8010B8C0, 700.0f, 0.0f },
    // Board 5's, the same runs in their own clothes.
    { 0x8010B8D0, 500.0f, 200.0f },   { 0x8010B8DC, -600.0f, 200.0f },  { 0x8010B8E8, 700.0f, 200.0f },
    { 0x8010B8F4, -850.0f, 200.0f },  { 0x8010B900, 950.0f, 200.0f },   { 0x8010B90C, -1050.0f, 200.0f },
    { 0x8010B918, 1200.0f, 200.0f },  { 0x8010B924, -1300.0f, 200.0f }, { 0x8010B930, 1450.0f, 200.0f },
    { 0x8010B93C, -1550.0f, 200.0f },
    // Board 5's in costume: Toad's start (he stops in the middle), each player's start and end, and where Toad goes.
    { 0x8010B948, -2250.0f, 0.0f },   { 0x8010B960, -600.0f, 0.0f },    { 0x8010B96C, 700.0f, 0.0f },
    { 0x8010B978, -600.0f, 0.0f },    { 0x8010B984, 700.0f, 0.0f },     { 0x8010B990, -600.0f, 0.0f },
    { 0x8010B99C, 700.0f, 0.0f },     { 0x8010B9A8, -600.0f, 0.0f },    { 0x8010B9B4, 700.0f, 0.0f },
    { 0x8010B9C0, 700.0f, 0.0f },
};

// The picture's shape the game plays by (src/game/recomp_api.cpp): 16:9 during netplay, whatever the window.
f32 mp_play_aspect_ratio(void);

void widescreen_parade(void) {
    f32 wider = mp_play_aspect_ratio() - 4.0f / 3.0f;
    u32 i;

    for (i = 0; i < sizeof(parade_places) / sizeof(parade_places[0]); i++) {
        const ParadePlace* place = &parade_places[i];
        f32 out = (place->z - PARADE_CAMERA_Z) * TAN_22_5 * wider;

        *(f32*)place->address = place->x + ((place->x < 0.0f) ? -out : out);
    }
}

// The opening's theater, where Toad tells the story (func_80105AB8_3D7FD8_TitleScreenAndIntro), widened to a wide
// window's edges up to 16:9. Its set, the red curtains, the pink borders above and below them and the floor's front
// (file 0xE0000, built about the middle), ends at 1.57 wide at the curtains' outer edges, and the characters waiting in
// the wings showed past it. The camera never moves, so the set is made as wide as the window and no wider (not
// board_back_stage_widened's spare): the curtains, wider, hide more of the wings, and their inner edges move out by as
// much. The painted backdrop between them is a sprite, each picture of the story a sprite group made anew, 236 wide
// about the middle with the curtains' inner edges 221 apart at 4:3, so it is widened by as much less, to meet them with
// a little to spare under them, and no slit of black opens beside it. Past 16:9 the set keeps that width, black beside
// it, so the painting is stretched by no more than 10%.
#define THEATER_WIDEST 1.55f
#define THEATER_MOST (16.0f / 9.0f / THEATER_WIDEST)
#define THEATER_PICTURE (226.0f / 236.0f)

static f32 theater_widened(void) {
    f32 times = mp_play_aspect_ratio() / THEATER_WIDEST;

    if (times < 1.0f) {
        times = 1.0f;
    }
    if (times > THEATER_MOST) {
        times = THEATER_MOST;
    }
    board_back_scene_widest(THEATER_WIDEST * times);
    return times;
}

// The set, from us.toml's hook as the theater is made: the game never writes its model's scale again.
void widescreen_theater_stage(s16 model) {
    D_800FC834_FD434[model].scale.x = theater_widened();
}

// A picture the theater shows, from us.toml's hook as func_80104448_3D6968_TitleScreenAndIntro has made and placed it,
// its sprite group at picture[2]: the backdrop is the one at the screen's middle, x 160 and y 100, the others lower.
void widescreen_theater_picture(s32* picture, s32 x, s32 y) {
    f32 times;

    if ((x == 160) && (y == 100)) {
        times = theater_widened() * THEATER_PICTURE;
        SprScaleSet(picture[2], 0, (times < 1.0f) ? 1.0f : times, 1.0f);
    }
}

// The Koopa who comes on as Bowser attacks waits in front of the curtains, out past 4:3 at x -650, and a wide window
// showed him standing there before he walked on: from us.toml's hook as the theater places him, the x (a float's bits)
// is moved out by as much as the set, past the window's edge.
s32 widescreen_theater_wing(s32 x) {
    union {
        s32 bits;
        f32 x;
    } at;

    at.bits = x;
    at.x *= theater_widened();
    return at.bits;
}

// Shy Guy Says' near clouds and the rainbow Shy Guy stands on (func_80105E50_249760_ShyGuySays: files 0x410028 and
// 0x41002B, its left and right halves) are a flat picture in front of the players, built 1.26 wide, about as wide as
// 4:3, and its bottom 4 pixels short of the screen's: a console's TV hid the strips beside and below it in its
// overscan. Past it a wide window showed the far clouds to its sides, its edges a straight cut down them, and a strip of
// the far rainbow below it. It is widened to a wide window's edges up to 2:1 (a 4K monitor's 1.9:1 window too), and a
// little taller, its bottom past the screen's: clouds and a rainbow read the same wider. Past 2:1 it keeps that width,
// black beside it, so it is stretched by no more than 1.6 times.
#define CLOUDS_WIDEST 1.25f
#define CLOUDS_MOST (2.0f / CLOUDS_WIDEST)
#define CLOUDS_TALLER 1.07f

// A half of the picture, from us.toml's hook as the game has made and placed it: it never writes its scale again.
void widescreen_shy_guy_clouds(s16 model) {
    f32 times = mp_play_aspect_ratio() / CLOUDS_WIDEST;

    if (times < 1.0f) {
        times = 1.0f;
    }
    if (times > CLOUDS_MOST) {
        times = CLOUDS_MOST;
        board_back_scene_widest(CLOUDS_WIDEST * times);
    }
    D_800FC834_FD434[model].scale.x = times;
    D_800FC834_FD434[model].scale.y = CLOUDS_TALLER;
}

// Ultrawide - a D2RLoader plugin (trial).
//
// Lifts the game's 19:9 picture limit on wide windows: the world picture fills the whole window width, the mouse
// works across the whole width, and the vignette sits at the window's edges. The interface (panels, portraits,
// minimap, menus) spans the whole width, or a chosen width, or stays in the game's middle 19:9 (setting "interface").
// Normal ("HD") graphics only; legacy graphics, and any window that is 19:9 or narrower, are exactly as the game has
// them. Since 0.3.0 the picture's landscape also reaches two rooms out from the character's room instead of one
// (setting "draw_distance"; graphics engine only - the game's map, its rules and what the host sends are not touched).
// A client plugin.
//
// How the game has it (read from its code, build 3.4.95041 under D2RLoader 1.4.0-beta; offsets from the image base):
//   In HD mode the picture is limited to 19:9 in three places that all multiply by 19/9 (float 0x40071C72):
//   1. Black bars: the "Letterboxing" step (+0x844138..) takes the window size (W, H) from +0x6545D0 and draws two
//      black rectangles (+0x657B90) from x = 0 to (W - H*19/9)/2 and from W minus that to W. H*19/9 comes from
//      `mulss xmm0, [+0x1CBA908]` at +0x8441B7. For a window 19:9 or narrower the rectangles are reversed and the
//      rectangle routine draws nothing (it returns when x1 < x0; a zero-width one has no area).
//   2. Mouse: the window-to-game position routine +0x7F350 clamps x to [(W - H*19/9)/2, that + H*19/9]; H*19/9 from
//      `mulss xmm2, [+0x1CBA908]` at +0x7F43C. For a window 19:9 or narrower the clamp does nothing.
//      The float at +0x1CBA908 has these two users and no other (every instruction of the game's code decoded).
//   3. Vignette: the vignette surface's draw step (+0xE19D20; the surface +0x15660 is the one "Create Vignette Surface"
//      makes) hands the shader {target width, target height, 19/9}; the 19/9 is `mov dword [rdx+8], 0x40071C72` at
//      +0xE19DF8.
//   4. Interface width: the interface manager's layout routine +0x8A64F0. In HD mode (its byte +0xB9 set; legacy mode
//      takes another branch: scale 1, the legacy size) it sets the scale = pixel height / 2160, the height 2160, the
//      virtual width = trunc(pixel width / scale + 0.5); then - unless its 4:3 case applies (the legacy/HD blend at 0
//      and +0x77E10 && !+0x847140: width 4/3 of the height, another branch) - at +0x8A6635 `mov eax, 4560` and
//      width = min(virtual width, 4560), and it centres the interface: x = safe-area x + (virtual - width) * scale / 2.
//      Every panel and the interface's mouse use that width and position. The number 4560 has no other use as the
//      interface's width in the game's code: the two other immediates 4560 are a source line number for an assertion
//      (+0x106B95) and an argument to +0x1A0780 after a time-out (+0x10C86C); 47 are structure or stack offsets
//      [reg + 0x11D0]; 6 more byte runs D0 11 00 00 are parts of other instructions; the floats 4560.0 at +0x1EC02C0
//      and +0x34EA9B0 are entries of tables of every fourth number with no direct reference.
//
// What the plugin does: it replaces each of those three instructions, through loader-managed hooks (one transaction,
// all or nothing), with the same instruction using its own value. The game's 19/9 constant itself is not changed.
//   1 and 2: H*19/9 becomes max(H*19/9, W): for a wider window that is exactly W - the bars have no width and the
//            mouse clamp is the window - and for a window 19:9 or narrower it is the game's own H*19/9, bit for bit.
//   3:       19/9 becomes max(19/9, W/H) of the vignette's target - but only while the HD interface is active (the
//            game's own flag, [interface manager + 0xB9], the one the bars and mouse code test first); otherwise 19/9.
//            In a game and at the menus alike (0.2.1): the draw step is the callback of the "Create Vignette Surface"
//            render task, which +0xE1E140 makes only from the renderer's start-up (+0xE1D7F3) and its re-creation of
//            size-bound surfaces (+0xE332F9); the game paints the vignette then and reuses it. So it cannot follow a
//            game starting or ending without render code being called, which the plugin does not do. At the menus with
//            title_screen = "game" the black bars alone give the 19:9 look (a hard inner edge instead of the fade).
//            With vignette = "game" this one is not hooked. 0.3.1: vignette = a ratio caps it: max(19/9, min(ratio, W/H)).
//            The vignette shader (ps_create_vignette_p, read with fxc /dumpbin) draws the vignette texture inside a box of
//            that ratio centred in the target, fades it to black over the box's last W/36 pixels, and outputs 0 (black)
//            outside the box.
//   4:       4560 becomes the chosen limit: no limit for interface = "window" (the interface is the whole window),
//            max(4560, round(2160 * ratio)) for a ratio; the game's own min() keeps it within the window and its own
//            code centres it. With interface = "game" this one is not hooked. For a window 19:9 or narrower the
//            virtual width is at most 4560 and min() gives the same as the game's, bit for bit.
//   5. Draw distance (0.3.0): the graphics engine (D2Prism LevelTranslationLayer) decides each simulation tick which map
//      rooms the picture has. Its per-tick step (SimulationTick, a virtual method at +0x6B3E20) puts the character's
//      room (+0x9A180) into a list (inline room for 64, it grows on the heap beyond), calls FindRoomsVisibleToRoomSet
//      (+0x6A8F60) at +0x6B3F92, and hands the list to ProcessVisibleRoomSet (+0x6AF860: it activates the rooms in the
//      list - one new room per tick in play, all at once while the loading screen shows - and, when the character's
//      room changed, lets go of rooms not in it), then to the ground meshes step (+0x6B4A30, "outdoor_lod0" terrain per
//      room), UpdateTerrainTiles (+0x6B54C0) and UpdateSpecialTiles (+0x6B4EB0). FindRoomsVisibleToRoomSet adds, for
//      every room in the list when it is called (its loop bound is the size on entry), each built neighbour (the room's
//      own list: [room + 0x00], count [room + 0x40]; filled when a room is built, +0x2EF340, and kept in step when one is
//      freed, +0x2F0110) that is not in the list yet and is on the character's level or one it can see (levels.txt
//      Vis0-7); then it reorders the list with the character's room first (ProcessVisibleRoomSet checks that). So one
//      call gives the character's room and its neighbours: the picture is one room deep. The game itself calls it again
//      on the same list in the same tick - [layer + 0x1E34] more times (the prefetch distance, 1) at +0x6B40CD before
//      PrefetchRoomSet (+0x6AE940), and once more at +0x6B4118 before PrefetchRoomBiomes (+0x6AE030).
//      The plugin makes the call at +0x6B3F92 itself and, while the picture is lifted (in a game, HD graphics, window
//      wider than 19:9), calls it a second time on the list the first call made: the picture's rooms then reach two
//      steps from the character's room, wherever the game has built those rooms (the map code builds them up to two
//      steps out). The first call's rooms are kept first and in the game's order (so they are activated first), the
//      added ring after them; at most 64 rooms. A preset room of the ring is added once the game has asked for its scene:
//      ActivateTranslatedRoom takes a preset room's scene from the layer's prefetched scenes ([layer + 0x250]) and
//      otherwise asks for it with its mode, which in play is "wait for it"; PrefetchRoomSet asks for them without
//      waiting, for every preset room of its (wider) list - so such a room comes a tick later and the game does not wait
//      (as for the rooms of its own set, which it prefetched a step earlier).
//      One more place: when the character's room changes, ProcessVisibleRoomSet compares the edge heights of rooms in
//      the same row or column as the character's room with its edges and, above 0.5 apart, makes the room again
//      (+0x6B0200, called at +0x6AFEB6) - meant for direct neighbours. For the added
//      ring the plugin leaves that re-check out (the game does it once such a room becomes a direct neighbour); the
//      room's own "make again" flag (entry + 0x3C, a substituted cluster) is honoured as the game does.
//      Under D2RLoader 1.4.0-beta the game runs with the CPU-profiler scopes of FindRoomsVisibleToRoomSet and of
//      ProcessVisibleRoomSet's start stripped (seen by this plugin's own check on 2026-12-12; kFindStripped,
//      kProcessStartStripped); either form is accepted. If a draw-distance place differs otherwise, drawing further
//      stays off - its two hooks are not put in (they have a loader transaction of their own) and the log shows the
//      bytes and the loader's account of them - and the rest binds as 0.2.1 did.
//   6. Aggro stretch (0.4.0; game logic, so the plugin's role is Server: single player and games this PC hosts).
//      A monster that is not fighting yet asks the target picker (+0x595750: game, unit, AI control, &distance, &combat,
//      difficulty) for a target; with none its own AI routine is not even run. The picker measures each player and
//      follower with the distance routine +0x5968A0(unit, x, y) = max(|dx|, |dy|) + min(|dx|, |dy|)/2 in map squares
//      ((2 max + min) / 2, halved towards zero), takes the nearest under 35 (monstats aidist, empty in the game's table)
//      and skips players at 55 or more. Its four hostile-path calls (+0x595B05, +0x595B76, +0x595BCD, +0x595C4F) go to
//      the plugin while the stretch is on: dx, dy (target minus monster) become u = dx - dy (across the screen) and
//      v = dx + dy (up and down), u is shrunk by k = (16/9) / ratio, and the distance is measured on the result - so a
//      monster wakes at the same place on the screen as on a 16:9 screen, and up and down nothing changes. (Across the
//      screen is x - y: the terrain's centre tile is the character's map x / 5 and y / 5 (+0x6B55DA, +0x6B5624), its
//      grid origin that minus 9 (+0xE79095), world X / Z = origin x / y * 10 (+0xE7CC80), and the game's camera puts
//      world X - Z across the screen and X + Z up and down (read live from its world-to-screen routine +0xED5EB0).) The target's position
//      is read as the distance routine reads it: types 2, 4, 5 [[unit+0x38]+0x10] / +0x14; the others the 16-bit words
//      [[unit+0x38]+2] / +6 (+0x341A20 / +0x341A30), 0 without a path. The distance the picker hands the monster's AI
//      (written at +0x595F50 through its 4th argument) is put back to the true one, the game's own routine from the
//      monster's position, in place of the three instructions at +0x595F49 (target exit only).
// Every location is found by its bytes when the game starts and checked against the others; if one thing differs the
// plugin hooks nothing and says so in its log (the draw distance and the aggro stretch on their own, as said above).
#include <D2RLPlugin/api.h>

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

// --- the four replacement instructions (x86-64, Intel syntax) ----------------------------------------------------------
// Each runs in place of one game instruction and jumps back to the game's next instruction. Each keeps every register
// and every flag the game's code still needs exactly as the game's instruction would leave it (the flags are not used
// by the game's code after any of the four places before they are set again).
extern "C" {
void uw_bars_detour();
void uw_mouse_detour();
void uw_vignette_detour();
void uw_ui_detour();
extern uint64_t uw_back_bars, uw_back_mouse, uw_back_vignette, uw_back_ui;  // where the game continues
extern uint64_t uw_seen_ui;           // the last layout: virtual width | scale's bits << 32
extern uint32_t uw_ui_limit;          // the interface width limit in use (4560 = the game's)
extern uint32_t uw_ui_on;             // 1: the interface limit is the plugin's
extern uint64_t uw_mgr_slot;          // the game's pointer to its interface manager (an address in the game's data)
extern uint64_t uw_seen_bars;         // the window size the bars step used last (W | H << 32)
extern uint64_t uw_seen_vignette;     // the vignette's target last seen while HD (float W | H << 32)
extern uint64_t uw_calls_mouse;       // how often the mouse clamp ran with the plugin active
extern uint32_t uw_ratio_19_9;        // 19/9 as the game has it (0x40071C72)
extern uint32_t uw_lift;              // 1: all hooks are in, the plugin is on and the picture is lifted now (in a game,
                                      // or title_screen = "wide"); 0: the game's own values
extern float uw_vig_limit;            // 0.3.1: the vignette's ratio is at most this (+inf for vignette = "window")
extern uint32_t uw_vig_on;            // 1: the vignette hook is in and the plugin is on (at the menus too: the game
                                      // paints the vignette only when it makes its surface - at start and when the
                                      // window changes size - so it cannot follow a game starting or ending)
extern uint32_t uw_layout_thread;     // the thread that ran the interface layout last
extern uint32_t uw_layout_count;      // how many interface layouts the hook has seen
extern uint32_t uw_ui_used;           // the limit the last layout used
// 0.3.0, draw distance:
void uw_find_detour();
void uw_reheight_detour();
void uw_far_find(void* layer, void* centre, void* list);  // the plugin's own code (C++), called by uw_find_detour
extern uint64_t uw_back_find, uw_back_reheight;           // where the game continues
extern uint64_t uw_find_target;       // the game's FindRoomsVisibleToRoomSet
extern uint64_t uw_reheight_target;   // the game's "make the room again" (+0x6B0200)
extern uint32_t uw_far_on;            // 1: draw_distance = "far", its hooks are in and the plugin is on
extern uint32_t uw_far_live;          // 1: this tick's room list was made by the far pass (written on the engine's thread)
extern uint32_t uw_far_first_n;       // how many rooms the game's own pass gave this tick (at most 64)
extern uint64_t uw_far_first_drlg[64];  // their map rooms (ROOM + 0x18), for the height re-check
extern uint64_t uw_far_skipped;       // height re-checks of added rooms left out
// 0.4.0, aggro stretch:
void uw_aggro_detour0();
void uw_aggro_detour1();
void uw_aggro_detour2();
void uw_aggro_detour3();
void uw_pick_detour();
int32_t uw_aggro_distance(void* unit, int32_t x, int32_t y);         // the plugin's own code (C++)
int32_t uw_aggro_true(void* target, void* monster, int32_t found);    // the plugin's own code (C++)
extern uint64_t uw_back_aggro[4], uw_back_pick;  // where the game continues
extern uint32_t uw_aggro_k;           // the stretch: k's float bits while it is on (0 < k < 1), 0 while it is off
}

asm(R"(
    .intel_syntax noprefix
    .section .data
    .p2align 3
    .globl uw_back_bars
uw_back_bars: .quad 0
    .globl uw_back_mouse
uw_back_mouse: .quad 0
    .globl uw_back_vignette
uw_back_vignette: .quad 0
    .globl uw_mgr_slot
uw_mgr_slot: .quad 0
    .globl uw_seen_bars
uw_seen_bars: .quad 0
    .globl uw_seen_vignette
uw_seen_vignette: .quad 0
    .globl uw_calls_mouse
uw_calls_mouse: .quad 0
    .globl uw_back_ui
uw_back_ui: .quad 0
    .globl uw_seen_ui
uw_seen_ui: .quad 0
    .globl uw_ratio_19_9
uw_ratio_19_9: .long 0x40071C72
    .globl uw_lift
uw_lift: .long 0
    .globl uw_vig_on
uw_vig_on: .long 0
    .globl uw_vig_limit
uw_vig_limit: .long 0x7F800000
    .globl uw_layout_thread
uw_layout_thread: .long 0
    .globl uw_layout_count
uw_layout_count: .long 0
    .globl uw_ui_used
uw_ui_used: .long 0
    .globl uw_ui_limit
uw_ui_limit: .long 4560
    .globl uw_ui_on
uw_ui_on: .long 0
    .p2align 3
    .globl uw_back_find
uw_back_find: .quad 0
    .globl uw_back_reheight
uw_back_reheight: .quad 0
    .globl uw_find_target
uw_find_target: .quad 0
    .globl uw_reheight_target
uw_reheight_target: .quad 0
    .globl uw_far_skipped
uw_far_skipped: .quad 0
    .globl uw_far_first_drlg
uw_far_first_drlg: .zero 512
    .globl uw_far_on
uw_far_on: .long 0
    .globl uw_far_live
uw_far_live: .long 0
    .globl uw_far_first_n
uw_far_first_n: .long 0
    .p2align 3
    .globl uw_back_aggro
uw_back_aggro: .quad 0, 0, 0, 0
    .globl uw_back_pick
uw_back_pick: .quad 0
    .globl uw_aggro_k
uw_aggro_k: .long 0

    .section .text
    .p2align 4
    .globl uw_bars_detour
# In place of `mulss xmm0, [19/9]` (+0x8441B7): xmm0 = float(H), eax = W, rbx = W | H << 32.
uw_bars_detour:
    mulss xmm0, dword ptr [rip + uw_ratio_19_9]
    cmp dword ptr [rip + uw_lift], 0
    je 1f
    mov qword ptr [rip + uw_seen_bars], rbx
    sub rsp, 24
    movdqu xmmword ptr [rsp], xmm1
    cvtsi2ss xmm1, eax
    maxss xmm0, xmm1
    movdqu xmm1, xmmword ptr [rsp]
    add rsp, 24
1:
    jmp qword ptr [rip + uw_back_bars]

    .p2align 4
    .globl uw_mouse_detour
# In place of `mulss xmm2, [19/9]` (+0x7F43C): xmm2 = float(H), ebx = W, xmm1 = W's bits (still needed).
uw_mouse_detour:
    mulss xmm2, dword ptr [rip + uw_ratio_19_9]
    cmp dword ptr [rip + uw_lift], 0
    je 1f
    add qword ptr [rip + uw_calls_mouse], 1
    sub rsp, 24
    movdqu xmmword ptr [rsp], xmm3
    cvtsi2ss xmm3, ebx
    maxss xmm2, xmm3
    movdqu xmm3, xmmword ptr [rsp]
    add rsp, 24
1:
    jmp qword ptr [rip + uw_back_mouse]

    .p2align 4
    .globl uw_vignette_detour
# In place of `mov dword [rdx+8], 19/9` (+0xE19DF8): rdx = the shader's values, xmm1 = float(target W), eax = target H,
# xmm0 = 0 (the game's next instruction writes its low part; it is left 0 again).
uw_vignette_detour:
    cmp dword ptr [rip + uw_vig_on], 0
    je 2f
    test eax, eax
    jle 2f
    push rcx
    mov rcx, qword ptr [rip + uw_mgr_slot]
    test rcx, rcx
    jz 3f
    mov rcx, qword ptr [rcx]
    test rcx, rcx
    jz 3f
    cmp byte ptr [rcx + 0xB9], 0
    je 3f
    movd ecx, xmm1
    shl rcx, 32
    or rcx, rax
    mov qword ptr [rip + uw_seen_vignette], rcx
    pop rcx
    cvtsi2ss xmm0, rax
    sub rsp, 8
    movss dword ptr [rsp], xmm0
    movaps xmm0, xmm1
    divss xmm0, dword ptr [rsp]
    add rsp, 8
    minss xmm0, dword ptr [rip + uw_vig_limit]
    maxss xmm0, dword ptr [rip + uw_ratio_19_9]
    movss dword ptr [rdx + 8], xmm0
    xorps xmm0, xmm0
    jmp qword ptr [rip + uw_back_vignette]
3:
    pop rcx
2:
    mov dword ptr [rdx + 8], 0x40071C72
    jmp qword ptr [rip + uw_back_vignette]

    .p2align 4
    .globl uw_ui_detour
# In place of `mov eax, 4560` (+0x8A6635, the HD branch of the layout): esi = virtual width (zero-extended),
# rdi = the interface manager (its scale at +0x80). The game then takes width = min(esi, eax).
uw_ui_detour:
    mov eax, 4560
    cmp dword ptr [rip + uw_lift], 0
    je 1f
    cmp dword ptr [rip + uw_ui_on], 0
    je 1f
    mov eax, dword ptr [rip + uw_ui_limit]
1:
    push rcx
    mov ecx, dword ptr gs:[0x48]
    mov dword ptr [rip + uw_layout_thread], ecx
    add dword ptr [rip + uw_layout_count], 1
    mov dword ptr [rip + uw_ui_used], eax
    mov ecx, dword ptr [rdi + 0x80]
    shl rcx, 32
    or rcx, rsi
    mov qword ptr [rip + uw_seen_ui], rcx
    pop rcx
    jmp qword ptr [rip + uw_back_ui]

    .p2align 4
    .globl uw_find_detour
# In place of `call FindRoomsVisibleToRoomSet` (+0x6B3F92, the engine's per-tick step): rcx = the engine layer, rdx = the
# character's room, r8 = the room list (so far just that room). uw_far_find makes the game's call itself - and a second
# one while the picture is lifted. A call site: rsp is 16-aligned here and the 32 bytes above it are the call's own
# space; the volatile registers are the call's to use.
uw_find_detour:
    call uw_far_find
    jmp qword ptr [rip + uw_back_find]

    .p2align 4
    .globl uw_reheight_detour
# In place of `call +0x6B0200` (+0x6AFEB6; ProcessVisibleRoomSet, after the character's room changed): rcx = the engine
# layer, rdx = the room (its map room), r8 = its entry among the active rooms (byte +0x3C: the game's own "make again"
# flag). A call site: the volatile registers other than rcx and rdx are free. Only when this tick's list was made by
# the far pass, and the room has no flag and is not one of the game's own pass, is the call left out.
uw_reheight_detour:
    cmp dword ptr [rip + uw_far_live], 0
    je 2f
    cmp byte ptr [r8 + 0x3C], 0
    jne 2f
    mov r9d, dword ptr [rip + uw_far_first_n]
    lea r10, [rip + uw_far_first_drlg]
1:
    test r9d, r9d
    jz 3f
    dec r9d
    cmp qword ptr [r10 + r9*8], rdx
    jne 1b
2:
    call qword ptr [rip + uw_reheight_target]
    jmp qword ptr [rip + uw_back_reheight]
3:
    add qword ptr [rip + uw_far_skipped], 1
    jmp qword ptr [rip + uw_back_reheight]

# 0.4.0: in place of the target picker's four `call +0x5968A0` (rcx = the player or follower, edx = the monster's x,
# r8d = its y): uw_aggro_distance gives the game's own distance while the stretch is off. A call site: rsp is 16-aligned
# here and the 32 bytes above it are the call's own space; the volatile registers are the call's to use.
    .p2align 4
    .globl uw_aggro_detour0
uw_aggro_detour0:
    call uw_aggro_distance
    jmp qword ptr [rip + uw_back_aggro]
    .p2align 4
    .globl uw_aggro_detour1
uw_aggro_detour1:
    call uw_aggro_distance
    jmp qword ptr [rip + uw_back_aggro + 8]
    .p2align 4
    .globl uw_aggro_detour2
uw_aggro_detour2:
    call uw_aggro_distance
    jmp qword ptr [rip + uw_back_aggro + 16]
    .p2align 4
    .globl uw_aggro_detour3
uw_aggro_detour3:
    call uw_aggro_distance
    jmp qword ptr [rip + uw_back_aggro + 24]

# In place of `mov rax, r12; mov rcx, [rbp-0x68]; mov [rcx], r14d` (+0x595F49, the picker's exit with a target: r12 =
# the target, r15 = the monster, r14d = the distance found, [rbp-0x68] = the caller's distance; the picker restores r14
# right after). While the stretch is on, r14d becomes the true distance. rsp is 16-aligned here; the call gets its own
# 32 bytes below. The volatile registers are free (the picker's next instructions reload rcx and keep rax = r12).
    .p2align 4
    .globl uw_pick_detour
uw_pick_detour:
    cmp dword ptr [rip + uw_aggro_k], 0
    je 1f
    sub rsp, 32
    mov rcx, r12
    mov rdx, r15
    mov r8d, r14d
    call uw_aggro_true
    add rsp, 32
    mov r14d, eax
1:
    mov rax, r12
    mov rcx, qword ptr [rbp - 0x68]
    mov dword ptr [rcx], r14d
    jmp qword ptr [rip + uw_back_pick]

    .att_syntax prefix
    .text
)");

namespace {

constexpr D2RL::PluginInfo kInfo{
    .infoSize = D2RL::PluginInfoSize,
    .abiVersion = D2RL_PLUGIN_ABI_VERSION,
    .id = "ultrawide",
    .name = "Ultrawide",
    .version = "0.4.0",
    .author = "rokayas",
    .description = "Trial: the world picture fills a window wider than 19:9 (no black bars, mouse across the width, vignette at the edges, landscape drawn two rooms out); the interface spans the window, a chosen width, or the game's 19:9; monsters notice you as far sideways as the window is wide.",
    // 0.4.0: Server - the aggro stretch is a game rule (it runs in single player and in games this PC hosts). The
    // loader counts only Shared plugins in the multiplayer fingerprint; it records Server plugins in a character's
    // plugin history.
    .flags = D2RL::PluginFlags::Server | D2RL::PluginFlags::NativeHooks,
};

// --- logging ---------------------------------------------------------------------------------------------------------
const D2RL::PluginContext* g_ctx = nullptr;

#ifdef ULTRAWIDE_TEST
void (*g_test_log)(bool warn, const char* text) = nullptr;
#endif

void logf(bool warn, const char* format, ...) {
  char text[1200];
  va_list args;
  va_start(args, format);
  std::vsnprintf(text, sizeof(text), format, args);
  va_end(args);
#ifdef ULTRAWIDE_TEST
  if (g_test_log) g_test_log(warn, text);
#endif
  if (!g_ctx) return;
  if (warn) g_ctx->LogWarn(text);
  else g_ctx->LogInfo(text);
}

// --- settings --------------------------------------------------------------------------------------------------------
constexpr char kDefaultToml[] =
    "# Ultrawide (trial) - settings. They are read when the game starts.\n"
    "\n"
    "# true  = on a window wider than 19:9 the world picture fills the whole width: no black bars at the sides, the mouse\n"
    "#         works across the whole width, the vignette sits at the window's edges.\n"
    "#         Normal (HD) graphics only; legacy graphics and windows 19:9 or narrower are exactly as without the plugin.\n"
    "# false = the plugin does nothing at all (nothing of the game is changed).\n"
    "enabled = true\n"
    "\n"
    "# Where the vignette (the darkening towards the picture's edges) sits on a wide window:\n"
    "#   \"window\" = at the window's edges - in a game and at the menus alike (the game paints it only at start and\n"
    "#              when the window changes size); at the menus with title_screen = \"game\" the black bars there then\n"
    "#              end with a hard edge instead of the game's soft fade.\n"
    "#   \"game\"   = where the game puts it (at the 19:9 edges) - the game's vignette darkens everything outside 19:9,\n"
    "#              so the sides stay dark in a game too, almost as without the plugin.\n"
    "#   a width such as \"28:9\" or 3.1 = the vignette's edges at that width in the middle of the window: the outer left\n"
    "#              and right strips beyond it are black, with a soft fade over the last 1/36 of the window's width\n"
    "#              inside it (to hide the bare ground in a wide picture's corners; never narrower than 19:9, never\n"
    "#              wider than the window). Takes effect at the next start of the game.\n"
    "vignette = \"window\"\n"
    "\n"
    "# How wide the interface is on a wide window (mercenary portrait, clock and minimap, side menus such as inventory,\n"
    "# character, stash and cube):\n"
    "#   \"window\" = the whole window width: the menus and portraits sit at the window's ends.\n"
    "#   \"game\"   = the game's middle 19:9, as without the plugin.\n"
    "#   a width such as \"24:9\" or 2.67 = that wide (never narrower than the game's 19:9, never wider than the window),\n"
    "#              to bring the menus in from the window's ends.\n"
    "interface = \"window\"\n"
    "\n"
    "# The title screen, character selection and the other menus before a game:\n"
    "#   \"game\" = as the game has them: black bars at 19:9, the mouse and the interface in the middle 19:9 (only the\n"
    "#            vignette follows its own setting above); the other settings apply in a game only.\n"
    "#   \"wide\" = the settings above apply there too.\n"
    "title_screen = \"game\"\n"
    "\n"
    "# How far out the landscape is drawn in a game (normal (HD) graphics, window wider than 19:9):\n"
    "#   \"far\"  = two rooms out from the room your character is in, where the game has built them - it fills the far\n"
    "#            corners of a wide picture. Monsters, chests, shrines and other objects out there still appear only\n"
    "#            when the game sends them; the outer ring is built a moment late, so a dark patch can show briefly\n"
    "#            after you enter a new room; where rooms are small two rooms may still not reach the corners; more to\n"
    "#            draw can cost some frame rate.\n"
    "#   \"game\" = one room out, as the game has it.\n"
    "draw_distance = \"far\"\n"
    "\n"
    "# How far sideways monsters notice you (single player, and games this PC hosts; in a game, normal (HD) graphics,\n"
    "# window wider than 16:9). The game wakes a monster within 35 squares, the same in every direction - enough for a\n"
    "# 16:9 screen, so on a wide screen the monsters near its left and right ends stand still.\n"
    "#   \"wide\" = sideways as far as this window is wide (at 32:9 twice as far as the game), up and down as the game:\n"
    "#            monsters wake where they would on a 16:9 screen. More monsters come at once - the game gets harder.\n"
    "#   \"game\" = as the game has it (nothing of this is changed).\n"
    "#   a shape such as \"26:9\" or 2.89 = as if the window had that shape (for players on other screens in your game).\n"
    "aggro = \"wide\"\n";

constexpr uint32_t kGameInterface = 4560;          // the game's interface width (2160 * 19/9)
constexpr uint32_t kNoInterfaceLimit = 0x7FFFFFFF; // "window": no limit (the game keeps it within the window)

enum class Interface { Window, Game, Ratio };
enum class Aggro { Wide, Game, Ratio };  // 0.4.0

struct Settings {
  bool enabled = true;
  bool vignette_window = true;   // the vignette is the plugin's (vignette = "window" or a ratio)
  double vignette_ratio = 0.0;   // 0.3.1: vignette = a ratio (0 = "window": the window's own)
  Interface interface = Interface::Window;
  double ratio = 0.0;  // for Interface::Ratio
  bool title_wide = false;  // title_screen = "wide": the menus before a game are lifted too
  bool draw_far = true;     // draw_distance = "far": the picture's rooms reach two steps out (0.3.0)
  Aggro aggro = Aggro::Wide;  // 0.4.0: aggro
  double aggro_ratio = 0.0;   // for Aggro::Ratio
};

// 0.4.0: the aggro stretch's k for a screen shape: (16/9) / ratio, never above 1.
double aggro_k(double ratio) {
  if (!(ratio > 0.0)) return 1.0;
  const double k = (16.0 / 9.0) / ratio;
  return k < 1.0 ? k : 1.0;
}

// The interface width limit for the settings (in the game's virtual units, height 2160).
uint32_t interface_limit(const Settings& s) {
  if (s.interface == Interface::Game) return kGameInterface;
  if (s.interface == Interface::Window) return kNoInterfaceLimit;
  const double width = 2160.0 * s.ratio + 0.5;
  if (!(width < static_cast<double>(kNoInterfaceLimit))) return kNoInterfaceLimit;
  const uint32_t w = static_cast<uint32_t>(width);
  return w > kGameInterface ? w : kGameInterface;
}

// A positive number in [p, end): digits with at most one '.', nothing else.
bool parse_number(const char* p, const char* end, double* out) {
  if (p >= end) return false;
  double v = 0.0, scale = 0.0;
  bool digits = false;
  for (; p < end; ++p) {
    if (*p >= '0' && *p <= '9') {
      digits = true;
      if (scale == 0.0) v = v * 10.0 + (*p - '0');
      else {
        v += (*p - '0') * scale;
        scale /= 10.0;
      }
      if (v > 1e9) return false;
    } else if (*p == '.' && scale == 0.0) {
      scale = 0.1;
    } else {
      return false;
    }
  }
  *out = v;
  return digits && v > 0.0;
}

// "24:9", "2.67" (quoted or not): the ratio, or false.
bool parse_ratio(const char* value, size_t n, double* ratio) {
  if (n >= 2 && value[0] == '"' && value[n - 1] == '"') {
    ++value;
    n -= 2;
  }
  const char* end = value + n;
  const char* colon = static_cast<const char*>(std::memchr(value, ':', n));
  double a = 0.0, b = 1.0;
  if (colon) {
    if (!parse_number(value, colon, &a) || !parse_number(colon + 1, end, &b)) return false;
  } else if (!parse_number(value, end, &a)) {
    return false;
  }
  *ratio = a / b;
  return *ratio > 0.0 && *ratio < 1e6;
}


// One "key = value" line's value (trimmed, quotes kept), or nullptr when the line is not that key.
// 0 not found, 1 found and understood, 2 found but not understood.
int parse_settings(const char* text, Settings* s, char* problems, size_t size) {
  int result = 0;
  problems[0] = 0;
  const auto problem = [&](const char* what) {
    const size_t used = std::strlen(problems);
    std::snprintf(problems + used, size - used, "%s%s", used ? "; " : "", what);
    result = 2;
  };
  bool saw_enabled = false;
  for (const char* line = text; line && *line;) {
    const char* end = std::strchr(line, '\n');
    const char* stop = end ? end : line + std::strlen(line);
    const char* p = line;
    while (p < stop && (*p == ' ' || *p == '\t')) ++p;
    const char* key = p;
    while (p < stop && ((*p >= 'a' && *p <= 'z') || *p == '_')) ++p;
    const size_t key_length = static_cast<size_t>(p - key);
    while (p < stop && (*p == ' ' || *p == '\t')) ++p;
    if (key_length && p < stop && *p == '=') {
      ++p;
      while (p < stop && (*p == ' ' || *p == '\t')) ++p;
      const char* value = p;
      const char* value_end = value;
      if (p < stop && *p == '"') {
        const char* close = static_cast<const char*>(std::memchr(p + 1, '"', static_cast<size_t>(stop - p - 1)));
        value_end = close ? close + 1 : stop;
      } else {
        while (value_end < stop && *value_end != ' ' && *value_end != '\t' && *value_end != '#' && *value_end != '\r') ++value_end;
      }
      const char* rest = value_end;
      while (rest < stop && (*rest == ' ' || *rest == '\t' || *rest == '\r')) ++rest;
      const bool rest_ok = rest == stop || *rest == '#';
      const size_t n = static_cast<size_t>(value_end - value);
      const auto is = [&](const char* v) { return rest_ok && n == std::strlen(v) && std::strncmp(value, v, n) == 0; };
      if (key_length == 7 && std::strncmp(key, "enabled", 7) == 0) {
        saw_enabled = true;
        if (is("true")) s->enabled = true;
        else if (is("false")) s->enabled = false;
        else problem("\"enabled\" must be true or false (true is used)");
      } else if (key_length == 8 && std::strncmp(key, "vignette", 8) == 0) {
        double ratio = 0.0;
        s->vignette_ratio = 0.0;
        if (is("\"window\"")) s->vignette_window = true;
        else if (is("\"game\"")) s->vignette_window = false;
        else if (rest_ok && parse_ratio(value, n, &ratio)) {
          s->vignette_window = true;
          s->vignette_ratio = ratio;
        } else {
          s->vignette_window = true;
          problem("\"vignette\" must be \"window\", \"game\" or a width such as \"28:9\" or 3.1 (\"window\" is used)");
        }
      } else if (key_length == 12 && std::strncmp(key, "title_screen", 12) == 0) {
        if (is("\"game\"")) s->title_wide = false;
        else if (is("\"wide\"")) s->title_wide = true;
        else problem("\"title_screen\" must be \"game\" or \"wide\" (\"game\" is used)");
      } else if (key_length == 13 && std::strncmp(key, "draw_distance", 13) == 0) {
        if (is("\"far\"")) s->draw_far = true;
        else if (is("\"game\"")) s->draw_far = false;
        else problem("\"draw_distance\" must be \"far\" or \"game\" (\"far\" is used)");
      } else if (key_length == 5 && std::strncmp(key, "aggro", 5) == 0) {
        double ratio = 0.0;
        s->aggro_ratio = 0.0;
        if (is("\"wide\"")) s->aggro = Aggro::Wide;
        else if (is("\"game\"")) s->aggro = Aggro::Game;
        else if (rest_ok && parse_ratio(value, n, &ratio)) {
          s->aggro = Aggro::Ratio;
          s->aggro_ratio = ratio;
        } else {
          s->aggro = Aggro::Wide;
          problem("\"aggro\" must be \"wide\", \"game\" or a shape such as \"26:9\" or 2.89 (\"wide\" is used)");
        }
      } else if (key_length == 9 && std::strncmp(key, "interface", 9) == 0) {
        double ratio = 0.0;
        if (is("\"window\"")) s->interface = Interface::Window;
        else if (is("\"game\"")) s->interface = Interface::Game;
        else if (rest_ok && parse_ratio(value, n, &ratio)) {
          s->interface = Interface::Ratio;
          s->ratio = ratio;
        } else {
          s->interface = Interface::Window;
          problem("\"interface\" must be \"window\", \"game\" or a width such as \"24:9\" or 2.67 (\"window\" is used)");
        }
      } else {
        problem("an unknown setting (ignored)");
      }
    }
    line = end ? end + 1 : nullptr;
  }
  if (!saw_enabled && result == 0) result = 1;
  return result;
}

Settings g_settings;

// 0.3.1: the most the vignette's ratio may be: the ratio set, or no limit (+infinity) for "window".
float vignette_limit(const Settings& s) {
  if (!(s.vignette_ratio > 0.0)) return std::numeric_limits<float>::infinity();
  return static_cast<float>(s.vignette_ratio);
}

// What the vignette replacement gives the shader for a target ratio r (the same arithmetic, in the same order).
float vignette_value(float r, float limit) {
  const float capped = r < limit ? r : limit;
  const float game = 19.0f / 9.0f;  // 0x40071C72
  return capped > game ? capped : game;
}

void describe_vignette_setting(const Settings& s, char* out, size_t size) {
  if (!s.vignette_window) std::snprintf(out, size, "\"game\"");
  else if (!(s.vignette_ratio > 0.0)) std::snprintf(out, size, "\"window\"");
  else std::snprintf(out, size, "a width of %.3f:1 (= %.2f:9)", s.vignette_ratio, s.vignette_ratio * 9.0);
}

[[maybe_unused]] void load_settings() {
  Settings s;
  if (!g_ctx->EnsureConfig(kDefaultToml)) logf(true, "The settings file could not be written or found; the defaults are used.");
  static char text[16384];  // 0.4.0: the default text alone is close to 4 KB now
  uint32_t needed = 0;
  if (!g_ctx->ReadConfig(text, sizeof(text) - 1, &needed)) {
    logf(true, "The settings file could not be read (it needs %u bytes); the defaults are used.", needed);
  } else {
    text[sizeof(text) - 1] = 0;
    char problems[400];
    const int r = parse_settings(text, &s, problems, sizeof(problems));
    if (r == 1) logf(true, "The settings file has no \"enabled\" line; enabled = true is used.");
    if (r == 2) logf(true, "Settings not understood: %s.", problems);
  }
  g_settings = s;
  char interface_text[80];
  if (s.interface == Interface::Ratio)
    std::snprintf(interface_text, sizeof(interface_text), "a width of %.3f:1 (= %.2f:9; limit %u in the game's units, the game's is 4560)", s.ratio,
                  s.ratio * 9.0, interface_limit(s));
  else
    std::snprintf(interface_text, sizeof(interface_text), "\"%s\"", s.interface == Interface::Window ? "window" : "game");
  char vignette_text[100];
  describe_vignette_setting(s, vignette_text, sizeof(vignette_text));
  char aggro_text[80];
  if (s.aggro == Aggro::Ratio)
    std::snprintf(aggro_text, sizeof(aggro_text), "a shape of %.3f:1 (= %.2f:9; k = %.3f)", s.aggro_ratio, s.aggro_ratio * 9.0, aggro_k(s.aggro_ratio));
  else
    std::snprintf(aggro_text, sizeof(aggro_text), "\"%s\"", s.aggro == Aggro::Wide ? "wide" : "game");
  logf(false, "Settings read: enabled = %s, vignette = %s, interface = %s, title_screen = \"%s\", draw_distance = \"%s\", aggro = %s.",
       s.enabled ? "true" : "false", vignette_text, interface_text, s.title_wide ? "wide" : "game", s.draw_far ? "far" : "game", aggro_text);
}

// --- byte patterns and the game's image ------------------------------------------------------------------------------
struct Pattern {
  uint8_t byte[1024];
  bool fixed[1024];
  size_t size = 0;
};

Pattern parse(const char* text) {
  Pattern p;
  for (const char* c = text; *c && p.size < sizeof(p.byte);) {
    if (*c == ' ') {
      ++c;
      continue;
    }
    if (c[0] == '?') {
      p.byte[p.size] = 0;
      p.fixed[p.size++] = false;
    } else {
      const auto digit = [](char h) { return static_cast<uint8_t>(h <= '9' ? h - '0' : (h | 0x20) - 'a' + 10); };
      p.byte[p.size] = static_cast<uint8_t>(digit(c[0]) << 4 | digit(c[1]));
      p.fixed[p.size++] = true;
    }
    c += 2;
  }
  return p;
}

bool matches(const uint8_t* at, const Pattern& p) {
  for (size_t i = 0; i < p.size; ++i)
    if (p.fixed[i] && at[i] != p.byte[i]) return false;
  return true;
}

int find(const uint8_t* from, size_t size, const char* text, const uint8_t* first[2]) {
  const Pattern p = parse(text);
  int hits = 0;
  if (!p.size || size < p.size || !p.fixed[0]) return 0;
  const uint8_t* end = from + size - p.size;
  for (const uint8_t* at = from; at <= end; ++at) {
    at = static_cast<const uint8_t*>(std::memchr(at, p.byte[0], static_cast<size_t>(end - at) + 1));
    if (!at) break;
    if (!matches(at, p)) continue;
    if (hits < 2) first[hits] = at;
    ++hits;
  }
  return hits;
}

int find_pattern(const uint8_t* from, size_t size, const char* text, const uint8_t* first[2]) { return find(from, size, text, first); }

int32_t i32_at(const uint8_t* at) {
  int32_t v = 0;
  std::memcpy(&v, at, sizeof(v));
  return v;
}
uint32_t u32_at(const uint8_t* at) {
  uint32_t v = 0;
  std::memcpy(&v, at, sizeof(v));
  return v;
}
template <typename T>
T read(const void* base, size_t offset) {
  T v{};
  std::memcpy(&v, static_cast<const uint8_t*>(base) + offset, sizeof(v));
  return v;
}
// Where a `call rel32` / `jmp rel32` at `at` goes.
const uint8_t* target_of(const uint8_t* at) { return at + 5 + i32_at(at + 1); }
// Where a RIP-relative operand ends `length` bytes after `at`, its displacement at `at + disp`.
const uint8_t* rip_of(const uint8_t* at, size_t disp, size_t length) { return at + length + i32_at(at + disp); }

struct Range {
  const uint8_t* from = nullptr;
  size_t size = 0;
  bool has(const void* q, size_t n = 1) const {
    const auto* p = static_cast<const uint8_t*>(q);
    return p >= from && n <= size && p <= from + size - n;
  }
};

bool readable(const void* p, size_t n) {
  if (!p || !n) return false;
  const auto* at = static_cast<const uint8_t*>(p);
  const uint8_t* const end = at + n;
  if (end < at) return false;
  constexpr DWORD kRead = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
  while (at < end) {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(at, &info, sizeof(info)) || info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0 ||
        (info.Protect & kRead) == 0)
      return false;
    at = static_cast<const uint8_t*>(info.BaseAddress) + info.RegionSize;
  }
  return true;
}

bool code_of(uintptr_t base, Range* image, Range* text) {
  if (!base || !readable(reinterpret_cast<const void*>(base), sizeof(IMAGE_DOS_HEADER))) return false;
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<uintptr_t>(dos->e_lfanew));
  if (!readable(nt, sizeof(*nt)) || nt->Signature != IMAGE_NT_SIGNATURE) return false;
  if (!readable(IMAGE_FIRST_SECTION(nt), nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER))) return false;
  *image = Range{reinterpret_cast<const uint8_t*>(base), nt->OptionalHeader.SizeOfImage};
  const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
  for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
    if (std::memcmp(section->Name, ".text\0\0", 8) != 0) continue;
    *text = Range{reinterpret_cast<const uint8_t*>(base) + section->VirtualAddress, section->Misc.VirtualSize};
    return image->has(text->from, text->size) && text->size >= 0x100000 && readable(text->from, text->size);
  }
  return false;
}

// --- what is looked for ----------------------------------------------------------------------------------------------
// The black bars: the HD test ([manager] + 0xB9, or the legacy/HD blend when there is no manager yet), the "Letterboxing"
// profiling scope (lea at +0x35), black, the window size (call at +0x58), W in eax, H in r8d/r9d, H*19/9 (the mulss
// at +0x7F, its float at +0x83), the bar width (W - H*19/9)/2 and the first rectangle (call at +0xA4).
constexpr const char* kBars =
    "48 8B 0D ?? ?? ?? ?? 48 85 C9 74 15 0F B6 81 B9 00 00 00 EB 18 40 84 FF 74 C8 E8 ?? ?? ?? ?? EB D2 E8 ?? ?? ?? ?? 48 8B 0D ?? "
    "?? ?? ?? 84 C0 0F 84 A9 00 00 00 4C 8D 05 ?? ?? ?? ?? 48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 30 E8 ?? ?? ?? ?? 0F 28 05 ?? ?? ?? ?? "
    "0F 11 45 B0 E8 ?? ?? ?? ?? 4C 8B C0 48 89 44 24 60 48 8B D8 49 C1 E8 20 45 8B C8 C7 44 24 28 01 00 00 00 66 41 0F 6E C0 0F "
    "5B C0 F3 0F 59 05 ?? ?? ?? ?? F3 0F 2C C8 2B C1 33 C9 99 2B C2 33 D2 D1 F8 8B F8 48 8D 45 B0 44 8B C7 48 89 44 24 20 E8";
constexpr size_t kBarsSlot1 = 0x00, kBarsBlendCall = 0x21, kBarsSlot2 = 0x26, kBarsName = 0x35, kBarsWindowCall = 0x58,
                 kBarsSite = 0x7F, kBarsRectCall = 0xA4;
constexpr char kLetterboxing[] = "Letterboxing";

// The mouse: window position to game position, whole: the window size (calls at +0x18, +0x2E), the HD test (calls at
// +0x25, +0xD7), H*19/9 (the mulss at +0xEC), times 0.5 (+0xFB), the clamp.
constexpr const char* kMouse =
    "48 89 5C 24 20 48 89 4C 24 08 55 56 57 41 56 41 57 48 83 EC 20 48 8B F1 E8 ?? ?? ?? ?? 48 8B F8 48 89 44 24 60 E8 ?? ?? ?? ?? "
    "84 C0 74 0A E8 ?? ?? ?? ?? 48 8B D8 EB 19 8B 05 ?? ?? ?? ?? 89 44 24 58 8B 05 ?? ?? ?? ?? 89 44 24 5C 48 8B 5C 24 58 4C 8B FB "
    "49 C1 EF 20 E8 ?? ?? ?? ?? 44 8B 44 24 64 2B F8 48 8B C8 4C 8B C8 33 ED 49 C1 E9 20 45 2B C1 48 89 6C 24 58 8B C7 44 8B F5 99 "
    "2B C2 D1 F8 44 8B D0 41 8B C0 99 2B C2 D1 F8 85 C9 74 41 45 85 C9 74 3C 8B 54 24 54 41 2B F2 2B D0 45 8B C7 44 0F AF C2 8B C3 "
    "0F AF C6 99 F7 F9 89 44 24 58 41 8B C0 99 41 F7 F9 89 44 24 5C 48 8B 7C 24 58 48 89 7C 24 58 44 8B 74 24 5C 8B 6C 24 58 EB 05 "
    "48 8B 7C 24 58 E8 ?? ?? ?? ?? 84 C0 74 5C 66 41 0F 6E D7 0F 5B D2 66 0F 6E CB F3 0F 59 15 ?? ?? ?? ?? 0F 5B C9 F3 0F 5C CA F3 "
    "0F 59 0D ?? ?? ?? ?? F3 0F 2C C1 0F 28 C1 F3 0F 58 C2 F3 0F 2C C8 3B E8 7C 07 3B CD 8B C5 0F 4C C1 89 44 24 58";
constexpr size_t kMouseWindowCall1 = 0x18, kMouseHdCall1 = 0x25, kMouseWindowCall2 = 0x2E, kMouseHdCall2 = 0xD7, kMouseSite = 0xEC,
                 kMouseHalf = 0xFB;

// The vignette surface's draw step, whole: the surface (+0x15660 / +0x15668), the target size (+0x11730 / +0x11734),
// {W, H, 19/9} (the mov at +0xD8), the shader's slot 0x15.
constexpr const char* kVignette =
    "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 48 83 EC 50 48 8B D9 49 8B F8 48 8B 49 08 41 B0 09 48 81 C1 60 56 01 00 48 "
    "8B F2 E8 ?? ?? ?? ?? 83 3F 08 48 8B 43 08 48 8B A8 68 56 01 00 72 14 48 8D 4C 24 60 C6 44 24 60 00 E8 ?? ?? ?? ?? 84 C0 74 01 "
    "CC 8B 0F 41 B9 00 01 00 00 C7 44 24 20 00 00 00 00 48 8D 41 01 48 8D 14 40 8D 41 01 48 C1 E2 04 89 07 48 03 D7 B9 01 00 00 00 "
    "B8 03 00 00 00 48 89 2A 0F 10 05 ?? ?? ?? ?? C6 42 10 02 44 8D 41 0F 0F 11 42 20 80 7A 11 02 0F 45 C1 88 42 11 48 8D 54 24 30 "
    "48 8B 4E 10 E8 ?? ?? ?? ?? 48 8B 4B 08 0F 57 C9 48 8B 54 24 38 0F 57 C0 C7 44 24 20 10 00 00 00 8B 81 30 17 01 00 F3 48 0F 2A "
    "C8 8B 81 34 17 01 00 C7 42 08 72 1C 07 40 F3 48 0F 2A C0 F3 0F 11 0A F3 0F 11 42 04 BA 15 00 00 00 44 8B 4C 24 40 4C 8B 44 24 "
    "30 48 8B 0E E8";
constexpr size_t kVignetteSite = 0xD8;
// "Create Vignette Surface": the surface made at +0x15660 under that name (the lea at +0x0A).
constexpr const char* kVignetteMade = "4C 8D 87 60 56 01 00 48 8B C8 48 8D 15";
constexpr size_t kVignetteMadeName = 0x0A;
constexpr char kVignetteName[] = "Create Vignette Surface";

// The HD test the mouse code calls, and the blend it falls back to.
constexpr const char* kHdTest = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 08 0F B6 80 B9 00 00 00 C3 E9";
constexpr const char* kBlend = "F3 0F 10 05 ?? ?? ?? ?? 0F 57 C9 0F 2F C1 0F 97 C0 C3";

// The interface manager's layout routine, whole up to its legacy branch: the safe area (+0x1A), the HD test (byte
// +0xB9 at +0x5C), scale = height / 2160.0 (the divss at +0x7D), height 2160 (0x870 at +0x71), virtual width =
// trunc(width / scale + 0.5) (+0xA5), the 4:3 case (+0xB1..+0x144), `mov eax, 4560` (+0x145), min (+0x14C), the
// centring with -0.5 (+0x181).
constexpr const char* kLayout =
    "48 89 5C 24 18 57 48 83 EC 40 48 8B F9 E8 ?? ?? ?? ?? 0F 28 C8 48 8D 4C 24 20 E8 ?? ?? ?? ?? 8B 44 24 28 48 8D 54 24 50 89 44 "
    "24 50 48 8B CF 8B 44 24 2C 89 44 24 54 48 8B 44 24 50 48 89 87 BC 00 00 00 8B 44 24 20 89 44 24 50 8B 44 24 24 89 44 24 54 E8 "
    "?? ?? ?? ?? 80 BF B9 00 00 00 00 48 8B CF 0F 84 55 01 00 00 66 0F 6E 87 C0 00 00 00 BA 70 08 00 00 0F 5B C0 48 89 74 24 58 F3 "
    "0F 5E 05 ?? ?? ?? ?? F3 0F 11 87 80 00 00 00 E8 ?? ?? ?? ?? 66 0F 6E 87 BC 00 00 00 0F 5B C0 F3 0F 5E 87 80 00 00 00 F3 0F 58 "
    "05 ?? ?? ?? ?? F3 0F 2C F0 E8 ?? ?? ?? ?? 84 C0 0F 94 C3 E8 ?? ?? ?? ?? 84 C0 74 0D E8 ?? ?? ?? ?? 84 C0 75 04 B0 01 EB 02 32 "
    "C0 84 DB 74 6E 84 C0 74 6A 48 8D 54 24 30 48 8B CF E8 ?? ?? ?? ?? 8B 48 0C B8 56 55 55 55 8D 0C 8D 02 00 00 00 F7 E9 48 8B CF "
    "8B DA C1 EB 1F 03 DA 8B 54 24 20 2B F3 66 0F 6E C6 0F 5B C0 F3 0F 59 87 80 00 00 00 F3 0F 59 05 ?? ?? ?? ?? F3 0F 2C C0 2B D0 "
    "E8 ?? ?? ?? ?? 8B D3 48 8B CF E8 ?? ?? ?? ?? 48 8B 74 24 58 48 8B 5C 24 60 48 83 C4 40 5F C3 B8 D0 11 00 00 8B D6 3B F0 48 8B "
    "CF 0F 4F D0 E8 ?? ?? ?? ?? 48 8D 54 24 30 48 8B CF E8 ?? ?? ?? ?? 8B 4C 24 20 48 8D 54 24 50 2B 70 08 66 0F 6E C6 0F 5B C0 F3 "
    "0F 59 87 80 00 00 00 F3 0F 59 05 ?? ?? ?? ?? F3 0F 2C C0 2B C8 8B 44 24 24 89 4C 24 50 48 8B CF 89 44 24 54 48 8B 44 24 50 48 "
    "89 44 24 50 E8 ?? ?? ?? ?? 48 8B 74 24 58 48 8B 5C 24 60 48 83 C4 40 5F C3";
constexpr size_t kLayoutScale = 0x7D, kLayoutHalf = 0xA5, kLayoutSite = 0x145, kLayoutWidthCall1 = 0x130, kLayoutWidthCall2 = 0x154,
                 kLayoutCentre1 = 0x118, kLayoutCentre2 = 0x181;

// The interface manager's update, where it notices a changed window: the safe area again (calls at +0x00 and +0x0D,
// the same routines the layout uses), compared with the size the last layout stored at +0xBC / +0xC0; if it differs,
// the layout (call at +0x38) and then the panels' update ([manager + 0xD0], call at +0x46) - exactly what a window
// resize does. The plugin uses this to have the game lay its interface out again when a game starts or ends.
constexpr const char* kResize =
    "E8 ?? ?? ?? ?? 0F 28 C8 48 8D 4C 24 60 E8 ?? ?? ?? ?? 8B 83 BC 00 00 00 39 44 24 68 75 17 8B 83 C0 00 00 00 39 44 24 6C 75 0B "
    "40 84 FF 0F 84 ?? ?? ?? ?? EB 08 48 8B CB E8 ?? ?? ?? ?? 48 8B 8B D0 00 00 00 B2 01 E8";
constexpr size_t kResizeScaleCall = 0x00, kResizeSafeCall = 0x0D, kResizeLayoutCall = 0x38;
constexpr size_t kLayoutScaleCall = 0x0D, kLayoutSafeCall = 0x1A;
constexpr size_t kManagerSize = 0xBC;  // the window size the last layout stored (width; height at +0xC0)

// 0.3.0, draw distance. The engine's per-tick step around its call at +0x6B3F92 (from +0x6B3F24): no character room ->
// out (+0x0A, UnitGetCenterRoom), the list with inline room for 64 (0x8000000000000040) and the character's room put in
// (+0x57), FindRoomsVisibleToRoomSet (+0x6E, the site), ProcessVisibleRoomSet (+0x99), the ground meshes step, the
// terrain and special tiles, the prefetch loop over [layer + 0x1E34] with the same call (+0x1A9), the same call once more
// (+0x1F4).
constexpr const char* kTick =
    "45 33 F6 4C 89 B6 F8 1D 00 00 E8 ?? ?? ?? ?? 48 89 44 24 48 48 85 C0 75 0C 4C 89 B6 E8 1D 00 00 E9 ?? ?? ?? ?? 48 8D 85 "
    "D8 00 00 00 4C 89 B5 C8 00 00 00 48 89 85 C0 00 00 00 48 8D 54 24 48 48 B8 40 00 00 00 00 00 00 80 48 8D 8D C0 00 00 00 "
    "48 89 85 D0 00 00 00 E8 ?? ?? ?? ?? 48 8B 7C 24 48 4C 8D 85 C0 00 00 00 48 8B D7 48 8B CE E8 ?? ?? ?? ?? 48 8B 85 C0 00 "
    "00 00 48 8D 55 F0 48 89 45 80 48 8B CE 48 8B 85 C8 00 00 00 48 89 45 88 0F 28 45 80 66 0F 7F 45 F0 E8 ?? ?? ?? ?? 48 8B "
    "85 C0 00 00 00 48 8D 55 00 48 89 45 90 48 8B CE 48 8B 85 C8 00 00 00 48 89 45 98 0F 28 45 90 66 0F 7F 45 00 E8 ?? ?? ?? "
    "?? 48 8B 5F 18 48 8B CB E8 ?? ?? ?? ?? 85 C0 0F 94 C0 88 86 30 1E 00 00 48 8B 8B 90 00 00 00 8B 91 F8 01 00 00 83 EA 4A "
    "74 18 83 EA 2E 74 13 83 EA 01 74 0E 83 EA 03 0F 84 40 03 00 00 83 FA 0D 75 07 44 88 B6 30 1E 00 00 E8 ?? ?? ?? ?? 0F B6 "
    "96 30 1E 00 00 48 8B C8 E8 ?? ?? ?? ?? 48 8B 8D C0 00 00 00 48 8D 55 10 48 8B 85 C8 00 00 00 45 33 C0 48 89 4D A0 48 8D "
    "0C C1 48 89 4D A8 48 8B CE 0F 28 45 A0 66 0F 7F 45 10 E8 ?? ?? ?? ?? 48 8B 8D C0 00 00 00 48 8D 55 20 48 8B 85 C8 00 00 "
    "00 48 89 4D B0 48 8D 0C C1 48 89 4D B8 48 8B CE 0F 28 45 B0 66 0F 7F 45 20 E8 ?? ?? ?? ?? 48 8B CE E8 ?? ?? ?? ?? 41 8B "
    "DE 39 9E 34 1E 00 00 7E 1F 0F 1F 00 4C 8D 85 C0 00 00 00 48 8B D7 48 8B CE E8 ?? ?? ?? ?? FF C3 3B 9E 34 1E 00 00 7C E4 "
    "48 8B 8D C0 00 00 00 48 8D 55 30 48 8B 85 C8 00 00 00 48 89 4D C0 48 8D 0C C1 48 89 4D C8 48 8B CE 0F 28 45 C0 66 0F 7F "
    "45 30 E8 ?? ?? ?? ?? 4C 8D 85 C0 00 00 00 48 8B D7 48 8B CE E8 ?? ?? ?? ??";
constexpr size_t kTickCentreCall = 0x0A, kTickPushCall = 0x57, kTickSite = 0x6E, kTickProcessCall = 0x99, kTickPrefetchCall = 0x1A9,
                 kTickLastCall = 0x1F4;
// FindRoomsVisibleToRoomSet, whole: its loop over the rooms in the list on entry (bound read once, +0x108; the list's data
// read again each turn), the neighbour walk (+0x17A) with its visitor (the lea at +0x16F), the reorder with the
// character's room first (from +0x18B). The visitor thunk (to +0x69EF70: the character's level or one of its Vis0-7,
// not in the list yet -> put in with the same routine as the per-tick step, +0x86), the walk (+0x2EFFA0: the room's
// neighbours [room + 0x00], count [room + 0x40], until the visitor says stop).
constexpr const char* kFind =
    "40 53 56 57 41 54 48 83 EC 58 4C 89 B4 24 88 00 00 00 48 8B DA 4C 89 7C 24 50 4D 8B F0 E8 ?? ?? ?? ?? 0F B6 88 18 01 00 "
    "00 84 C9 74 6B 48 89 AC 24 80 00 00 00 41 B7 01 E8 ?? ?? ?? ?? 4C 8B A0 20 01 00 00 E8 ?? ?? ?? ?? 48 8B F0 48 8B 68 28 "
    "48 8B FD 83 E7 7F 75 0B 48 8B D5 48 8B C8 E8 ?? ?? ?? ?? 48 C1 E7 05 48 03 7E 48 C6 07 0D 0F 31 48 C1 E2 20 48 0B C2 48 "
    "89 47 01 48 8D 05 ?? ?? ?? ?? 48 89 47 09 48 8D 45 01 48 8B AC 24 80 00 00 00 48 89 46 28 EB 0B 4C 8B A4 24 90 00 00 00 "
    "45 32 FF E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 48 85 C0 74 19 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? "
    "0F B6 F8 EB 0C E8 ?? ?? ?? ?? 0F B6 B8 CF 09 00 00 48 8B CB E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8B CB 89 84 24 90 "
    "00 00 00 E8 ?? ?? ?? ?? 40 0F B6 CF 48 8B 90 90 00 00 00 E8 ?? ?? ?? ?? 49 8B 76 08 33 FF 48 89 44 24 30 48 8D 84 24 90 "
    "00 00 00 48 89 44 24 40 4C 89 74 24 38 48 85 F6 74 61 66 0F 1F 44 00 00 48 89 BC 24 98 00 00 00 49 3B 7E 08 72 21 48 8D "
    "84 24 98 00 00 00 4C 89 74 24 28 48 8D 4C 24 20 48 89 44 24 20 E8 ?? ?? ?? ?? 84 C0 74 01 CC 49 8B 06 4C 8D 44 24 30 48 "
    "8B 8C 24 98 00 00 00 48 8D 15 ?? ?? ?? ?? 48 8B 0C C8 E8 ?? ?? ?? ?? 48 FF C7 48 3B FE 72 A9 49 8B 76 08 49 8B 06 48 8D "
    "0C F0 48 3B C1 74 32 44 8B 93 80 00 00 00 66 90 4C 8B 00 45 39 90 80 00 00 00 74 14 44 8B 8B 84 00 00 00 45 39 88 84 00 "
    "00 00 0F 85 B0 00 00 00 48 83 C0 08 48 3B C1 75 D7 49 8B 16 4C 8B B4 24 88 00 00 00 48 3B D0 74 33 44 8B 93 80 00 00 00 "
    "4C 8B 0A 45 39 91 80 00 00 00 0F 85 C2 00 00 00 8B 8B 84 00 00 00 41 39 89 84 00 00 00 0F 85 AF 00 00 00 48 83 C2 08 48 "
    "3B D0 75 D4 45 84 FF 4C 8B 7C 24 50 74 50 E8 ?? ?? ?? ?? 48 8B 80 20 01 00 00 49 3B C4 75 3F E8 ?? ?? ?? ?? 48 8B F8 48 "
    "8B 70 28 48 8B DE 83 E3 7F 75 0B 48 8B D6 48 8B C8 E8 ?? ?? ?? ?? 48 C1 E3 05 48 03 5F 48 C6 03 0F 0F 31 48 C1 E2 20 48 "
    "0B C2 48 89 43 01 48 8D 46 01 48 89 47 28 48 83 C4 58 41 5C 5F 5E 5B C3 48 83 E9 08 48 3B C1 0F 84 4C FF FF FF 0F 1F 00 "
    "48 8B 11 44 39 92 80 00 00 00 74 17 44 39 8A 84 00 00 00 74 0E 48 83 E9 08 48 3B C1 75 E2 E9 ?? ?? ?? ?? 48 89 10 48 83 "
    "C0 08 4C 89 01 E9 ?? ?? ?? ?? 48 83 E8 08 48 3B D0 0F 84 4D FF FF FF 90 4C 8B 00 45 39 90 80 00 00 00 75 0F 8B 8B 84 00 "
    "00 00 41 39 88 84 00 00 00 74 0E 48 83 E8 08 48 3B D0 75 DC E9 ?? ?? ?? ?? 4C 89 02 48 83 C2 08 4C 89 08 E9 ?? ?? ?? ??";
// The same routine as it is in the running game under D2RLoader 1.4.0-beta (read from the game on 2026-12-12 by this
// plugin's own check; the loader's Diagnostics service calls these changes untracked - no plugin's): its CPU-profiler
// scope at the start (+0x1D..+0x96) and at the end (+0x216..+0x266) is stripped - the profiler test is `xor ecx, ecx`,
// its branch made unconditional (EB), the scope's code NOPs. Every other byte as above. Either form is accepted.
constexpr const char* kFindStripped =
    "40 53 56 57 41 54 48 83 EC 58 4C 89 B4 24 88 00 00 00 48 8B DA 4C 89 7C 24 50 4D 8B F0 33 C9 90 90 90 90 90 90 90 90 90 "
    "90 84 C9 EB 6B 48 89 AC 24 80 00 00 00 41 B7 01 45 33 E4 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 "
    "90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 "
    "90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 EB 0B 4C 8B A4 24 90 00 00 00 "
    "45 32 FF E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 48 85 C0 74 19 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? "
    "0F B6 F8 EB 0C E8 ?? ?? ?? ?? 0F B6 B8 CF 09 00 00 48 8B CB E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8B CB 89 84 24 90 "
    "00 00 00 E8 ?? ?? ?? ?? 40 0F B6 CF 48 8B 90 90 00 00 00 E8 ?? ?? ?? ?? 49 8B 76 08 33 FF 48 89 44 24 30 48 8D 84 24 90 "
    "00 00 00 48 89 44 24 40 4C 89 74 24 38 48 85 F6 74 61 66 0F 1F 44 00 00 48 89 BC 24 98 00 00 00 49 3B 7E 08 72 21 48 8D "
    "84 24 98 00 00 00 4C 89 74 24 28 48 8D 4C 24 20 48 89 44 24 20 E8 ?? ?? ?? ?? 84 C0 74 01 CC 49 8B 06 4C 8D 44 24 30 48 "
    "8B 8C 24 98 00 00 00 48 8D 15 ?? ?? ?? ?? 48 8B 0C C8 E8 ?? ?? ?? ?? 48 FF C7 48 3B FE 72 A9 49 8B 76 08 49 8B 06 48 8D "
    "0C F0 48 3B C1 74 32 44 8B 93 80 00 00 00 66 90 4C 8B 00 45 39 90 80 00 00 00 74 14 44 8B 8B 84 00 00 00 45 39 88 84 00 "
    "00 00 0F 85 B0 00 00 00 48 83 C0 08 48 3B C1 75 D7 49 8B 16 4C 8B B4 24 88 00 00 00 48 3B D0 74 33 44 8B 93 80 00 00 00 "
    "4C 8B 0A 45 39 91 80 00 00 00 0F 85 C2 00 00 00 8B 8B 84 00 00 00 41 39 89 84 00 00 00 0F 85 AF 00 00 00 48 83 C2 08 48 "
    "3B D0 75 D4 45 84 FF 4C 8B 7C 24 50 74 50 33 C0 90 90 90 90 90 90 90 90 90 90 49 3B C4 EB 3F 90 90 90 90 90 90 90 90 90 "
    "90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 "
    "90 90 90 90 90 90 90 90 90 90 90 90 90 90 48 83 C4 58 41 5C 5F 5E 5B C3 48 83 E9 08 48 3B C1 0F 84 4C FF FF FF 0F 1F 00 "
    "48 8B 11 44 39 92 80 00 00 00 74 17 44 39 8A 84 00 00 00 74 0E 48 83 E9 08 48 3B C1 75 E2 E9 ?? ?? ?? ?? 48 89 10 48 83 "
    "C0 08 4C 89 01 E9 ?? ?? ?? ?? 48 83 E8 08 48 3B D0 0F 84 4D FF FF FF 90 4C 8B 00 45 39 90 80 00 00 00 75 0F 8B 8B 84 00 "
    "00 00 41 39 88 84 00 00 00 74 0E 48 83 E8 08 48 3B D0 75 DC E9 ?? ?? ?? ?? 4C 89 02 48 83 C2 08 4C 89 08 E9 ?? ?? ?? ??";
constexpr const char* kVisitThunk = "4C 8B C2 48 8B D1 33 C9 E9 ?? ?? ?? ??";
constexpr const char* kVisit =
    "48 89 5C 24 08 48 89 54 24 10 57 48 83 EC 20 48 8B CA 49 8B D8 48 8B FA E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8B 4B "
    "10 4C 8B 4B 08 4C 8B 03 3B 01 74 2A 49 8D 48 20 4C 3B C1 74 4E 0F 1F 00 41 39 00 74 19 49 83 C0 04 4C 3B C1 75 F2 B8 01 "
    "00 00 00 48 8B 5C 24 30 48 83 C4 20 5F C3 49 8B 01 49 8B 49 08 48 8D 14 C8 48 3B C2 74 10 66 90 48 39 38 74 16 48 83 C0 "
    "08 48 3B C2 75 F2 48 8D 54 24 38 49 8B C9 E8 ?? ?? ?? ?? 48 8B 5C 24 30 B8 01 00 00 00 48 83 C4 20 5F C3";
constexpr const char* kWalk =
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 33 DB 49 8B F0 48 8B EA 48 8B F9 39 59 40 76 17 48 8B 0F 48 "
    "8B D6 48 8B 0C D9 FF D5 85 C0 74 07 FF C3 3B 5F 40 72 E9 48 8B 5C 24 30 48 8B 6C 24 38 48 8B 74 24 40 48 83 C4 20 5F C3";
constexpr size_t kFindVisitLea = 0x16F, kFindWalkCall = 0x17A, kVisitThunkJump = 0x08, kVisitPushCall = 0x86;
// ProcessVisibleRoomSet: its start (the list's first room must be the character's room, +0xCB; the last character room
// at [layer + 0x1DE8]) and its loop after the character's room changed (+0x4D0): the room's entry flag +0x3C, the edge
// heights of rooms in the same row or column, above 0.5 apart -> the call at +0x656 (the site) to +0x6B0200: the room
// is let go (+0x6A3ED0) and made again (+0x6A1930).
constexpr const char* kProcessStart =
    "4C 8B DC 55 53 56 57 49 8D AB E8 FD FF FF 48 81 EC F8 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 B0 01 00 00 4D 89 "
    "63 18 4D 89 6B D8 4D 89 73 D0 4C 8B F2 4D 89 7B C8 4C 8B F9 48 89 54 24 58 E8 ?? ?? ?? ?? 0F B6 80 18 01 00 00 84 C0 74 "
    "62 C6 44 24 42 01 E8 ?? ?? ?? ?? 4C 8B A0 20 01 00 00 4C 89 64 24 70 E8 ?? ?? ?? ?? 48 8B F8 48 8B 70 28 48 8B DE 83 E3 "
    "7F 75 0B 48 8B D6 48 8B C8 E8 ?? ?? ?? ?? 48 C1 E3 05 48 03 5F 48 C6 03 0D 0F 31 48 C1 E2 20 48 0B C2 48 89 43 01 48 8D "
    "05 ?? ?? ?? ?? 48 89 43 09 48 8D 46 01 48 89 47 28 EB 0F 48 8B 44 24 68 48 89 44 24 70 C6 44 24 42 00 49 8B 76 08 48 85 "
    "F6 74 0D E8 ?? ?? ?? ?? 49 8B 0E 48 39 01 74 14 48 8D 4C 24 43 C6 44 24 43 00 E8 ?? ?? ?? ?? 84 C0 74 01 CC 48 85 F6 75 "
    "0C 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 4D 8B 26 49 8B 9F E8 1D 00 00 49 8B 04 24 48 89 44 24 48 4C 8B 68 18";
// The same as it is in the running game (see kFindStripped): its profiler scope (+0x41..+0xB0) stripped.
constexpr const char* kProcessStartStripped =
    "4C 8B DC 55 53 56 57 49 8D AB E8 FD FF FF 48 81 EC F8 02 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 85 B0 01 00 00 4D 89 "
    "63 18 4D 89 6B D8 4D 89 73 D0 4C 8B F2 4D 89 7B C8 4C 8B F9 48 89 54 24 58 33 C0 90 90 90 90 90 90 90 90 90 90 84 C0 EB "
    "62 C6 44 24 42 01 45 33 E4 90 90 90 90 90 90 90 90 90 4C 89 64 24 70 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 "
    "90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 "
    "90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 EB 0F 48 8B 44 24 68 48 89 44 24 70 C6 44 24 42 00 49 8B 76 08 48 85 "
    "F6 74 0D E8 ?? ?? ?? ?? 49 8B 0E 48 39 01 74 14 48 8D 4C 24 43 C6 44 24 43 00 E8 ?? ?? ?? ?? 84 C0 74 01 CC 48 85 F6 75 "
    "0C 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 4D 8B 26 49 8B 9F E8 1D 00 00 49 8B 04 24 48 89 44 24 48 4C 8B 68 18";
constexpr const char* kProcessLoop =
    "4C 8B 16 4C 3B D0 0F 84 84 01 00 00 41 83 7D 74 02 4D 8B 52 18 75 2B 41 83 7A 74 02 75 24 49 8B 42 40 48 8B 50 08 49 8B "
    "45 40 48 8B 48 08 48 8B 82 90 00 00 00 48 39 81 90 00 00 00 0F 84 49 01 00 00 4D 8B 04 24 49 8B 4C 24 08 48 69 F9 B0 02 "
    "00 00 49 03 F8 4C 8B CF 4C 3B C7 0F 84 2A 01 00 00 4D 8B 9A B8 01 00 00 49 BC 83 BE A0 2F E8 0B FA 02 0F 1F 40 00 66 66 "
    "0F 1F 84 00 00 00 00 00 49 8B C9 49 8B C4 49 2B C8 48 F7 E9 48 C1 FA 04 48 8B C2 48 C1 E8 3F 48 03 D0 48 69 C2 B0 02 00 "
    "00 49 03 C0 4C 39 18 73 09 4C 8D 80 B0 02 00 00 EB 03 4C 8B C8 4D 3B C1 75 C6 49 8B 8F B8 02 00 00 4D 8D A7 B0 02 00 00 "
    "4C 3B C7 0F 84 BA 00 00 00 49 8B 00 49 39 82 B8 01 00 00 73 17 48 69 C1 B0 02 00 00 4C 8B C7 49 03 04 24 48 3B F8 0F 84 "
    "97 00 00 00 41 80 78 3C 00 0F 85 81 00 00 00 41 8B 42 60 41 3B 45 60 7D 17 41 8B 45 64 41 39 42 64 75 78 F3 0F 10 43 28 "
    "F3 41 0F 10 48 30 EB 49 75 17 41 8B 45 64 41 39 42 64 7D 28 F3 0F 10 43 2C F3 41 0F 10 48 34 EB 30 7E 17 41 8B 45 64 41 "
    "39 42 64 75 46 F3 0F 10 43 30 F3 41 0F 10 48 28 EB 17 75 37 41 8B 45 64 41 39 42 64 7E 2D F3 0F 10 43 34 F3 41 0F 10 48 "
    "2C F3 0F 58 43 38 F3 41 0F 58 48 38 F3 0F 5C C1 0F 54 C6 0F 2F C7 76 0B 49 8B D2 49 8B CF E8 ?? ?? ?? ??";
// +0x6B0200, whole: let go (+0x18, type 1), for a preset room its bookkeeping, made again (+0xEC: ActivateTranslatedRoom,
// mode 0), the layer's "something changed" byte +0x1E3C.
constexpr const char* kReheight =
    "40 53 57 48 83 EC 28 48 89 74 24 50 41 B8 01 00 00 00 48 8B F1 48 8B FA E8 ?? ?? ?? ?? 33 DB 83 7F 74 02 0F 85 BA 00 00 00 "
    "48 8D 8E 90 02 00 00 48 89 6C 24 48 48 8B 41 08 4C 89 74 24 20 48 8D 14 C0 48 8B 01 48 8D 1C D0 48 8D 97 90 00 00 00 E8 "
    "?? ?? ?? ?? 48 8B C8 48 3B C3 74 11 48 8B 00 48 39 87 90 00 00 00 48 0F 43 D9 48 8B CB 48 8B 47 40 4C 8D 71 08 49 8B CE "
    "48 8B 50 08 48 81 C2 90 00 00 00 E8 ?? ?? ?? ?? 49 8B 4E 08 48 8B E8 48 C1 E1 06 49 03 0E 48 3B C1 75 14 48 8D 4C 24 40 "
    "C6 44 24 40 00 E8 ?? ?? ?? ?? 84 C0 74 01 CC 48 8B 5D 18 48 85 DB 74 15 8B 43 08 85 C0 74 0E 8D 50 01 F0 0F B1 53 08 74 "
    "04 85 C0 75 F2 48 8B D5 49 8B CE E8 ?? ?? ?? ?? 4C 8B 74 24 20 48 8B 6C 24 48 45 33 C0 48 8B D7 48 8B CE E8 ?? ?? ?? ?? "
    "C6 86 3C 1E 00 00 01";
constexpr size_t kProcessCentreCall = 0xCB, kProcessLoopAt = 0x4D0, kProcessSite = 0x656, kReheightActivateCall = 0xEC;
// ActivateTranslatedRoom (+0x6A1930), its preset branch (+0x132): a map room of type 2 (+0x74) gets its scene from the
// layer's prefetched scenes ([layer + 0x250] entries of 0x18 bytes, count [layer + 0x258], each keyed by the map room's
// id [+0x1B8]); without one there it asks for the scene with the call's mode - 0 in play: the game then waits for it.
// PrefetchRoomSet (+0x6AE940, called at +0x1E2 of the per-tick part read) fills those entries for every preset room of
// its (one step wider) list, asking without waiting; it works on [layer + 0x250] and [layer + 0x270] (+0xBC).
constexpr const char* kActivatePreset =
    "8B 47 74 85 C0 75 12 48 8D 05 ?? ?? ?? ?? 41 B9 1E 0E 00 00 E9 ?? ?? ?? ?? 41 BE FF FF FF FF 83 F8 02 0F 85 FD 00 00 00 "
    "49 8B 87 58 02 00 00 48 8D 97 B8 01 00 00 48 8D 0C 40 49 8B 87 50 02 00 00 48 8D 1C C8 49 8D 8F 50 02 00 00 E8 ?? ?? ?? "
    "?? 48 3B C3 74 10 48 8B 00 48 39 87 B8 01 00 00 0F 83 B1 00 00 00";
constexpr const char* kPrefetchMaps = "48 8D BD 70 02 00 00 4C 8D BD 50 02 00 00";
constexpr size_t kActivatePresetAt = 0x132, kTickPrefetchSetCall = 0x1E2, kPrefetchMapsAt = 0xBC;
constexpr size_t kDrlgType = 0x74, kDrlgId = 0x1B8, kLayerScenes = 0x250, kSceneEntry = 0x18;
constexpr int32_t kDrlgPreset = 2;
constexpr size_t kFindLength = 5, kReheightLength = 5;  // both sites are a `call rel32`

// 0.4.0, aggro stretch. The distance routine (+0x5968A0), whole: the unit's type ([unit]) 2, 4, 5 -> [[unit+0x38]+0x10] /
// +0x14, else the getters (calls at +0x56 and +0x8D: +0x341A20 / +0x341A30 on [unit+0x38], 0 without it); |dx|, |dy|
// (cmovns); 2 max + min, halved towards zero.
constexpr const char* kDistance =
    "48 89 5C 24 08 48 89 6C 24 18 48 89 74 24 20 57 41 56 41 57 48 83 EC 20 41 8B F0 8B FA 48 8B D9 48 85 C9 75 13 88 4C 24 48 "
    "48 8D 4C 24 48 E8 ?? ?? ?? ?? 84 C0 74 01 CC 8B 13 33 ED 8B CA 83 E9 02 74 24 83 E9 02 74 1F 83 F9 01 74 1A 48 8B 4B 38 48 "
    "85 C9 74 0C E8 ?? ?? ?? ?? 8B 13 44 8B F0 EB 0D 44 8B F5 EB 08 48 8B 43 38 44 8B 70 10 45 8B FE 44 2B FF 83 EA 02 74 1C 83 "
    "EA 02 74 17 83 FA 01 74 12 48 8B 4B 38 48 85 C9 74 10 E8 ?? ?? ?? ?? 8B E8 EB 07 48 8B 43 38 8B 68 14 41 2B FE 8B C5 2B C6 "
    "45 85 FF 41 0F 49 FF 2B F5 85 C0 0F 49 F0 8D 04 7E 3B FE 7F 03 8D 04 77 48 8B 5C 24 40 99 48 8B 6C 24 50 2B C2 48 8B 74 24 "
    "58 D1 F8 48 83 C4 20 41 5F 41 5E 5F C3";
constexpr size_t kDistanceGetX = 0x56, kDistanceGetY = 0x8D;
constexpr const char* kGetX = "0F B7 41 02 C3";  // +0x341A20: x = the path's word at +2
constexpr const char* kGetY = "0F B7 41 06 C3";  // +0x341A30: y = the path's word at +6
// The target picker's hostile path (from +0x595AFB): the players' loop (distance call +0x0A; < 55 (0x37); < the limit
// r14d; the line-of-sight test), their followers (+0x7B), the next list (+0xD2) and the one after it (+0x154).
constexpr const char* kPickCalls =
    "8B 54 24 38 44 8B C6 48 8B CF E8 ?? ?? ?? ?? 8B F0 8B 44 24 58 3B F0 0F 42 C6 89 44 24 58 83 FE 37 73 6B 48 8B CF E8 ?? ?? "
    "?? ?? 85 C0 B8 FF FF FF 7F 0F 45 F0 41 3B F6 73 29 45 85 ED 74 15 41 B8 04 00 00 00 48 8B D7 49 8B CF E8 ?? ?? ?? ?? 85 C0 "
    "75 0F 44 8B F6 89 74 24 3C 4C 8B E7 48 89 7C 24 60 48 8B 5B 10 48 85 DB 74 18 48 8B 3B 44 8B 44 24 34 48 8B CF 8B 54 24 38 "
    "E8 ?? ?? ?? ?? 8B F0 EB B1 4C 89 64 24 78 44 89 74 24 48 48 8B 44 24 50 48 8B 58 08 48 83 C0 08 48 83 6D 88 01 48 89 44 24 "
    "50 0F 85 EA FE FF FF 48 85 DB 74 6F 0F 1F 44 00 00 48 8B 3B 48 8B CF E8 ?? ?? ?? ?? 38 44 24 30 75 41 44 8B 44 24 34 48 8B "
    "CF 8B 54 24 38 E8 ?? ?? ?? ?? 8B F0 41 3B C6 73 29 45 85 ED 74 15 41 B8 04 00 00 00 48 8B D7 49 8B CF E8 ?? ?? ?? ?? 85 C0 "
    "75 0F 44 8B F6 89 74 24 3C 4C 8B E7 48 89 7C 24 60 48 8B 5B 10 48 85 DB 75 A5 48 8B 44 24 50 4C 89 64 24 78 44 89 74 24 48 "
    "48 8B 78 08 45 33 ED 48 85 FF 0F 84 B6 02 00 00 44 8B 64 24 44 44 8B 74 24 34 48 8B 1F 48 8B CB E8 ?? ?? ?? ?? 38 44 24 30 "
    "75 3A 8B 54 24 38 45 8B C6 48 8B CB E8 ?? ?? ?? ??";
constexpr size_t kPickCall[4] = {0x0A, 0x7B, 0xD2, 0x154};
// The picker's exit (from +0x595EE0): no target -> 0 and the nearest player's distance out; a target -> +0x348650,
// then `mov rax, r12; mov rcx, [rbp-0x68]; mov [rcx], r14d` (+0x69, the hook: 10 bytes), r12 and r14 restored.
constexpr const char* kPickExit =
    "4C 8B AC 24 B0 01 00 00 4D 85 E4 75 15 48 8B 4D 90 8B 44 24 58 44 89 21 48 8B 4D 98 89 01 33 C0 EB 51 49 8B CF E8 ?? ?? ?? "
    "?? 83 F8 02 74 23 48 8B 45 A0 48 8B 4C 24 70 66 83 48 38 08 48 85 C9 74 10 83 7C 24 68 00 B8 00 00 00 00 0F 94 C0 89 41 24 "
    "45 33 C9 45 33 C0 49 8B D4 49 8B CF E8 ?? ?? ?? ?? 48 8B 4D 90 89 01 49 8B C4 48 8B 4D 98 44 89 31 4C 8B A4 24 B8 01 00 00 "
    "4C 8B B4 24 A8 01 00 00";
constexpr size_t kPickExitHook = 0x69, kPickExitLength = 10, kAggroCallLength = 5;

constexpr uint32_t k19_9 = 0x40071C72, kHalf = 0x3F000000, kMinusHalf = 0xBF000000, k2160 = 0x45070000;
// The four instructions replaced (whole instructions; the hooks are shown exactly these bytes).
constexpr size_t kBarsLength = 8, kMouseLength = 8, kVignetteLength = 7, kLayoutLength = 5;

struct Game {
  const uint8_t* bars = nullptr;
  const uint8_t* mouse = nullptr;
  const uint8_t* vignette = nullptr;
  const uint8_t* bars_site = nullptr;
  const uint8_t* mouse_site = nullptr;
  const uint8_t* vignette_site = nullptr;
  const uint8_t* ratio = nullptr;      // the game's 19/9 (left alone)
  const uint8_t* manager_slot = nullptr;
  const uint8_t* hd_test = nullptr;
  const uint8_t* window_size = nullptr;
  const uint8_t* vignette_made = nullptr;
  const uint8_t* layout = nullptr;
  const uint8_t* layout_site = nullptr;
  const uint8_t* width_setter = nullptr;
  const uint8_t* resize = nullptr;
  // 0.3.0 (only looked for with draw_distance = "far"):
  const uint8_t* tick = nullptr;           // the engine's per-tick step around the call (+0x6B3F24)
  const uint8_t* find_site = nullptr;      // its call of FindRoomsVisibleToRoomSet (+0x6B3F92)
  const uint8_t* find = nullptr;           // FindRoomsVisibleToRoomSet (+0x6A8F60)
  const uint8_t* visit = nullptr;          // its neighbour visitor (+0x69EF70)
  const uint8_t* walk = nullptr;           // its neighbour walk (+0x2EFFA0)
  const uint8_t* push = nullptr;           // the list's push (+0x1FB710)
  const uint8_t* process = nullptr;        // ProcessVisibleRoomSet (+0x6AF860)
  const uint8_t* reheight_site = nullptr;  // its call of the height re-check (+0x6AFEB6)
  const uint8_t* reheight = nullptr;       // the room made again (+0x6B0200)
  const uint8_t* activate = nullptr;       // ActivateTranslatedRoom (+0x6A1930)
  const uint8_t* prefetch = nullptr;       // PrefetchRoomSet (+0x6AE940)
  // 0.4.0 (only looked for with aggro other than "game"):
  const uint8_t* distance = nullptr;       // the distance routine (+0x5968A0)
  const uint8_t* pick_calls = nullptr;     // the picker's hostile path (+0x595AFB)
  const uint8_t* pick_site[4] = {};        // its four calls of the distance routine
  const uint8_t* pick_exit = nullptr;      // the picker's exit with a target, the three instructions (+0x595F49)
};
Game g_game;
std::atomic<int> g_bound{0};  // 0 not yet, 1 hooked, -1 not as expected (nothing changed), -2 off, 2 unloaded
char g_far_refusal[400] = {};  // why the draw distance's places were not as read (then drawing further stays off)
int g_far_notes = 0;
char g_aggro_refusal[400] = {};  // 0.4.0: why the aggro stretch's places were not as read (then it stays off)
int g_aggro_notes = 0;

// When a draw-distance place is not as read: which bytes differ, the live bytes beside the bytes read (?? = any), and
// what the loader knows about changes there (its Diagnostics service: a plugin's hook or patch, or untracked).
void note_mismatch(const char* topic, int* notes, uintptr_t base, const Range& text, const uint8_t* at, const char* pattern, const char* what);
void note_far_mismatch(uintptr_t base, const Range& text, const uint8_t* at, const char* pattern, const char* what) {
  note_mismatch("Draw distance check", &g_far_notes, base, text, at, pattern, what);
}
// (0.4.0: the same for any part: topic names it in the log.)
void note_mismatch(const char* topic, int* notes, uintptr_t base, const Range& text, const uint8_t* at, const char* pattern, const char* what) {
  if (++*notes > 12) return;
  const Pattern p = parse(pattern);
  const auto rva = [&](const void* q) { return static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(q) - base); };
  if (!at || !text.has(at, p.size)) {
    logf(true, "%s: %s - the place found (+0x%llX) is not within the game's code.", topic, what, at ? rva(at) : 0ull);
    return;
  }
  size_t first = p.size, count = 0;
  for (size_t i = 0; i < p.size; ++i)
    if (p.fixed[i] && at[i] != p.byte[i]) {
      if (first == p.size) first = i;
      ++count;
    }
  if (first == p.size) first = 0;
  logf(true, "%s: %s at +0x%llX (%zu bytes): %zu differ from the bytes read, the first at +0x%zX (+0x%llX): live %02X, read %02X.",
       topic, what, rva(at), p.size, count, first, rva(at + first), at[first], p.byte[first]);
  for (size_t off = 0; off < p.size; off += 48) {
    char live[48 * 3 + 1] = {}, want[48 * 3 + 1] = {};
    for (size_t i = off; i < p.size && i < off + 48; ++i) {
      std::snprintf(live + (i - off) * 3, 4, "%02X ", at[i]);
      if (p.fixed[i]) std::snprintf(want + (i - off) * 3, 4, "%02X ", p.byte[i]);
      else std::snprintf(want + (i - off) * 3, 4, "?? ");
    }
    logf(true, "  +0x%llX live: %s", rva(at + off), live);
    logf(true, "  +0x%llX read: %s", rva(at + off), want);
  }
  const D2RL::DiagnosticsService* diag = nullptr;
  if (!g_ctx || g_ctx->QueryService(&diag) != D2RL::ServiceQueryResult::Success ||
      !D2RL::HasDiagnosticsServiceField(diag, D2RL::DiagnosticsServiceEnumerateModificationRangesFieldEnd) || !diag->enumerateModificationRanges) {
    logf(true, "  (the loader's diagnostics service is not available here)");
    return;
  }
  static uint8_t expected[sizeof(Pattern::byte)];
  for (size_t i = 0; i < p.size; ++i) expected[i] = p.fixed[i] ? p.byte[i] : at[i];
  D2RL::Diagnostics::HookQuery query{};
  query.structSize = D2RL::Diagnostics::HookQuerySize;
  query.rva = rva(at);
  query.expected = expected;
  query.expectedSize = static_cast<uint32_t>(p.size);
  static D2RL::Diagnostics::ModificationRange ranges[16];
  for (auto& r : ranges) {
    r = D2RL::Diagnostics::ModificationRange{};
    r.structSize = D2RL::Diagnostics::ModificationRangeSize;
  }
  uint32_t n = 0;
  auto result = diag->enumerateModificationRanges(g_ctx, &query, nullptr, 0, &n);
  if (n) result = diag->enumerateModificationRanges(g_ctx, &query, ranges, n < 16 ? n : 16, &n);
  if (!n) {
    logf(true, "  the loader: no change known there (result %u).", static_cast<unsigned>(result));
    return;
  }
  for (uint32_t i = 0; i < n && i < 16; ++i) {
    const auto& r = ranges[i];
    const char* state = r.state == D2RL::Diagnostics::ModificationState::Tracked ? "tracked (a plugin's)" :
                        r.state == D2RL::Diagnostics::ModificationState::Untracked ? "untracked (no known owner)" : "unchanged";
    const char* kind = r.kind == D2RL::Diagnostics::ModificationKind::InlineHook ? "inline hook" : r.kind == D2RL::Diagnostics::ModificationKind::BytePatch ? "byte patch" :
                       r.kind == D2RL::Diagnostics::ModificationKind::Multiple ? "several" : "unknown kind";
    const char* through = r.callThrough == D2RL::Diagnostics::CallThroughState::Yes ? "yes" : r.callThrough == D2RL::Diagnostics::CallThroughState::No ? "no" : "unknown";
    char owner[65] = {};
    std::memcpy(owner, r.ownerPluginId, 64);
    logf(true, "  the loader: +0x%llX, %u bytes: %s, %s, call-through %s, owner %s (result %u).", static_cast<unsigned long long>(r.rva), r.size, state, kind,
         through, owner[0] ? owner : "-", static_cast<unsigned>(result));
  }
}

bool locate(uintptr_t base, const char** missing) {
  Range image, text;
  *missing = nullptr;
  g_game = Game{};
  if (!code_of(base, &image, &text)) {
    *missing = "the game's code (it cannot be read)";
    return false;
  }
  const auto one = [&](const char* pattern, const char* what) -> const uint8_t* {
    const uint8_t* at[2] = {};
    const int n = find(text.from, text.size, pattern, at);
    if (n == 1) return at[0];
    if (!*missing) *missing = what;
    return nullptr;
  };
  const uint8_t* bars = one(kBars, "the black bars step (\"Letterboxing\")");
  const uint8_t* mouse = one(kMouse, "the mouse position routine");
  const uint8_t* vignette = one(kVignette, "the vignette's draw step");
  const uint8_t* made = one(kVignetteMade, "the vignette surface's creation");
  const uint8_t* layout = one(kLayout, "the interface manager's layout routine");
  const uint8_t* resize = one(kResize, "the interface manager's check for a changed window");
  if (*missing) return false;
  const auto is = [&](const uint8_t* at, const char* pattern) {
    const Pattern p = parse(pattern);
    return text.has(at, p.size) && matches(at, p);
  };
  const auto data = [&](const uint8_t* at, size_t n) { return image.has(at, n) && readable(at, n); };
  const uint8_t* name = rip_of(bars + kBarsName, 3, 7);
  const uint8_t* ratio = rip_of(bars + kBarsSite, 4, 8);
  const uint8_t* half = rip_of(mouse + kMouseHalf, 4, 8);
  const uint8_t* slot = rip_of(bars + kBarsSlot1, 3, 7);
  const uint8_t* window_size = target_of(bars + kBarsWindowCall);
  const uint8_t* hd = target_of(mouse + kMouseHdCall1);
  const uint8_t* made_name = rip_of(made + kVignetteMadeName, 3, 7);
  if (!data(name, sizeof(kLetterboxing)) || std::memcmp(name, kLetterboxing, sizeof(kLetterboxing)) != 0)
    *missing = "the black bars step (its profiling name is not \"Letterboxing\")";
  else if (rip_of(mouse + kMouseSite, 4, 8) != ratio)
    *missing = "the 19/9 the bars and the mouse use (they read different places)";
  else if (!data(ratio, 4) || u32_at(ratio) != k19_9)
    *missing = "the 19/9 the bars and the mouse use (it is not 19/9)";
  else if (!data(half, 4) || u32_at(half) != kHalf)
    *missing = "the mouse clamp's 0.5";
  else if (rip_of(bars + kBarsSlot2, 3, 7) != slot || !data(slot, 8))
    *missing = "the interface manager's pointer (the bars step reads two different ones)";
  else if (target_of(mouse + kMouseWindowCall1) != window_size || target_of(mouse + kMouseWindowCall2) != window_size || !text.has(window_size, 0x20))
    *missing = "the window size routine (the bars and the mouse use different ones)";
  else if (target_of(mouse + kMouseHdCall2) != hd || !is(hd, kHdTest))
    *missing = "the HD test the mouse code calls";
  else if (rip_of(hd, 3, 7) != slot)
    *missing = "the HD test (it reads another interface manager pointer than the bars step)";
  else if (target_of(hd + 0x14) != target_of(bars + kBarsBlendCall) || !is(target_of(hd + 0x14), kBlend))
    *missing = "the HD test's fall-back (the legacy/HD blend)";
  else if (!data(made_name, sizeof(kVignetteName)) || std::memcmp(made_name, kVignetteName, sizeof(kVignetteName)) != 0)
    *missing = "the vignette surface (the surface at +0x15660 is not the one \"Create Vignette Surface\" makes)";
  else if (!data(rip_of(layout + kLayoutScale, 4, 8), 4) || u32_at(rip_of(layout + kLayoutScale, 4, 8)) != k2160)
    *missing = "the interface layout's 2160";
  else if (rip_of(layout + kLayoutHalf, 4, 8) != half)
    *missing = "the interface layout's rounding (its 0.5 is not the mouse clamp's)";
  else if (rip_of(layout + kLayoutCentre1, 4, 8) != rip_of(layout + kLayoutCentre2, 4, 8) || !data(rip_of(layout + kLayoutCentre1, 4, 8), 4) ||
           u32_at(rip_of(layout + kLayoutCentre1, 4, 8)) != kMinusHalf)
    *missing = "the interface layout's centring (-0.5)";
  else if (target_of(layout + kLayoutWidthCall1) != target_of(layout + kLayoutWidthCall2) || !text.has(target_of(layout + kLayoutWidthCall1), 0x20))
    *missing = "the interface layout's width setter (its two branches call different ones)";
  else if (target_of(resize + kResizeLayoutCall) != layout)
    *missing = "the interface manager's check for a changed window (it does not lay out with the layout routine found)";
  else if (target_of(resize + kResizeScaleCall) != target_of(layout + kLayoutScaleCall) ||
           target_of(resize + kResizeSafeCall) != target_of(layout + kLayoutSafeCall))
    *missing = "the interface manager's check for a changed window (it measures the window differently from the layout)";
  if (*missing) return false;
  // 0.3.0: the draw distance's places, only with draw_distance = "far" (with "game" nothing of them is used). If one
  // is not as read, drawing further stays off - nothing of it is changed, the log says why and what differs - and
  // the rest (the places above, all as read) works as 0.2.1 did.
  const uint8_t *tick = nullptr, *find = nullptr, *visit = nullptr, *walk = nullptr, *process = nullptr, *reheight = nullptr;
  g_far_refusal[0] = 0;
  if (g_settings.draw_far) {
    const char* why = nullptr;
    const auto check = [&](const uint8_t* at, const char* pattern, const char* what) {
      if (is(at, pattern)) return true;
      if (!why) why = what;
      note_far_mismatch(base, text, at, pattern, what);
      return false;
    };
    const auto fail = [&](const char* what) {
      if (!why) why = what;
      return false;
    };
    // Either form: as in the copy read, or with the game's profiler scopes stripped (as it runs under loader 1.4.0).
    const auto check2 = [&](const uint8_t* at, const char* pattern, const char* stripped, const char* what) {
      if (is(at, pattern) || is(at, stripped)) return true;
      if (!why) why = what;
      note_far_mismatch(base, text, at, stripped, what);
      return false;
    };
    const uint8_t* hits[2] = {};
    const int n = find_pattern(text.from, text.size, kTick, hits);
    if (n != 1) {
      fail(n ? "the graphics engine's per-tick room step (found twice)" : "the graphics engine's per-tick room step");
    } else {
      tick = hits[0];
      find = target_of(tick + kTickSite);
      process = target_of(tick + kTickProcessCall);
      if (check2(find, kFind, kFindStripped, "FindRoomsVisibleToRoomSet (the routine the engine calls is not the one read)")) {
        if (target_of(tick + kTickPrefetchCall) != find || target_of(tick + kTickLastCall) != find)
          fail("FindRoomsVisibleToRoomSet (the engine's later calls on the same list go elsewhere)");
        const uint8_t* thunk = rip_of(find + kFindVisitLea, 3, 7);
        if (check(thunk, kVisitThunk, "FindRoomsVisibleToRoomSet's neighbour visitor (its thunk)") &&
            check(visit = target_of(thunk + kVisitThunkJump), kVisit, "FindRoomsVisibleToRoomSet's neighbour visitor") &&
            (target_of(visit + kVisitPushCall) != target_of(tick + kTickPushCall) || !text.has(target_of(visit + kVisitPushCall), 0x40)))
          fail("the room list's push (the visitor and the engine put rooms in with different routines)");
        check(walk = target_of(find + kFindWalkCall), kWalk, "FindRoomsVisibleToRoomSet's neighbour walk");
      }
      if (check2(process, kProcessStart, kProcessStartStripped, "ProcessVisibleRoomSet (its start)") &&
          target_of(process + kProcessCentreCall) != target_of(tick + kTickCentreCall))
        fail("ProcessVisibleRoomSet (its check that the character's room comes first uses another routine)");
      if (text.has(process, kProcessSite + 5) &&
          check(process + kProcessLoopAt, kProcessLoop, "ProcessVisibleRoomSet's height re-check after the character's room changed") &&
          check(reheight = target_of(process + kProcessSite), kReheight, "the height re-check (+0x6B0200)"))
        check(target_of(reheight + kReheightActivateCall) + kActivatePresetAt, kActivatePreset, "ActivateTranslatedRoom's preset scenes");
      check(target_of(tick + kTickPrefetchSetCall) + kPrefetchMapsAt, kPrefetchMaps, "PrefetchRoomSet's prefetched scenes");
    }
    if (why) {
      std::snprintf(g_far_refusal, sizeof(g_far_refusal), "%s", why);
      tick = nullptr;
    }
  }
  // 0.4.0: the aggro stretch's places, only with aggro other than "game". If one is not as read, the stretch stays off -
  // nothing of it is changed, the log says why - and the rest works as 0.3.1 did.
  const uint8_t *distance = nullptr, *pick_calls = nullptr, *pick_exit = nullptr;
  g_aggro_refusal[0] = 0;
  if (g_settings.aggro != Aggro::Game) {
    const char* why = nullptr;
    const auto check = [&](const uint8_t* at, const char* pattern, const char* what) {
      if (why) return false;
      if (is(at, pattern)) return true;
      why = what;
      note_mismatch("Aggro check", &g_aggro_notes, base, text, at, pattern, what);
      return false;
    };
    const auto unique = [&](const char* pattern, const char* what) -> const uint8_t* {
      if (why) return nullptr;
      const uint8_t* at[2] = {};
      const int n = find_pattern(text.from, text.size, pattern, at);
      if (n == 1) return at[0];
      why = what;
      if (n == 0 && g_aggro_notes++ < 12) logf(true, "Aggro check: %s - not found in the game's code.", what);
      if (n > 1 && g_aggro_notes++ < 12) logf(true, "Aggro check: %s - found more than once.", what);
      return nullptr;
    };
    pick_calls = unique(kPickCalls, "the target picker's hostile path (+0x595AFB)");
    pick_exit = unique(kPickExit, "the target picker's exit (+0x595EE0)");
    if (pick_calls) {
      distance = target_of(pick_calls + kPickCall[0]);
      for (size_t i = 1; i < 4 && !why; ++i)
        if (target_of(pick_calls + kPickCall[i]) != distance) why = "the target picker's distance calls (they go to different routines)";
      if (check(distance, kDistance, "the distance routine (+0x5968A0)")) {
        check(target_of(distance + kDistanceGetX), kGetX, "the distance routine's x getter (+0x341A20)");
        check(target_of(distance + kDistanceGetY), kGetY, "the distance routine's y getter (+0x341A30)");
      }
    }
    if (pick_exit && !why && pick_calls && !(pick_exit > pick_calls && pick_exit - pick_calls < 0x1000))
      why = "the target picker's exit (not in the same routine as its hostile path)";
    if (why) {
      std::snprintf(g_aggro_refusal, sizeof(g_aggro_refusal), "%s", why);
      distance = pick_calls = pick_exit = nullptr;
    }
  }
  g_game.bars = bars;
  g_game.mouse = mouse;
  g_game.vignette = vignette;
  g_game.bars_site = bars + kBarsSite;
  g_game.mouse_site = mouse + kMouseSite;
  g_game.vignette_site = vignette + kVignetteSite;
  g_game.ratio = ratio;
  g_game.manager_slot = slot;
  g_game.hd_test = hd;
  g_game.window_size = window_size;
  g_game.vignette_made = made;
  g_game.layout = layout;
  g_game.layout_site = layout + kLayoutSite;
  g_game.width_setter = target_of(layout + kLayoutWidthCall2);
  g_game.resize = resize;
  if (tick) {
    g_game.tick = tick;
    g_game.find_site = tick + kTickSite;
    g_game.find = find;
    g_game.visit = visit;
    g_game.walk = walk;
    g_game.push = target_of(tick + kTickPushCall);
    g_game.process = process;
    g_game.reheight_site = process + kProcessSite;
    g_game.reheight = reheight;
    g_game.activate = target_of(reheight + kReheightActivateCall);
    g_game.prefetch = target_of(tick + kTickPrefetchSetCall);
  }
  if (pick_calls) {
    g_game.distance = distance;
    g_game.pick_calls = pick_calls;
    for (size_t i = 0; i < 4; ++i) g_game.pick_site[i] = pick_calls + kPickCall[i];
    g_game.pick_exit = pick_exit + kPickExitHook;
  }
  return true;
}

// --- the log of what the replacement instructions see ------------------------------------------------------------------
std::atomic<int> g_lines{0};
constexpr int kMaxLines = 200;

float float_of(uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, 4);
  return f;
}

// One line about a window size the bars step used.
void describe_window(uint32_t w, uint32_t h, char* out, size_t size) {
  const float game = static_cast<float>(h) * float_of(k19_9);
  if (!h) {
    std::snprintf(out, size, "%u x %u", w, h);
    return;
  }
  const double ratio = static_cast<double>(w) / h;
  if (static_cast<float>(w) > game)
    std::snprintf(out, size, "%u x %u (ratio %.3f, wider than 19:9 = 2.111): the picture is lifted to the full width %u (the game's 19:9 width "
                  "would be %.0f, black bars of %d pixels each side); the mouse works across the whole width", w, h, ratio, w, game,
                  static_cast<int>((static_cast<float>(w) - game) / 2));
  else
    std::snprintf(out, size, "%u x %u (ratio %.3f, 19:9 or narrower): the game's own values (nothing changed)", w, h, ratio);
}

// One line about a layout the interface manager made (virtual width and scale as the HD branch had them).
void describe_layout(uint32_t virtual_width, float scale, uint32_t limit, char* out, size_t size) {
  const uint32_t width = virtual_width < limit ? virtual_width : limit;
  const double offset = (static_cast<double>(virtual_width) - width) * scale / 2.0;
  char limit_text[40];
  if (limit == kNoInterfaceLimit) std::snprintf(limit_text, sizeof(limit_text), "none (\"window\")");
  else std::snprintf(limit_text, sizeof(limit_text), "%u", limit);
  std::snprintf(out, size, "virtual width %u (window %.0f pixels at scale %.4f), limit %s -> interface width %u (%.0f pixels), %.0f pixels in from "
                "each side%s", virtual_width, virtual_width * scale, scale, limit_text, width, width * scale, offset,
                virtual_width <= kGameInterface ? " (19:9 or narrower: as the game has it)" : (width == kGameInterface ? " (the game's 19:9)" : ""));
}

// --- in a game, or at the menus before a game -------------------------------------------------------------------------
// Decided on the loader's UI thread: by the loader's own IsInGame (D2RCore.dll, public export, ordinal 13) when it is
// there, checked about ten times a second and at once on the loader's GameJoined / GameLeft events; without it, by
// those events alone. The picture is lifted in a game always, at the menus only with title_screen = "wide". The bars,
// mouse and vignette follow at once (they compute their values on every call). The interface width is set when the
// game lays its interface out; on a change of state the plugin has the game do that again, the way it does after a
// window resize: the window size the last layout stored ([manager + 0xBC]) is made one pixel different, and the
// manager's own update - on this same thread, which the plugin checks first - notices "the window changed", lays the
// interface out again and updates its panels.
using IsInGameFn = bool(__cdecl*)();
IsInGameFn g_is_in_game = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
bool g_hooked = false;                   // every hook is in
std::atomic<int> g_in_game{-1};          // -1 not known yet, 0 at the menus, 1 in a game (written on the UI thread)
std::atomic<int> g_event_in_game{0};     // from the loader's events
std::atomic<int> g_poll_pending{0};
uint32_t g_relayout_count = 0;           // uw_layout_count when a new layout was asked for
uint64_t g_relayout_tick = 0;            // when
bool g_relayout_pending = false;         // a new layout was asked for and has not come yet
bool g_relayout_warned = false;
int g_state_lines = 0;
constexpr int kMaxStateLines = 300;

#ifdef ULTRAWIDE_TEST
uint32_t (*g_test_thread)() = nullptr;
uint64_t (*g_test_tick)() = nullptr;
#endif
uint32_t current_thread() {
#ifdef ULTRAWIDE_TEST
  if (g_test_thread) return g_test_thread();
#endif
  return GetCurrentThreadId();
}
uint64_t now_ms() {
#ifdef ULTRAWIDE_TEST
  if (g_test_tick) return g_test_tick();
#endif
  return GetTickCount64();
}

bool lifted(bool in_game) { return g_hooked && (g_settings.title_wide || in_game); }

void aggro_update(bool in_game);  // 0.4.0 (below)

// The interface's width limit in each state.
uint32_t limit_when(bool lift) { return lift && uw_ui_on ? uw_ui_limit : kGameInterface; }

void request_relayout(const char* why) {
  const void* mgr = nullptr;
  if (g_game.manager_slot && readable(g_game.manager_slot, 8)) mgr = read<const void*>(g_game.manager_slot, 0);
  if (!mgr || !readable(mgr, kManagerSize + 8)) {
    if (++g_state_lines <= kMaxStateLines) logf(false, "  (no interface yet: the game lays it out with the new width when it makes it)");
    return;
  }
  const uint32_t layout_thread = __atomic_load_n(&uw_layout_thread, __ATOMIC_RELAXED), here = current_thread();
  if (!layout_thread) {
    if (++g_state_lines <= kMaxStateLines) logf(false, "  (the interface has not been laid out yet: it gets the new width at its first layout)");
    return;
  }
  if (here != layout_thread) {
    if (++g_state_lines <= kMaxStateLines)
      logf(true, "  The interface was not laid out again: this is thread %u, the game lays it out on thread %u. It keeps its width until the "
           "window changes; the picture itself has followed.", here, layout_thread);
    return;
  }
  const uint32_t stored = read<uint32_t>(mgr, kManagerSize);
  if (stored < 2 || stored > 100000) {
    if (++g_state_lines <= kMaxStateLines) logf(true, "  The interface was not laid out again: its stored window width (%u) is not plausible.", stored);
    return;
  }
  *reinterpret_cast<volatile uint32_t*>(const_cast<uint8_t*>(static_cast<const uint8_t*>(mgr)) + kManagerSize) = stored - 1;
  g_relayout_count = __atomic_load_n(&uw_layout_count, __ATOMIC_RELAXED);
  g_relayout_tick = now_ms();
  g_relayout_pending = true;
  g_relayout_warned = false;
  if (++g_state_lines <= kMaxStateLines)
    logf(false, "  Asked the game to lay the interface out again (as after a window change: stored width %u -> %u) - %s.", stored, stored - 1, why);
}

// Whether the layout asked for has happened (on the UI thread, at each check).
void check_relayout() {
  if (!g_relayout_pending) return;
  const uint32_t count = __atomic_load_n(&uw_layout_count, __ATOMIC_RELAXED);
  if (count != g_relayout_count) {
    if (++g_state_lines <= kMaxStateLines)
      logf(false, "  The interface was laid out again after %llu ms: its width limit now %u%s.", static_cast<unsigned long long>(now_ms() - g_relayout_tick),
           __atomic_load_n(&uw_ui_used, __ATOMIC_RELAXED), __atomic_load_n(&uw_ui_used, __ATOMIC_RELAXED) == kGameInterface ? " (the game's 19:9)" : "");
    g_relayout_pending = false;
  } else if (!g_relayout_warned && now_ms() - g_relayout_tick > 10000) {
    g_relayout_warned = true;
    if (++g_state_lines <= kMaxStateLines)
      logf(true, "  The interface has not been laid out again within 10 s (the game's interface update has not run its window check yet); it "
           "is laid out with the right width at its next layout.");
  }
}

void update_state(bool in_game, const char* source) {
  if (g_bound.load() != 1) return;
  const int before = g_in_game.exchange(in_game ? 1 : 0);
  const uint32_t lift = lifted(in_game) ? 1u : 0u;
  // 0.3.0: the bars step records the window size only while lifted; an older record may be from before a window
  // change at the menus. Forgotten when the picture is lifted, so the draw distance waits for the first lifted frame.
  if (lift && !__atomic_load_n(&uw_lift, __ATOMIC_ACQUIRE)) __atomic_store_n(&uw_seen_bars, 0ull, __ATOMIC_RELAXED);
  const uint32_t was = __atomic_exchange_n(&uw_lift, lift, __ATOMIC_ACQ_REL);
  if (before == (in_game ? 1 : 0) && was == lift) return;
  if (++g_state_lines <= kMaxStateLines)
    logf(false, "%s (%s): %s.", in_game ? "In a game" : "At the menus (no game)", source,
         lift ? "the picture is lifted - no black bars, the mouse to the window's edges, the interface at its setting"
              : "as the game has it - black bars at 19:9, the mouse and the interface in the middle 19:9 (title_screen = \"game\"; the "
                "vignette stays as painted at start)");
  if (uw_ui_on && limit_when(was != 0) != limit_when(lift != 0))
    request_relayout(in_game ? "a game started" : "the game ended");
}

bool is_in_game_now() { return g_is_in_game ? g_is_in_game() : g_event_in_game.load() != 0; }

void __cdecl ui_poll(const D2RL::PluginContext*, void*) noexcept {
  g_poll_pending = 0;
  update_state(is_in_game_now(), g_is_in_game ? "the loader's IsInGame" : "the loader's game events");
  if (g_bound.load() == 1) aggro_update(g_in_game.load() == 1);
  check_relayout();
}

[[maybe_unused]] void __cdecl on_game_joined(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
  g_event_in_game = 1;
  update_state(g_is_in_game ? g_is_in_game() : true, g_is_in_game ? "GameJoined; the loader's IsInGame" : "GameJoined");
}

[[maybe_unused]] void __cdecl on_game_left(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
  g_event_in_game = 0;
  update_state(g_is_in_game ? g_is_in_game() : false, g_is_in_game ? "GameLeft; the loader's IsInGame" : "GameLeft");
}

// --- draw distance (0.3.0) -------------------------------------------------------------------------------------------
// The engine's room list: data, size, capacity (top bit: still in its inline room).
struct RoomList {
  void** data;
  uint64_t size;
  uint64_t capacity;
};
using FindFn = void (*)(void* layer, void* centre, RoomList* list);
constexpr uint64_t kFirstMax = 64;  // the game's own pass with more rooms than this: no far pass (it has 9 or so)
constexpr uint64_t kMaxRooms = 64;  // the far set: at most this many (the game's own rooms always kept)
constexpr size_t kRoomMap = 0x18;   // ROOM -> its map room (DRLG_ROOM), as FindRoomsVisibleToRoomSet reads it

// Why the far pass did not run (0 = it ran).
enum FarWhy : uint32_t { kFarOn = 0, kFarOff, kFarMenus, kFarNoInterface, kFarLegacy, kFarNoWindow, kFarNarrow };

const char* far_why_text(uint32_t why) {
  switch (why) {
    case kFarOn: return "on";
    case kFarOff: return "off (switched off or unloaded)";
    case kFarMenus: return "off for now - the picture is not lifted (at the menus)";
    case kFarNoInterface: return "off for now - the game's interface is not there yet";
    case kFarLegacy: return "off for now - legacy graphics";
    case kFarNoWindow: return "off for now - the window size is not known yet";
    case kFarNarrow: return "off for now - the window is 19:9 or narrower";
  }
  return "?";
}

// Written on the engine's thread, read by the watcher (each value on its own).
struct FarStats {
  std::atomic<uint64_t> ticks{0};        // the engine's per-tick step ran
  std::atomic<uint64_t> runs{0};         // the far pass ran
  std::atomic<uint64_t> changes{0};      // the character's room changed
  std::atomic<uint64_t> capped{0};       // the far set was cut to kMaxRooms
  std::atomic<uint64_t> restored{0};     // the second pass did not keep the first pass's rooms: the game's own set used
  std::atomic<uint64_t> unusual{0};      // the game's own pass was not as expected: no far pass
  std::atomic<uint64_t> waited{0};       // added preset rooms held back a tick for their scene (summed over ticks)
  std::atomic<uint32_t> waiting{0};      // ... in the last tick
  std::atomic<uint32_t> why{kFarOff};
  std::atomic<uint32_t> first_n{0}, final_n{0}, max_n{0}, cut_from{0};
  std::atomic<uint32_t> thread{0};
};
FarStats g_far;
const void* g_far_centre = nullptr;  // the engine's thread only
bool g_far_hooked = false;

uint32_t far_gate() {
  if (!__atomic_load_n(&uw_far_on, __ATOMIC_ACQUIRE)) return kFarOff;
  if (!__atomic_load_n(&uw_lift, __ATOMIC_ACQUIRE)) return kFarMenus;
  const uint64_t slot = __atomic_load_n(&uw_mgr_slot, __ATOMIC_RELAXED);
  const uint8_t* mgr = slot ? *reinterpret_cast<const uint8_t* const volatile*>(slot) : nullptr;
  if (!mgr) return kFarNoInterface;
  if (!*reinterpret_cast<const volatile uint8_t*>(mgr + 0xB9)) return kFarLegacy;
  const uint64_t seen = __atomic_load_n(&uw_seen_bars, __ATOMIC_RELAXED);
  const uint32_t w = static_cast<uint32_t>(seen), h = static_cast<uint32_t>(seen >> 32);
  if (!w || !h) return kFarNoWindow;
  if (!(static_cast<float>(w) > static_cast<float>(h) * float_of(k19_9))) return kFarNarrow;
  return kFarOn;
}

bool in_list(void* const* list, uint64_t n, const void* room) {
  for (uint64_t i = 0; i < n; ++i)
    if (list[i] == room) return true;
  return false;
}

// Whether an added room can be made without the game waiting for its scene: a room that is not a preset has none to
// wait for; a preset room once the game's PrefetchRoomSet has asked for its scene (it does so, without waiting, for
// every preset room of its list - which holds every room of this list - one tick later). ActivateTranslatedRoom looks
// in the same place before it asks (and waits) itself.
bool scene_ready(const void* layer, const void* room) {
  const uint8_t* drlg = read<const uint8_t*>(room, kRoomMap);
  if (!drlg) return false;
  if (read<int32_t>(drlg, kDrlgType) != kDrlgPreset) return true;
  const uint64_t id = read<uint64_t>(drlg, kDrlgId);
  const uint8_t* scenes = read<const uint8_t*>(layer, kLayerScenes);
  const uint64_t n = read<uint64_t>(layer, kLayerScenes + 8);
  if (!scenes || n > 100000) return false;
  for (uint64_t i = 0; i < n; ++i)
    if (read<uint64_t>(scenes, i * kSceneEntry) == id) return true;
  return false;
}

// In place of the engine's call: the game's own pass, then - while the picture is lifted - a second one on the list it
// made. The first pass's rooms stay first and in the game's order; the added ring follows in the game's order.
void far_find(void* layer, void* centre, RoomList* list) {
  const auto find = reinterpret_cast<FindFn>(static_cast<uintptr_t>(uw_find_target));
  find(layer, centre, list);
  __atomic_store_n(&uw_far_live, 0u, __ATOMIC_RELAXED);
  g_far.ticks.fetch_add(1, std::memory_order_relaxed);
  if (centre != g_far_centre) {
    g_far_centre = centre;
    g_far.changes.fetch_add(1, std::memory_order_relaxed);
  }
  const uint32_t why = far_gate();
  g_far.why.store(why, std::memory_order_relaxed);
  const uint64_t n1 = list->size;
  g_far.first_n.store(static_cast<uint32_t>(n1), std::memory_order_relaxed);
  if (why != kFarOn) {
    g_far.final_n.store(static_cast<uint32_t>(n1), std::memory_order_relaxed);
    return;
  }
  if (n1 == 0 || n1 > kFirstMax || !list->data || list->data[0] != centre) {
    g_far.unusual.fetch_add(1, std::memory_order_relaxed);
    g_far.final_n.store(static_cast<uint32_t>(n1), std::memory_order_relaxed);
    return;
  }
  void* first[kFirstMax];
  std::memcpy(first, list->data, n1 * sizeof(void*));
  find(layer, centre, list);
  const uint64_t n2 = list->size;
  void** data = list->data;
  uint64_t kept = 0;
  bool ok = data && n2 >= n1 && data[0] == centre;
  if (ok)
    for (uint64_t i = 0; i < n2; ++i)
      if (in_list(first, n1, data[i])) ++kept;
  if (!ok || kept != n1) {
    // Not what the game's routine does: this tick keeps the game's own one-step set (the list held n1 rooms before, and
    // a list's room never shrinks).
    if (data && (list->capacity & 0x7FFFFFFFFFFFFFFFull) >= n1) {
      std::memcpy(data, first, n1 * sizeof(void*));
      list->size = n1;
    }
    g_far.restored.fetch_add(1, std::memory_order_relaxed);
    g_far.final_n.store(static_cast<uint32_t>(n1), std::memory_order_relaxed);
    return;
  }
  void* out[kMaxRooms];
  uint64_t k = 0, waiting = 0, cut = 0;
  for (uint64_t i = 0; i < n1 && k < kMaxRooms; ++i) out[k++] = first[i];
  for (uint64_t i = 0; i < n2; ++i) {
    if (in_list(first, n1, data[i])) continue;
    if (!scene_ready(layer, data[i])) {
      ++waiting;  // added a tick later, once the game has asked for its scene
      continue;
    }
    if (k < kMaxRooms) out[k++] = data[i];
    else ++cut;
  }
  std::memcpy(data, out, k * sizeof(void*));
  list->size = k;
  g_far.waiting.store(static_cast<uint32_t>(waiting), std::memory_order_relaxed);
  if (waiting) g_far.waited.fetch_add(waiting, std::memory_order_relaxed);
  if (cut) {
    g_far.capped.fetch_add(1, std::memory_order_relaxed);
    g_far.cut_from.store(static_cast<uint32_t>(k + cut), std::memory_order_relaxed);
  }
  for (uint64_t i = 0; i < n1; ++i) uw_far_first_drlg[i] = read<uint64_t>(first[i], kRoomMap);
  __atomic_store_n(&uw_far_first_n, static_cast<uint32_t>(n1), __ATOMIC_RELAXED);
  __atomic_store_n(&uw_far_live, 1u, __ATOMIC_RELAXED);
  g_far.runs.fetch_add(1, std::memory_order_relaxed);
  g_far.final_n.store(static_cast<uint32_t>(k), std::memory_order_relaxed);
  if (k > g_far.max_n.load(std::memory_order_relaxed)) g_far.max_n.store(static_cast<uint32_t>(k), std::memory_order_relaxed);
  g_far.thread.store(current_thread(), std::memory_order_relaxed);
}

[[maybe_unused]] HANDLE g_watch = nullptr, g_stop = nullptr;

// What the watcher said about the draw distance (it looks twice a second; lines only while the engine's step runs).
struct FarWatch {
  uint64_t ticks = 0;
  uint32_t why = 0xFFFFFFFFu;
  bool have_state_line = false;
  uint64_t state_line = 0;
  bool said_run = false, said_cap = false, said_restored = false, said_unusual = false;
  bool have_line = false;
  uint64_t line = 0, changes = 0;
};
int g_far_lines = 0;
constexpr int kMaxFarLines = 150;

void far_watch(FarWatch& w) {
  const uint64_t now = now_ms();
  const uint64_t ticks = g_far.ticks.load(std::memory_order_relaxed);
  if (ticks == w.ticks) return;  // the engine's step has not run since the last look (not in a game)
  w.ticks = ticks;
  const uint32_t why = g_far.why.load(std::memory_order_relaxed);
  if (why != w.why && (!w.have_state_line || now - w.state_line >= 5000)) {
    w.why = why;
    w.have_state_line = true;
    w.state_line = now;
    if (++g_far_lines <= kMaxFarLines) {
      const uint64_t seen = __atomic_load_n(&uw_seen_bars, __ATOMIC_RELAXED);
      if (why == kFarOn)
        logf(false, "Draw further: on - in a game, HD graphics, window %u x %u (wider than 19:9): the picture's rooms reach two steps from "
             "the character's room where the game has built them (the game's own rooms first).", static_cast<uint32_t>(seen),
             static_cast<uint32_t>(seen >> 32));
      else
        logf(false, "Draw further: %s; the picture's rooms are the game's own (one step from the character's room).", far_why_text(why));
    }
  }
  const uint64_t runs = g_far.runs.load(std::memory_order_relaxed);
  const uint32_t first_n = g_far.first_n.load(std::memory_order_relaxed), final_n = g_far.final_n.load(std::memory_order_relaxed);
  if (runs && !w.said_run) {
    w.said_run = true;
    const uint32_t thread = g_far.thread.load(std::memory_order_relaxed), layout = __atomic_load_n(&uw_layout_thread, __ATOMIC_RELAXED);
    if (++g_far_lines <= kMaxFarLines)
      logf(false, "Draw further: the far pass ran for the first time - %u rooms from the game's own pass, %u with the far ring; on thread %u "
           "(%s).", first_n, final_n, thread, thread == layout ? "the thread the game lays its interface out on" : "not the interface's thread");
  }
  const uint64_t capped = g_far.capped.load(std::memory_order_relaxed);
  if (capped && !w.said_cap) {
    w.said_cap = true;
    if (++g_far_lines <= kMaxFarLines)
      logf(true, "Draw further: the far ring made %u rooms; only the first %llu were kept (the game's own rooms first). Counted from here on.",
           g_far.cut_from.load(std::memory_order_relaxed), static_cast<unsigned long long>(kMaxRooms));
  }
  if (g_far.restored.load(std::memory_order_relaxed) && !w.said_restored) {
    w.said_restored = true;
    if (++g_far_lines <= kMaxFarLines)
      logf(true, "Draw further: the game's second pass did not keep the rooms of its first pass; that tick kept the game's own rooms. Counted "
           "from here on.");
  }
  if (g_far.unusual.load(std::memory_order_relaxed) && !w.said_unusual) {
    w.said_unusual = true;
    if (++g_far_lines <= kMaxFarLines)
      logf(true, "Draw further: the game's own pass was not as expected (no rooms, more than %llu, or the character's room not first); no "
           "far pass for that tick. Counted from here on.", static_cast<unsigned long long>(kFirstMax));
  }
  const uint64_t changes = g_far.changes.load(std::memory_order_relaxed);
  if (runs && changes != w.changes && (!w.have_line || now - w.line >= 20000)) {
    w.have_line = true;
    w.line = now;
    if (++g_far_lines <= kMaxFarLines)
      logf(false, "Draw further: the picture's rooms now %u from the game's own pass, %u in all (the character's room changed %llu times since "
           "the last such line; largest set so far %u; preset rooms waiting a tick for their scene: %u now, %llu in all; far ring cut to "
           "%llu: %llu times; height re-checks of added rooms left out: %llu; game's own rooms kept after an odd second pass: %llu; odd "
           "first passes: %llu).", first_n, final_n,
           static_cast<unsigned long long>(changes - w.changes), g_far.max_n.load(std::memory_order_relaxed),
           g_far.waiting.load(std::memory_order_relaxed), static_cast<unsigned long long>(g_far.waited.load(std::memory_order_relaxed)),
           static_cast<unsigned long long>(kMaxRooms),
           static_cast<unsigned long long>(capped), static_cast<unsigned long long>(__atomic_load_n(&uw_far_skipped, __ATOMIC_RELAXED)),
           static_cast<unsigned long long>(g_far.restored.load(std::memory_order_relaxed)),
           static_cast<unsigned long long>(g_far.unusual.load(std::memory_order_relaxed)));
    w.changes = changes;
  }
}

// --- aggro stretch (0.4.0) -------------------------------------------------------------------------------------------
using DistanceFn = int32_t (*)(void* unit, int32_t x, int32_t y);
DistanceFn g_distance = nullptr;  // the game's distance routine (+0x5968A0)
bool g_aggro_hooked = false;

// The game's measure of a difference in map squares: (2 max + min) / 2 of |dx|, |dy| - as +0x5968A0, but wide enough not
// to overflow (at most 0x7FFFFFFF).
int32_t game_measure(int64_t dx, int64_t dy) {
  const int64_t a = dx < 0 ? -dx : dx, b = dy < 0 ? -dy : dy;
  const int64_t r = (a > b ? 2 * a + b : 2 * b + a) / 2;
  return r > 0x7FFFFFFF ? 0x7FFFFFFF : static_cast<int32_t>(r);
}

// The stretched measure: u = dx - dy (across the screen) times k, v = dx + dy (up and down) kept; back to
// dx' = (u' + v)/2, dy' = (v - u')/2; (2 max + min) / 2 rounded down as the game rounds. k >= 1: the game's measure.
int32_t stretched_measure(int64_t dx, int64_t dy, double k) {
  if (!(k < 1.0)) return game_measure(dx, dy);
  if (!(k > 0.0)) k = 0.0;
  const double u = (static_cast<double>(dx) - static_cast<double>(dy)) * k, v = static_cast<double>(dx) + static_cast<double>(dy);
  const double a = std::fabs((u + v) / 2), b = std::fabs((v - u) / 2);
  const double r = std::floor((a > b ? 2 * a + b : 2 * b + a) / 2);
  return r >= 2147483647.0 ? 0x7FFFFFFF : static_cast<int32_t>(r);
}

// A unit's map position as the game's distance routine reads it: types 2, 4, 5 the 32-bit [[unit+0x38]+0x10] / +0x14,
// the others the 16-bit [[unit+0x38]+2] / +6 (+0x341A20 / +0x341A30), 0 without a path.
bool unit_position(const void* unit, int32_t* x, int32_t* y) {
  if (!unit) return false;
  const uint32_t type = read<uint32_t>(unit, 0);
  const uint8_t* path = read<const uint8_t*>(unit, 0x38);
  if (type == 2 || type == 4 || type == 5) {
    if (!path) return false;
    *x = read<int32_t>(path, 0x10);
    *y = read<int32_t>(path, 0x14);
    return true;
  }
  *x = path ? read<uint16_t>(path, 2) : 0;
  *y = path ? read<uint16_t>(path, 6) : 0;
  return true;
}

// Counters only (the picker runs on the game's server thread).
struct AggroStats {
  std::atomic<uint64_t> picks{0};    // picks ending with a target while the stretch was on
  std::atomic<uint64_t> beyond{0};   // ... whose true distance was 35 or more
  std::atomic<int32_t> largest{0};   // the largest true distance so far
};
AggroStats g_aggro;

// In place of the picker's distance calls: the game's own routine while the stretch is off.
int32_t aggro_distance(void* unit, int32_t x, int32_t y) {
  const uint32_t bits = __atomic_load_n(&uw_aggro_k, __ATOMIC_ACQUIRE);
  if (bits) {
    float k;
    std::memcpy(&k, &bits, 4);
    int32_t ux, uy;
    if (k > 0.0f && k < 1.0f && unit_position(unit, &ux, &uy)) return stretched_measure(static_cast<int64_t>(ux) - x, static_cast<int64_t>(uy) - y, k);
  }
  return g_distance(unit, x, y);
}

// At the picker's exit with a target, while the stretch is on: the true distance (the game's own routine from the
// monster's position), counted.
int32_t aggro_true(void* target, void* monster, int32_t found) {
  int32_t mx, my;
  if (!target || !unit_position(monster, &mx, &my)) return found;
  const int32_t d = g_distance(target, mx, my);
  g_aggro.picks.fetch_add(1, std::memory_order_relaxed);
  if (d >= 35) g_aggro.beyond.fetch_add(1, std::memory_order_relaxed);
  int32_t seen = g_aggro.largest.load(std::memory_order_relaxed);
  while (d > seen && !g_aggro.largest.compare_exchange_weak(seen, d, std::memory_order_relaxed)) {
  }
  return d;
}

uint32_t float_bits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

// What the stretch should be now (on the loader's UI thread): k's bits, or 0 and why not.
uint32_t aggro_gate(bool in_game, const char** why, uint32_t* w_out, uint32_t* h_out, double* ratio_out) {
  *w_out = *h_out = 0;
  *ratio_out = 0;
  if (!g_aggro_hooked) return *why = "not hooked", 0u;
  if (g_settings.aggro == Aggro::Game) return *why = "aggro = \"game\"", 0u;
  if (!in_game) return *why = "not in a game", 0u;
  const uint64_t slot = __atomic_load_n(&uw_mgr_slot, __ATOMIC_RELAXED);
  const uint8_t* mgr = slot ? *reinterpret_cast<const uint8_t* const volatile*>(slot) : nullptr;
  if (!mgr) return *why = "the game's interface is not there yet", 0u;
  if (!*reinterpret_cast<const volatile uint8_t*>(mgr + 0xB9)) return *why = "legacy graphics", 0u;
  const uint64_t seen = __atomic_load_n(&uw_seen_bars, __ATOMIC_RELAXED);
  const uint32_t w = static_cast<uint32_t>(seen), h = static_cast<uint32_t>(seen >> 32);
  *w_out = w;
  *h_out = h;
  if (!w || !h) return *why = "the window size is not known yet", 0u;
  if (!(static_cast<double>(w) * 9.0 > static_cast<double>(h) * 16.0)) return *why = "the window is 16:9 or narrower", 0u;
  const double ratio = g_settings.aggro == Aggro::Ratio ? g_settings.aggro_ratio : static_cast<double>(w) / h;
  *ratio_out = ratio;
  const double k = aggro_k(ratio);
  if (!(k < 1.0)) return *why = "the shape set is 16:9 or narrower", 0u;
  *why = nullptr;
  return float_bits(static_cast<float>(k));
}

int g_aggro_lines = 0;
constexpr int kMaxAggroLines = 120;

// Turns the stretch on or off (UI thread) and says so when it changes.
void aggro_update(bool in_game) {
  const char* why = nullptr;
  uint32_t w = 0, h = 0;
  double ratio = 0;
  const uint32_t bits = aggro_gate(in_game, &why, &w, &h, &ratio);
  const uint32_t was = __atomic_exchange_n(&uw_aggro_k, bits, __ATOMIC_ACQ_REL);
  if (bits == was || !g_aggro_hooked || ++g_aggro_lines > kMaxAggroLines) return;
  if (bits)
    logf(false, "Aggro: stretch on - k = %.3f (%s %.3f = %.2f:9; window %u x %u): across the screen monsters notice you %.2f times as far as "
         "the game, up and down as the game.", static_cast<double>(float_of(bits)), g_settings.aggro == Aggro::Ratio ? "aggro set to" : "the window's shape",
         ratio, ratio * 9.0, w, h, 1.0 / static_cast<double>(float_of(bits)));
  else
    logf(false, "Aggro: stretch off - %s; the game's own distances.", why ? why : "?");
}

// The low-rate counter line (watcher thread, at most every 20 s while picks happen).
struct AggroWatch {
  uint64_t picks = 0, beyond = 0, line = 0;
  bool have_line = false;
};

void aggro_watch(AggroWatch& w) {
  const uint64_t now = now_ms();
  const uint64_t picks = g_aggro.picks.load(std::memory_order_relaxed), beyond = g_aggro.beyond.load(std::memory_order_relaxed);
  if (picks == w.picks || (w.have_line && now - w.line < 20000)) return;
  if (++g_aggro_lines <= kMaxAggroLines)
    logf(false, "Aggro: %llu picks ended with a target while the stretch was on since the last such line, %llu of them at a true distance of 35 "
         "or more (the game alone would not have woken those); the largest true distance so far %d.", static_cast<unsigned long long>(picks - w.picks),
         static_cast<unsigned long long>(beyond - w.beyond), g_aggro.largest.load(std::memory_order_relaxed));
  w.picks = picks;
  w.beyond = beyond;
  w.line = now;
  w.have_line = true;
}

[[maybe_unused]] DWORD WINAPI watch(void*) {
  uint64_t last_bars = 0, last_vignette = 0, last_mouse = 0, last_ui = 0;
  bool said_mouse = false;
  FarWatch far_watched;
  AggroWatch aggro_watched;
  for (int tick = 0;; ++tick) {
    if (WaitForSingleObject(g_stop, 100) == WAIT_OBJECT_0) break;
    // The state is checked on the loader's UI thread (one check queued at a time).
    if (g_threads && g_poll_pending.exchange(1) == 0 && g_threads->runOnUiThread(g_ctx, ui_poll, nullptr) != D2RL::Threads::Result::Success)
      g_poll_pending = 0;
    if (tick % 5) continue;
    const uint64_t bars = __atomic_load_n(&uw_seen_bars, __ATOMIC_RELAXED);
    const uint64_t vig = __atomic_load_n(&uw_seen_vignette, __ATOMIC_RELAXED);
    const uint64_t mouse = __atomic_load_n(&uw_calls_mouse, __ATOMIC_RELAXED);
    if (bars && bars != last_bars && ++g_lines <= kMaxLines) {
      char text[400];
      describe_window(static_cast<uint32_t>(bars), static_cast<uint32_t>(bars >> 32), text, sizeof(text));
      logf(false, "Window (as the black-bars step sees it): %s.", text);
    }
    last_bars = bars ? bars : last_bars;
    if (vig && vig != last_vignette && ++g_lines <= kMaxLines) {
      const float w = float_of(static_cast<uint32_t>(vig >> 32));
      const uint32_t h = static_cast<uint32_t>(vig);
      const float r = h ? w / static_cast<float>(h) : 0.0f;
      const float lim = uw_vig_limit;  // set once before the hooks went in; +infinity for "window"
      const float used = vignette_value(r, lim);
      char limit_text[160] = "";
      if (lim < std::numeric_limits<float>::infinity() && used < r)
        std::snprintf(limit_text, sizeof(limit_text), " (vignette = %.2f:9: black outside the middle %.1f%% of the width, %.1f%% each side)",
                      lim * 9.0f, 100.0f * used / r, 50.0f * (1.0f - used / r));
      logf(false, "Vignette (HD, its target %.0f x %u, ratio %.3f): the shader is given %.4f instead of the game's 2.1111%s%s.", w, h, r, used,
           used == float_of(k19_9) ? " (the same: 19:9 or narrower)" : "", limit_text);
    }
    last_vignette = vig ? vig : last_vignette;
    if (mouse != last_mouse && !said_mouse && ++g_lines <= kMaxLines) {
      said_mouse = true;
      logf(false, "The mouse clamp ran with the plugin's value (first time; the clamp is the window's width on a window wider than 19:9).");
    }
    last_mouse = mouse;
    const uint64_t ui = __atomic_load_n(&uw_seen_ui, __ATOMIC_RELAXED);
    if (ui && ui != last_ui && ++g_lines <= kMaxLines) {
      char text[400];
      describe_layout(static_cast<uint32_t>(ui), float_of(static_cast<uint32_t>(ui >> 32)), __atomic_load_n(&uw_ui_used, __ATOMIC_RELAXED), text, sizeof(text));
      logf(false, "Interface layout (HD): %s.", text);
    }
    last_ui = ui ? ui : last_ui;
    if (g_far_hooked) far_watch(far_watched);
    if (g_aggro_hooked) aggro_watch(aggro_watched);
  }
  return 0;
}

// --- binding ---------------------------------------------------------------------------------------------------------
struct Hook {
  const uint8_t* site;
  size_t length;
  void (*detour)();
  uint64_t* back;
  const char* what;
};
bool put_hooks(uintptr_t base, const Hook* hooks, int count, const char** how);
bool log_bound(uintptr_t base, bool draw_far, bool far_in);

[[maybe_unused]] bool bind(uintptr_t base) {
  const char* missing = nullptr;
  if (!locate(base, &missing)) {
    logf(true, "Not found the way expected in this game build: %s. Nothing of the game was changed: the picture is 19:9 as the game has "
         "it.", missing);
    g_bound = -1;
    return false;
  }
  const auto rva = [&](const void* p) { return static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p) - base); };
  uw_mgr_slot = reinterpret_cast<uintptr_t>(g_game.manager_slot);
  Hook hooks[4] = {
      {g_game.bars_site, kBarsLength, uw_bars_detour, &uw_back_bars, "the black bars' 19/9"},
      {g_game.mouse_site, kMouseLength, uw_mouse_detour, &uw_back_mouse, "the mouse clamp's 19/9"},
  };
  int count = 2;
  if (g_settings.vignette_window) hooks[count++] = {g_game.vignette_site, kVignetteLength, uw_vignette_detour, &uw_back_vignette, "the vignette's 19/9"};
  if (g_settings.interface != Interface::Game) hooks[count++] = {g_game.layout_site, kLayoutLength, uw_ui_detour, &uw_back_ui, "the interface's width 4560"};
  // The draw distance's two hooks go in a transaction of their own, after the others: if the loader does not put them
  // in, drawing further stays off and the rest works as 0.2.1 did.
  const bool draw_far = g_settings.draw_far && g_game.find_site && g_game.reheight_site;
  Hook far_hooks[2] = {
      {g_game.find_site, kFindLength, uw_find_detour, &uw_back_find, "the engine's room-set call (draw_distance)"},
      {g_game.reheight_site, kReheightLength, uw_reheight_detour, &uw_back_reheight, "the engine's height re-check call (draw_distance)"},
  };
  if (draw_far) {
    uw_find_target = reinterpret_cast<uintptr_t>(g_game.find);
    uw_reheight_target = reinterpret_cast<uintptr_t>(g_game.reheight);
    for (const Hook& h : far_hooks) *h.back = reinterpret_cast<uintptr_t>(h.site + h.length);
  }
  for (int i = 0; i < count; ++i) *hooks[i].back = reinterpret_cast<uintptr_t>(hooks[i].site + hooks[i].length);
  uw_ui_limit = interface_limit(g_settings);
  uw_ui_on = g_settings.interface != Interface::Game ? 1u : 0u;
  uw_vig_limit = vignette_limit(g_settings);
  const char* how = "";
  if (!put_hooks(base, hooks, count, &how)) {
    logf(true, "Nothing of the game's picture was changed: the picture is 19:9 as the game has it.");
    g_bound = -1;
    return false;
  }
  bool far_in = false;
  if (draw_far) {
    const char* far_how = "";
    far_in = put_hooks(base, far_hooks, 2, &far_how);
    if (!far_in) std::snprintf(g_far_refusal, sizeof(g_far_refusal), "the loader did not put its two hooks in (the lines above say why)");
  }
  // 0.4.0: the aggro stretch's five hooks (the four distance calls and the picker's exit), all or none, in a transaction
  // of their own after the others: if the loader does not put them in, the stretch stays off and the rest works.
  const bool aggro = g_settings.aggro != Aggro::Game && g_game.pick_calls;
  bool aggro_in = false;
  if (aggro) {
    void (*const detours[4])() = {uw_aggro_detour0, uw_aggro_detour1, uw_aggro_detour2, uw_aggro_detour3};
    Hook aggro_hooks[5];
    for (int i = 0; i < 4; ++i) {
      aggro_hooks[i] = Hook{g_game.pick_site[i], kAggroCallLength, detours[i], &uw_back_aggro[i], "the target picker's distance call (aggro)"};
      uw_back_aggro[i] = reinterpret_cast<uintptr_t>(g_game.pick_site[i] + kAggroCallLength);
    }
    aggro_hooks[4] = Hook{g_game.pick_exit, kPickExitLength, uw_pick_detour, &uw_back_pick, "the target picker's exit (aggro)"};
    uw_back_pick = reinterpret_cast<uintptr_t>(g_game.pick_exit + kPickExitLength);
    g_distance = reinterpret_cast<DistanceFn>(reinterpret_cast<uintptr_t>(g_game.distance));
    const char* aggro_how = "";
    aggro_in = put_hooks(base, aggro_hooks, 5, &aggro_how);
    if (!aggro_in) std::snprintf(g_aggro_refusal, sizeof(g_aggro_refusal), "the loader did not put its five hooks in (the lines above say why)");
  }
  g_aggro_hooked = aggro_in;
  g_hooked = true;
  g_bound = 1;
  g_far_hooked = far_in;
  __atomic_store_n(&uw_lift, lifted(false) ? 1u : 0u, __ATOMIC_RELEASE);
  __atomic_store_n(&uw_vig_on, g_settings.vignette_window ? 1u : 0u, __ATOMIC_RELEASE);
  __atomic_store_n(&uw_far_on, far_in ? 1u : 0u, __ATOMIC_RELEASE);
  logf(false,
       "Ready: hooked %s - the black bars' H*19/9 at +0x%llX (\"Letterboxing\" step +0x%llX) and the mouse clamp's H*19/9 at +0x%llX (routine "
       "+0x%llX) now use max(H*19/9, W). The game's 19/9 at +0x%llX (0x%08X = %.7f) is left as it is. Window size routine +0x%llX, HD test "
       "+0x%llX (interface manager pointer +0x%llX, byte +0xB9). Window sizes are logged as the game uses them.",
       how, rva(g_game.bars_site), rva(g_game.bars), rva(g_game.mouse_site), rva(g_game.mouse), rva(g_game.ratio), u32_at(g_game.ratio),
       static_cast<double>(float_of(u32_at(g_game.ratio))), rva(g_game.window_size), rva(g_game.hd_test), rva(g_game.manager_slot));
  return log_bound(base, draw_far, far_in);
}

// Puts the hooks in: in one loader transaction (all or nothing) when the loader offers it; else one by one - and then
// only when every one went in does it count (the replacements give the game's own values until the plugin says so).
bool put_hooks(uintptr_t base, const Hook* hooks, int count, const char** how) {
  const auto rva = [&](const void* p) { return static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p) - base); };
  const D2RL::MutationService* mutations = nullptr;
  bool done = false;
  if (g_ctx->QueryService(&mutations) == D2RL::ServiceQueryResult::Success &&
      D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRequiredSize) && mutations->beginTransaction && mutations->stageInlineHook &&
      mutations->commit && mutations->cancelTransaction) {
    D2RL::Mutations::TransactionHandle transaction = 0;
    if (mutations->beginTransaction(g_ctx, &transaction) == D2RL::Mutations::Result::Success) {
      bool staged = true;
      for (int i = 0; i < count && staged; ++i) {
        uint8_t expected[16];
        std::memcpy(expected, hooks[i].site, hooks[i].length);
        D2RL::Mutations::InlineHookRequest request{};
        request.structSize = D2RL::Mutations::InlineHookRequestSize;
        request.rva = rva(hooks[i].site);
        request.expected = expected;
        request.expectedSize = static_cast<uint32_t>(hooks[i].length);
        request.target = reinterpret_cast<void*>(hooks[i].detour);
        D2RL::Mutations::OperationHandle operation = 0;
        const auto r = mutations->stageInlineHook(g_ctx, transaction, &request, &operation);
        if (r != D2RL::Mutations::Result::Success) {
          logf(true, "The loader refused to stage the hook on %s (+0x%llX): result %u.", hooks[i].what, rva(hooks[i].site), static_cast<unsigned>(r));
          staged = false;
        }
      }
      if (staged) {
        D2RL::Mutations::CommitResult result{};
        result.structSize = D2RL::Mutations::CommitResultSize;
        const auto r = mutations->commit(g_ctx, transaction, &result);
        if (r == D2RL::Mutations::Result::Success && result.result == D2RL::Mutations::Result::Success) {
          done = true;
          *how = "in one loader transaction";
        } else {
          logf(true, "The loader did not put the hooks in (commit result %u, reason %u, original state restored: %s).", static_cast<unsigned>(result.result),
               static_cast<unsigned>(result.failureReason), D2RL::Mutations::HasFlag(result.flags, D2RL::Mutations::CommitFlags::OriginalStateRestored) ? "yes" : "no");
          mutations->cancelTransaction(g_ctx, transaction);
        }
      } else {
        mutations->cancelTransaction(g_ctx, transaction);
      }
    }
  } else {
    int in = 0;
    for (int i = 0; i < count; ++i) {
      uint8_t expected[16];
      std::memcpy(expected, hooks[i].site, hooks[i].length);
      void* original = nullptr;
      if (g_ctx->InstallInlineHook(rva(hooks[i].site), expected, static_cast<uint32_t>(hooks[i].length), reinterpret_cast<void*>(hooks[i].detour), &original)) ++in;
      else logf(true, "The loader did not put the hook on %s (+0x%llX).", hooks[i].what, rva(hooks[i].site));
    }
    done = in == count;
    *how = "one by one (the loader's transaction service is not available)";
  }
  return done;
}

// What was found and changed, after the hooks are in (draw_far: the draw distance was to be hooked; far_in: it is).
bool log_bound(uintptr_t base, bool draw_far, bool far_in) {
  const auto rva = [&](const void* p) { return static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p) - base); };
  if (g_settings.vignette_window && g_settings.vignette_ratio > 0.0)
    logf(false, "Vignette: its 19/9 at +0x%llX (draw step +0x%llX; the surface \"Create Vignette Surface\" makes, +0x%llX) now is max(19/9, "
         "min(%.4f = %.2f:9, its target's W/H)) while the HD interface is active, else 19/9: the vignette's edges at that width, black beyond "
         "them, a soft fade over 1/36 of the width inside them. The game paints it when it makes that surface (at start and when the window "
         "changes size).", rva(g_game.vignette_site), rva(g_game.vignette), rva(g_game.vignette_made), g_settings.vignette_ratio,
         g_settings.vignette_ratio * 9.0);
  else if (g_settings.vignette_window)
    logf(false, "Vignette: its 19/9 at +0x%llX (draw step +0x%llX; the surface \"Create Vignette Surface\" makes, +0x%llX) now is max(19/9, "
         "its target's W/H) while the HD interface is active, else 19/9 - in a game and at the menus alike: the game paints the vignette only "
         "when it makes that surface (at start and when the window changes size), so it cannot follow a game starting or ending.",
         rva(g_game.vignette_site), rva(g_game.vignette), rva(g_game.vignette_made));
  else
    logf(false, "Vignette: vignette = \"game\" - not hooked; it stays at the game's 19:9 (+0x%llX unchanged).", rva(g_game.vignette_site));
  if (g_settings.interface == Interface::Game)
    logf(false, "Interface: interface = \"game\" - not hooked; it stays in the game's middle 19:9 (4560 at +0x%llX unchanged; layout routine "
         "+0x%llX).", rva(g_game.layout_site), rva(g_game.layout));
  else if (g_settings.interface == Interface::Window)
    logf(false, "Interface: the 4560 at +0x%llX (layout routine +0x%llX, HD branch; width setter +0x%llX) now is no limit: the interface spans the "
         "whole window, as wide as the game's own min() allows. Legacy graphics and windows 19:9 or narrower: as the game has it.",
         rva(g_game.layout_site), rva(g_game.layout), rva(g_game.width_setter));
  else
    logf(false, "Interface: the 4560 at +0x%llX (layout routine +0x%llX, HD branch; width setter +0x%llX) now is %u (%.3f:1 = %.2f:9; never wider "
         "than the window - the game's own min()). Legacy graphics and windows 19:9 or narrower: as the game has it.", rva(g_game.layout_site),
         rva(g_game.layout), rva(g_game.width_setter), uw_ui_limit, g_settings.ratio, g_settings.ratio * 9.0);
  if (g_settings.draw_far && g_far_refusal[0])
    logf(true, "Draw distance: %s: %s. Drawing further stays off (nothing of it was changed; the lines above say what differs); everything "
         "else works as in 0.2.1. draw_distance = \"game\" leaves it out altogether.",
         draw_far ? "not put in" : "not found the way expected in this game build", g_far_refusal);
  else if (draw_far && far_in)
    logf(false, "Draw distance: draw_distance = \"far\" - the engine's call of FindRoomsVisibleToRoomSet (+0x%llX) at +0x%llX, in its per-tick "
         "step (+0x%llX; the game calls it again on the same list at +0x%llX and +0x%llX), is made by the plugin, and a second time on the "
         "list the first call made while the picture is lifted (in a game, HD graphics, window wider than 19:9): the picture's rooms then "
         "reach two steps from the character's room where the game has built them, the game's own rooms first, at most %llu; a preset "
         "room of the added ring once the game has asked for its scene (PrefetchRoomSet +0x%llX; ActivateTranslatedRoom +0x%llX). "
         "ProcessVisibleRoomSet (+0x%llX) gets that list; its height re-check (+0x%llX, called at +0x%llX) is left out for the added rooms only. "
         "Neighbour visitor +0x%llX, walk +0x%llX.", rva(g_game.find), rva(g_game.find_site), rva(g_game.tick),
         rva(g_game.tick + kTickPrefetchCall), rva(g_game.tick + kTickLastCall), static_cast<unsigned long long>(kMaxRooms), rva(g_game.prefetch),
         rva(g_game.activate), rva(g_game.process), rva(g_game.reheight), rva(g_game.reheight_site), rva(g_game.visit), rva(g_game.walk));
  else
    logf(false, "Draw distance: draw_distance = \"game\" - not hooked; the picture's rooms are the game's own (one step from the character's "
         "room).");
  if (g_settings.aggro == Aggro::Game)
    logf(false, "Aggro: aggro = \"game\" - not hooked; monsters notice you as the game has it.");
  else if (!g_aggro_hooked)
    logf(true, "Aggro: %s: %s. The aggro stretch stays off (nothing of it was changed; the lines above say what differs); everything else "
         "works as in 0.3.1. aggro = \"game\" leaves it out altogether.", g_game.pick_calls ? "not put in" : "not found the way expected in this game build",
         g_aggro_refusal[0] ? g_aggro_refusal : "-");
  else
    logf(false, "Aggro: aggro = %s - the target picker's four distance calls (+0x%llX, +0x%llX, +0x%llX, +0x%llX, to the distance routine "
         "+0x%llX) go to the plugin, and its exit with a target (+0x%llX) puts the true distance back for the monster's AI. The stretch is on in a "
         "game with HD graphics on a window wider than 16:9: across the screen (map x - y) distances count k = (16/9) / %s times, up and down "
         "unchanged; otherwise the game's own routine answers.", g_settings.aggro == Aggro::Wide ? "\"wide\"" : "a shape", rva(g_game.pick_site[0]),
         rva(g_game.pick_site[1]), rva(g_game.pick_site[2]), rva(g_game.pick_site[3]), rva(g_game.distance), rva(g_game.pick_exit),
         g_settings.aggro == Aggro::Wide ? "the window's shape" : "the shape set");
  logf(false, "Menus before a game: title_screen = \"%s\" - %s. In a game or not is decided by %s, on the loader's UI thread; a change has the "
       "game lay out its interface again through its own window check (+0x%llX).", g_settings.title_wide ? "wide" : "game",
       g_settings.title_wide ? "lifted there too" : "exactly as the game has them until a game starts",
       g_is_in_game ? "the loader's IsInGame (checked ten times a second and at its GameJoined/GameLeft events)" : "the loader's GameJoined/GameLeft events",
       rva(g_game.resize));
  return true;
}

}  // namespace

// Called by uw_find_detour in place of the engine's call (Windows x64 calling convention: rcx, rdx, r8 as the game set
// them for its own call).
extern "C" __attribute__((used)) void uw_far_find(void* layer, void* centre, void* list) { far_find(layer, centre, static_cast<RoomList*>(list)); }
// 0.4.0: called by uw_aggro_detour0..3 (the game's arguments for +0x5968A0) and uw_pick_detour.
extern "C" __attribute__((used)) int32_t uw_aggro_distance(void* unit, int32_t x, int32_t y) { return aggro_distance(unit, x, y); }
extern "C" __attribute__((used)) int32_t uw_aggro_true(void* target, void* monster, int32_t found) { return aggro_true(target, monster, found); }

#ifndef ULTRAWIDE_TEST
D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* { return &kInfo; }

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
  if (!context) return false;
  g_ctx = context;
  load_settings();
  if (!g_settings.enabled) {
    g_bound = -2;
    logf(false, "Switched off in the settings (enabled = false): nothing of the game is changed; the picture is 19:9 as the game has it.");
    return true;
  }
  // In a game or not: the loader's IsInGame, its thread service and its game events.
  if (HMODULE core = GetModuleHandleW(L"D2RCore.dll")) g_is_in_game = reinterpret_cast<IsInGameFn>(GetProcAddress(core, "IsInGame"));
  if (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success || !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
      !g_threads->runOnUiThread)
    g_threads = nullptr;
  const D2RL::LifecycleService* lifecycle = nullptr;
  int events = 0;
  if (context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
      D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) && lifecycle->registerGameplayEventListener) {
    const struct {
      D2RL::Lifecycle::GameplayEventKind kind;
      D2RL::Lifecycle::GameplayEventCallback callback;
    } wanted[] = {{D2RL::Lifecycle::GameplayEventKind::GameJoined, on_game_joined}, {D2RL::Lifecycle::GameplayEventKind::GameLeft, on_game_left}};
    for (const auto& w : wanted) {
      D2RL::Lifecycle::GameplayEventListener listener{};
      listener.structSize = D2RL::Lifecycle::GameplayEventListenerSize;
      listener.kind = w.kind;
      listener.callback = w.callback;
      D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
      if (lifecycle->registerGameplayEventListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success) ++events;
    }
  }
  const bool can_tell = g_settings.title_wide || (events == 2 && (g_is_in_game || g_threads)) || (g_is_in_game && g_threads);
  if (!can_tell) {
    logf(true, "The loader offers no way here to tell a game from the menus (IsInGame %s, UI thread service %s, game events %d of 2): with "
         "title_screen = \"game\" nothing is changed (the picture is 19:9 as the game has it). Set title_screen = \"wide\" to lift it everywhere.",
         g_is_in_game ? "found" : "missing", g_threads ? "found" : "missing", events);
    g_bound = -1;
    return true;
  }
  // Bound here, before the game starts drawing (plugins load before the game's own start-up), so the hooks go in while
  // none of the game's drawing code runs.
  if (bind(context->exeBase)) {
    logf(false, "In a game or not: IsInGame %s, UI thread service %s, game events %d of 2.", g_is_in_game ? "found" : "missing",
         g_threads ? "found" : "missing", events);
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_stop) g_watch = CreateThread(nullptr, 0, watch, nullptr, 0, nullptr);
  }
  return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
  // From here on the replacement instructions give the game's own values; the loader takes the hooks out.
  __atomic_store_n(&uw_lift, 0u, __ATOMIC_RELEASE);
  __atomic_store_n(&uw_vig_on, 0u, __ATOMIC_RELEASE);
  __atomic_store_n(&uw_far_on, 0u, __ATOMIC_RELEASE);
  __atomic_store_n(&uw_aggro_k, 0u, __ATOMIC_RELEASE);
  g_aggro_hooked = false;
  g_hooked = false;
  if (g_stop) SetEvent(g_stop);
  if (g_watch) {
    WaitForSingleObject(g_watch, 3000);
    CloseHandle(g_watch);
    g_watch = nullptr;
  }
  if (g_stop) {
    CloseHandle(g_stop);
    g_stop = nullptr;
  }
  if (g_bound.load() == 1) g_bound = 2;
  g_ctx = nullptr;
}
#endif

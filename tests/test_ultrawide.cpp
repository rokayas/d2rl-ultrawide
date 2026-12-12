// Offline test of Ultrawide, without the game. Runs in a few seconds.
//
//   test_ultrawide <image.bin>
//
// image.bin: the game's image copied out of a D2RLoader process (an offset in the file is an offset in the image).
// The expected places were read from an image of build 3.4.95041 taken under D2RLoader 1.3.1-beta - the same game code
// as under 1.4.0-beta except where the loader redirects calls; none of the places the plugin checks are among those.
// Without an image copy, part 1 is skipped and the other parts run on their own.
//
// Part 1, the search: everything is found at the places read by hand, and a copy damaged in any one place the plugin
//         relies on is refused (with a reason) - the plugin then changes nothing.
// Part 2, the four replacement instructions themselves (the plugin's real code), run with the registers the game's
//         code has at those places: the values for wide windows, the game's own values bit for bit for windows 19:9 or
//         narrower and while the plugin is passive (at the menus), the vignette only while the HD interface is
//         active, the interface width limit and what the game's own min() and centring then make of it for
//         5120x1440, 3440x1440, 2560x1440 and 1600x450, and every register the game still needs left as it was.
// Part 3, the settings file (interface widths and ratios, malformed values) and the default text.
// Part 4, in a game or at the menus: the state, and the new layout asked for through the game's window check - only
//         on the thread that lays the interface out, only when the width limit changes.
// Part 5, the draw distance (0.3.0): its two replacements (the plugin's real code, entered as the game enters them)
//         on a made-up map whose "game routine" does what FindRoomsVisibleToRoomSet was read to do: two steps out
//         while lifted, the game's own rooms first and in their order, duplicates refused, the level filter kept, at
//         most 64 rooms, the game's own set when not lifted / legacy / 19:9 or narrower / unexpected, the height
//         re-check left out only for added rooms without the game's flag; and its log lines.
// Part 6, the aggro stretch (0.4.0): its measure against an instruction-by-instruction copy of the game's distance
//         routine (k = 1: equal for every dx, dy in -200..200; k = 0.5: values, symmetry, never larger, no overflow),
//         unit positions as the game reads them, its replacements entered as the game's code enters them (registers,
//         stack alignment, the true distance at the picker's exit), when it is on, and its log lines.
//
// Build: build.ps1 (it builds build\test_ultrawide.exe); run: build\test_ultrawide.exe <image.bin>
#include "../src/ultrawide.cpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// Calls into the replacement instructions with the registers set as the game's code has them; each replacement ends
// in a jump to "where the game continues", here a `ret` back into the caller.
extern "C" {
float uw_test_bars(int32_t w, uint64_t packed, float h);  // eax = w, rbx = packed, xmm0 = h
float uw_test_mouse(int32_t w, float h);                   // ebx = w, xmm2 = h, xmm1 = w's bits
void uw_test_vignette(float* values, uint32_t h, float w); // rdx = values, eax = h, xmm1 = w, xmm0 = 0
uint32_t uw_test_ui(uint32_t virtual_width, void* manager); // esi = virtual width, rdi = manager; returns eax (the limit)
void uw_test_ret();
extern uint32_t uw_test_xmm1, uw_test_xmm3, uw_test_xmm0;
extern uint64_t uw_test_rcx, uw_test_rax, uw_test_rbx;
// 0.3.0: the two draw-distance replacements, entered as the game's code enters them (by a jump, rsp 16-aligned, 32
// bytes of call space above it) and left through their "where the game continues" back into these.
void uw_test_find(void* layer, void* centre, void* list);
void uw_test_reheight(void* layer, void* drlg, void* entry);
void uw_test_probe_find();      // stands for the game's routine: notes rsp mod 16 at entry, then test_fake_find
void uw_test_probe_reheight();  // the same for +0x6B0200: then test_fake_reheight
extern uint32_t uw_test_align;
void test_fake_find(void* layer, void* centre, void* list);
void test_fake_reheight(void* layer, void* drlg);
// 0.4.0: a picker call site (rcx = unit, edx = x, r8d = y; returns eax) and the picker's exit (rcx = target -> r12,
// rdx = monster -> r15, r8d = the distance found -> r14d, r9 = the caller's distance -> [rbp-0x68]; returns rax), entered
// as the game's code enters them; the probe stands for the game's distance routine (notes rsp mod 16 at entry).
int32_t uw_test_aggro_call(int which, void* unit, int32_t x, int32_t y);
void* uw_test_pick_exit(void* target, void* monster, int32_t found, int32_t* out);
int32_t uw_test_probe_distance(void* unit, int32_t x, int32_t y);
int32_t test_fake_distance(void* unit, int32_t x, int32_t y);
}

asm(R"(
    .intel_syntax noprefix
    .section .data
    .p2align 3
    .globl uw_test_rcx
uw_test_rcx: .quad 0
    .globl uw_test_rax
uw_test_rax: .quad 0
    .globl uw_test_rbx
uw_test_rbx: .quad 0
    .globl uw_test_xmm1
uw_test_xmm1: .long 0
    .globl uw_test_xmm3
uw_test_xmm3: .long 0
    .globl uw_test_xmm0
uw_test_xmm0: .long 0
sentinel1: .long 0x12345678
sentinel3: .long 0x0BADF00D

    .section .text
    .p2align 4
    .globl uw_test_ret
uw_test_ret:
    ret

    .globl uw_test_bars
uw_test_bars:
    push rbx
    mov eax, ecx
    mov rbx, rdx
    movaps xmm0, xmm2
    movss xmm1, dword ptr [rip + sentinel1]
    call uw_bars_detour
    movss dword ptr [rip + uw_test_xmm1], xmm1
    mov qword ptr [rip + uw_test_rbx], rbx
    mov dword ptr [rip + uw_test_rax], eax
    pop rbx
    ret

    .globl uw_test_mouse
uw_test_mouse:
    push rbx
    mov ebx, ecx
    movaps xmm2, xmm1
    movd xmm1, ebx
    movss xmm3, dword ptr [rip + sentinel3]
    call uw_mouse_detour
    movss dword ptr [rip + uw_test_xmm1], xmm1
    movss dword ptr [rip + uw_test_xmm3], xmm3
    mov qword ptr [rip + uw_test_rbx], rbx
    movaps xmm0, xmm2
    pop rbx
    ret

    .globl uw_test_vignette
uw_test_vignette:
    mov eax, edx
    mov rdx, rcx
    movaps xmm1, xmm2
    xorps xmm0, xmm0
    mov rcx, 0x1122334455667788
    call uw_vignette_detour
    mov qword ptr [rip + uw_test_rcx], rcx
    mov qword ptr [rip + uw_test_rax], rax
    movss dword ptr [rip + uw_test_xmm1], xmm1
    movss dword ptr [rip + uw_test_xmm0], xmm0
    ret

    .globl uw_test_ui
uw_test_ui:
    push rsi
    push rdi
    mov esi, ecx
    mov rdi, rdx
    mov rcx, 0x1122334455667788
    call uw_ui_detour
    mov qword ptr [rip + uw_test_rcx], rcx
    mov qword ptr [rip + uw_test_rbx], rsi
    pop rdi
    pop rsi
    ret

    .section .data
    .p2align 2
    .globl uw_test_align
uw_test_align: .long 99
    .section .text

    .p2align 4
    .globl uw_test_find
uw_test_find:
    push rbx
    sub rsp, 0x20
    lea rax, [rip + 1f]
    mov qword ptr [rip + uw_back_find], rax
    jmp uw_find_detour
1:
    add rsp, 0x20
    pop rbx
    ret

    .p2align 4
    .globl uw_test_reheight
uw_test_reheight:
    push rbx
    sub rsp, 0x20
    lea rax, [rip + 1f]
    mov qword ptr [rip + uw_back_reheight], rax
    jmp uw_reheight_detour
1:
    add rsp, 0x20
    pop rbx
    ret

    .p2align 4
    .globl uw_test_probe_find
uw_test_probe_find:
    mov rax, rsp
    and eax, 15
    mov dword ptr [rip + uw_test_align], eax
    jmp test_fake_find

    .p2align 4
    .globl uw_test_probe_reheight
uw_test_probe_reheight:
    mov rax, rsp
    and eax, 15
    mov dword ptr [rip + uw_test_align], eax
    jmp test_fake_reheight

    .p2align 4
    .globl uw_test_aggro_call
uw_test_aggro_call:
    push rbx
    sub rsp, 0x20
    mov eax, ecx
    mov rcx, rdx
    mov edx, r8d
    mov r8d, r9d
    lea r10, [rip + 2f]
    lea r11, [rip + uw_back_aggro]
    mov qword ptr [r11 + rax*8], r10
    lea r10, [rip + 1f]
    jmp qword ptr [r10 + rax*8]
    .p2align 3
1:
    .quad uw_aggro_detour0, uw_aggro_detour1, uw_aggro_detour2, uw_aggro_detour3
2:
    add rsp, 0x20
    pop rbx
    ret

    .p2align 4
    .globl uw_test_pick_exit
uw_test_pick_exit:
    push rbp
    push r12
    push r14
    push r15
    sub rsp, 0x88
    lea rbp, [rsp + 0x80]
    mov qword ptr [rbp - 0x68], r9
    mov r12, rcx
    mov r15, rdx
    mov r14d, r8d
    lea rax, [rip + 1f]
    mov qword ptr [rip + uw_back_pick], rax
    mov rax, 0x1122334455667788
    mov rcx, rax
    jmp uw_pick_detour
1:
    add rsp, 0x88
    pop r15
    pop r14
    pop r12
    pop rbp
    ret

    .p2align 4
    .globl uw_test_probe_distance
uw_test_probe_distance:
    mov rax, rsp
    and eax, 15
    mov dword ptr [rip + uw_test_align], eax
    jmp test_fake_distance

    .att_syntax prefix
    .text
)");

// --- a made-up map for the draw distance (part 5) --------------------------------------------------------------------
namespace fake {
struct Room {                   // laid out as the plugin reads a ROOM: its map room at +0x18
  Room** near_rooms = nullptr;  // +0x00 (the game's neighbour list; the plugin never reads it)
  uint64_t pad1 = 0, pad2 = 0;  // +0x08, +0x10
  void* drlg = nullptr;         // +0x18
  int x = 0, y = 0, level = 1;
  std::vector<Room*> neighbours;  // with itself, as the game's lists are
};
static_assert(offsetof(Room, drlg) == 0x18, "a ROOM's map room is at +0x18");
struct List {  // laid out as the engine's list: data, size, capacity (top bit: still inline)
  void** data;
  uint64_t size;
  uint64_t capacity;
  void* inline_room[64];
};
std::vector<std::vector<void*>> heap;  // grown lists' storage
// A map room as the plugin reads one: its type at +0x74 (2 = preset), its id at +0x1B8.
struct Drlg {
  alignas(8) uint8_t raw[0x1C0] = {};
};
std::vector<std::unique_ptr<Drlg>> drlgs;
uint64_t next_id = 1000;
void* new_drlg(int32_t type) {
  drlgs.push_back(std::make_unique<Drlg>());
  const uint64_t id = next_id++;
  std::memcpy(drlgs.back()->raw + 0x74, &type, 4);
  std::memcpy(drlgs.back()->raw + 0x1B8, &id, 8);
  return drlgs.back().get();
}
void set_type(void* drlg, int32_t type) { std::memcpy(static_cast<uint8_t*>(drlg) + 0x74, &type, 4); }
uint64_t id_of(void* drlg) {
  uint64_t id;
  std::memcpy(&id, static_cast<uint8_t*>(drlg) + 0x1B8, 8);
  return id;
}
// The engine layer as the plugin reads it: the prefetched scenes at +0x250 (entries of 0x18 bytes, id first), count +0x258.
alignas(16) uint8_t layer[0x300] = {};
std::vector<uint64_t> scenes;
void set_scenes(const std::vector<uint64_t>& ids) {
  scenes.assign(ids.size() * 3, 0);
  for (size_t i = 0; i < ids.size(); ++i) scenes[i * 3] = ids[i];
  const uint64_t* data = scenes.empty() ? nullptr : scenes.data();
  const uint64_t n = ids.size();
  std::memcpy(layer + 0x250, &data, 8);
  std::memcpy(layer + 0x258, &n, 8);
}
int calls = 0, reheight_calls = 0;
int mode = 0;  // 1: the second call of a pass loses a room of the first; 2: it puts another room first
void *reheight_layer = nullptr, *reheight_drlg = nullptr;
std::vector<std::pair<int, int>> visible_levels;  // (from, to): to is among from's Vis0-7
bool sees(int from, int to) {
  if (from == to) return true;
  for (const auto& p : visible_levels)
    if (p.first == from && p.second == to) return true;
  return false;
}
void init(List* l) {
  l->data = l->inline_room;
  l->size = 0;
  l->capacity = 0x8000000000000040ull;
}
void push(List* l, void* r) {
  const uint64_t cap = l->capacity & 0x7FFFFFFFFFFFFFFFull;
  if (l->size == cap) {
    heap.emplace_back(cap * 2);
    std::memcpy(heap.back().data(), l->data, l->size * sizeof(void*));
    l->data = heap.back().data();
    l->capacity = cap * 2;
  }
  l->data[l->size++] = r;
}
bool has(const List* l, const void* r) {
  for (uint64_t i = 0; i < l->size; ++i)
    if (l->data[i] == r) return true;
  return false;
}
// The game's FindRoomsVisibleToRoomSet as read: every room in the list on entry, each of its neighbours on a level the
// character's level sees and not in the list yet; then the character's room first, rooms in its row or column next.
void find(void* centre_p, List* l) {
  ++calls;
  const Room* centre = static_cast<const Room*>(centre_p);
  const uint64_t n = l->size;
  for (uint64_t i = 0; i < n; ++i)
    for (Room* nb : static_cast<Room*>(l->data[i])->neighbours)
      if (sees(centre->level, nb->level) && !has(l, nb)) push(l, nb);
  std::stable_partition(l->data, l->data + l->size, [&](void* r) { return r == centre_p; });
  std::stable_partition(l->data + 1, l->data + l->size, [&](void* r) {
    const Room* q = static_cast<const Room*>(r);
    return q->x == centre->x || q->y == centre->y;
  });
  if (mode && calls % 2 == 0 && l->size > 2) {
    if (mode == 1) {  // a room of the first pass lost
      std::memmove(l->data + 1, l->data + 2, (l->size - 2) * sizeof(void*));
      --l->size;
    } else {
      std::swap(l->data[0], l->data[l->size - 1]);
    }
  }
}
}  // namespace fake

extern "C" void test_fake_find(void*, void* centre, void* list) { fake::find(centre, static_cast<fake::List*>(list)); }
extern "C" void test_fake_reheight(void* layer, void* drlg) {
  ++fake::reheight_calls;
  fake::reheight_layer = layer;
  fake::reheight_drlg = drlg;
}

namespace {

int g_passed = 0, g_failed = 0;
std::vector<std::string> g_log;

void check(bool ok, const char* what) {
  if (ok) {
    ++g_passed;
  } else {
    ++g_failed;
    std::printf("  FAILED: %s\n", what);
  }
}

void sink(bool warn, const char* text) {
  g_log.push_back(std::string(warn ? "W " : "I ") + text);
  if (std::getenv("ULTRAWIDE_ECHO")) std::printf("    log: %s%s\n", warn ? "(warn) " : "", text);
}

bool logged(const char* part) {
  for (const auto& line : g_log)
    if (line.find(part) != std::string::npos) return true;
  return false;
}

uint32_t bits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

// --- part 1 ----------------------------------------------------------------------------------------------------------
uint8_t* g_image = nullptr;
size_t g_image_size = 0;

uintptr_t rva(const void* p) { return reinterpret_cast<uintptr_t>(p) - reinterpret_cast<uintptr_t>(g_image); }

void part1() {
  std::printf("part 1: the search on the image copy (%zu bytes)\n", g_image_size);
  const uintptr_t base = reinterpret_cast<uintptr_t>(g_image);
  const char* missing = nullptr;
  const bool found = locate(base, &missing);
  check(found, "everything is found on the image copy");
  if (!found) {
    std::printf("  not found: %s\n", missing ? missing : "?");
    return;
  }
  struct {
    const void* p;
    uintptr_t expected;
    const char* what;
  } places[] = {
      {g_game.bars, 0x844138, "the black bars step"},
      {g_game.bars_site, 0x8441B7, "the bars' mulss"},
      {g_game.mouse, 0x7F350, "the mouse routine"},
      {g_game.mouse_site, 0x7F43C, "the mouse's mulss"},
      {g_game.vignette, 0xE19D20, "the vignette's draw step"},
      {g_game.vignette_site, 0xE19DF8, "the vignette's 19/9"},
      {g_game.ratio, 0x1CBA908, "the game's 19/9"},
      {g_game.manager_slot, 0x3440170, "the interface manager pointer"},
      {g_game.hd_test, 0x846210, "the HD test"},
      {g_game.window_size, 0x6545D0, "the window size routine"},
      {g_game.vignette_made + 0x0A, 0xE1E197, "the vignette surface's creation (its name)"},
      {g_game.layout, 0x8A64F0, "the interface layout routine"},
      {g_game.layout_site, 0x8A6635, "the interface's 4560"},
      {g_game.width_setter, 0x857520, "the interface width setter"},
      {g_game.resize, 0x8A5FD9, "the manager's window check"},
      {g_game.tick, 0x6B3F24, "0.3.0: the engine's per-tick room step (the part read)"},
      {g_game.find_site, 0x6B3F92, "0.3.0: its call of FindRoomsVisibleToRoomSet"},
      {g_game.find, 0x6A8F60, "0.3.0: FindRoomsVisibleToRoomSet"},
      {g_game.visit, 0x69EF70, "0.3.0: its neighbour visitor"},
      {g_game.walk, 0x2EFFA0, "0.3.0: its neighbour walk"},
      {g_game.push, 0x1FB710, "0.3.0: the room list's push"},
      {g_game.process, 0x6AF860, "0.3.0: ProcessVisibleRoomSet"},
      {g_game.reheight_site, 0x6AFEB6, "0.3.0: its call of the height re-check"},
      {g_game.reheight, 0x6B0200, "0.3.0: the height re-check (+0x6B0200)"},
      {g_game.activate, 0x6A1930, "0.3.0: ActivateTranslatedRoom"},
      {g_game.prefetch, 0x6AE940, "0.3.0: PrefetchRoomSet"},
      {g_game.distance, 0x5968A0, "0.4.0: the distance routine"},
      {g_game.pick_site[0], 0x595B05, "0.4.0: the picker's distance call for players"},
      {g_game.pick_site[1], 0x595B76, "0.4.0: ... for their followers"},
      {g_game.pick_site[2], 0x595BCD, "0.4.0: ... for the next list"},
      {g_game.pick_site[3], 0x595C4F, "0.4.0: ... for the list after it"},
      {g_game.pick_exit, 0x595F49, "0.4.0: the picker's exit with a target"},
  };
  {
    bool calls = !g_aggro_refusal[0];
    for (const uint8_t* site : g_game.pick_site) calls = calls && site && site[0] == 0xE8 && target_of(site) == g_game.distance;
    static const uint8_t exit_bytes[] = {0x49, 0x8B, 0xC4, 0x48, 0x8B, 0x4D, 0x98, 0x44, 0x89, 0x31};
    check(calls && g_game.pick_exit && std::memcmp(g_game.pick_exit, exit_bytes, 10) == 0,
          "0.4.0: the four sites are call rel32 to the distance routine (5 bytes); the exit is mov rax,r12 / mov rcx,[rbp-0x68] / mov [rcx],r14d (10 bytes)");
  }
  check(g_game.find_site[0] == 0xE8 && target_of(g_game.find_site) == g_game.find, "0.3.0: the engine's call is call rel32 to FindRoomsVisibleToRoomSet (5 bytes)");
  check(g_game.reheight_site[0] == 0xE8 && target_of(g_game.reheight_site) == g_game.reheight, "0.3.0: the height re-check's call is call rel32 (5 bytes)");
  check(target_of(g_game.tick + kTickPrefetchCall) == g_game.find && target_of(g_game.tick + kTickLastCall) == g_game.find,
        "0.3.0: the game calls FindRoomsVisibleToRoomSet again on the same list at +0x6B40CD and +0x6B4118");
  static const uint8_t layout_bytes[] = {0xB8, 0xD0, 0x11, 0x00, 0x00};
  check(std::memcmp(g_game.layout_site, layout_bytes, 5) == 0, "the interface's instruction is mov eax, 4560 (5 bytes)");
  for (const auto& p : places) {
    char what[160];
    std::snprintf(what, sizeof(what), "%s at +0x%llX (found +0x%llX)", p.what, static_cast<unsigned long long>(p.expected),
                  static_cast<unsigned long long>(rva(p.p)));
    check(rva(p.p) == p.expected, what);
  }
  static const uint8_t bars_bytes[] = {0xF3, 0x0F, 0x59, 0x05};
  static const uint8_t mouse_bytes[] = {0xF3, 0x0F, 0x59, 0x15};
  static const uint8_t vignette_bytes[] = {0xC7, 0x42, 0x08, 0x72, 0x1C, 0x07, 0x40};
  check(std::memcmp(g_game.bars_site, bars_bytes, 4) == 0 && rip_of(g_game.bars_site, 4, 8) == g_game.ratio, "the bars' instruction is mulss xmm0, [19/9] (8 bytes)");
  check(std::memcmp(g_game.mouse_site, mouse_bytes, 4) == 0 && rip_of(g_game.mouse_site, 4, 8) == g_game.ratio, "the mouse's instruction is mulss xmm2, [19/9] (8 bytes)");
  check(std::memcmp(g_game.vignette_site, vignette_bytes, 7) == 0, "the vignette's instruction is mov dword [rdx+8], 19/9 (7 bytes)");

  struct Damage {
    uintptr_t at;
    const char* what;
  } damages[] = {
      {0x844138 + 0x10, "the bars step's HD byte offset 0xB9"},
      {0x844138 + 0x38, "the bars step's name (its lea)"},
      {0x1D70C58 + 3, "the name \"Letterboxing\""},
      {0x844138 + 0x7F, "the bars' mulss"},
      {0x844138 + 0x83, "the bars' 19/9 address"},
      {0x844138 + 0x93, "the bars' halving"},
      {0x844138 + 0x29, "the bars step's second manager pointer"},
      {0x844138 + 0x59, "the bars step's window size call"},
      {0x1CBA908, "the game's 19/9 itself"},
      {0x1CBA900, "the mouse clamp's 0.5"},
      {0x7F350 + 0x00, "the mouse routine's entry"},
      {0x7F350 + 0xEE, "the mouse's mulss register"},
      {0x7F350 + 0xF0, "the mouse's 19/9 address"},
      {0x7F350 + 0x19, "the mouse's first window size call"},
      {0x7F350 + 0xD8, "the mouse's second HD test call"},
      {0x846210 + 0x0F, "the HD test's byte offset"},
      {0x846210 + 0x03, "the HD test's manager pointer"},
      {0x846210 + 0x15, "the HD test's fall-back jump"},
      {0x650210 + 0x0D, "the blend test"},
      {0xE19D20 + 0xDB, "the vignette's 19/9 immediate"},
      {0xE19D20 + 0x24, "the vignette step's surface offset"},
      {0xE19D20 + 0xC9, "the vignette step's target width offset"},
      {0xE1E18D + 0x03, "the vignette surface's creation offset"},
      {0x1DF6F10 + 5, "the name \"Create Vignette Surface\""},
      {0x8A64F0 + 0x5A, "the layout's HD byte offset 0xB9"},
      {0x8A64F0 + 0x146, "the layout's 4560"},
      {0x8A64F0 + 0x14D, "the layout's min (cmp)"},
      {0x8A64F0 + 0x72, "the layout's height 2160"},
      {0x1D7A928 + 2, "the layout's 2160.0"},
      {0x8A64F0 + 0xA9, "the layout's 0.5 address"},
      {0x1CF1A40 + 3, "the layout's centring -0.5"},
      {0x8A64F0 + 0x131, "the layout's first width setter call"},
      {0x8A5FD9 + 0x14, "the window check's stored width offset"},
      {0x8A5FD9 + 0x39, "the window check's layout call"},
      {0x8A5FD9 + 0x0E, "the window check's safe-area call"},
      // 0.3.0, draw distance (draw_distance = "far", the default):
      {0x6B3F92, "0.3: the engine's call (its opcode)"},
      {0x6B3F65, "0.3: the list's inline room of 64"},
      {0x6B40B7, "0.3: the prefetch distance field [layer + 0x1E34]"},
      {0x6B40CE, "0.3: the engine's prefetch-loop call (it goes elsewhere)"},
      {0x6B4119, "0.3: the engine's last call (it goes elsewhere)"},
      {0x6B3FBE, "0.3: the engine's call of ProcessVisibleRoomSet (it goes elsewhere)"},
      {0x6B3F7C, "0.3: the engine's push of the character's room (another routine)"},
      {0x6A906B, "0.3: FindRoomsVisibleToRoomSet's loop bound (the size on entry)"},
      {0x6A90D7, "0.3: FindRoomsVisibleToRoomSet's room taken from the list"},
      {0x6A9106, "0.3: FindRoomsVisibleToRoomSet's reorder (x of the room)"},
      {0x6A9147, "0.3: FindRoomsVisibleToRoomSet's character's room first"},
      {0x6A90D2, "0.3: FindRoomsVisibleToRoomSet's visitor address"},
      {0x689850, "0.3: the visitor thunk"},
      {0x69EFA1, "0.3: the visitor's level check"},
      {0x69EFE2, "0.3: the visitor's duplicate check"},
      {0x69EFF7, "0.3: the visitor's push (another routine)"},
      {0x2EFFC1, "0.3: the walk's neighbour count [room + 0x40]"},
      {0x2EFFD2, "0.3: the walk's stop when the visitor says so"},
      {0x6AF935, "0.3: ProcessVisibleRoomSet's check that the character's room comes first"},
      {0x6AF92C, "0.3: ProcessVisibleRoomSet's character room routine (another one)"},
      {0x6AF964, "0.3: ProcessVisibleRoomSet's last character room [layer + 0x1DE8]"},
      {0x6AFE27, "0.3: the room entry's flag +0x3C"},
      {0x6AFEB2, "0.3: the room handed to the height re-check (rdx)"},
      {0x6AFEB6, "0.3: the height re-check's call (its opcode)"},
      {0x6B020E, "0.3: the height re-check's let-go type"},
      {0x6B02ED, "0.3: the height re-check's call of ActivateTranslatedRoom (it goes elsewhere)"},
      {0x6B02F3, "0.3: the height re-check's layer byte +0x1E3C"},
      {0x6A1A64, "0.3: ActivateTranslatedRoom's room type offset +0x74"},
      {0x6A1A83, "0.3: ActivateTranslatedRoom's preset type 2"},
      {0x6A1A94, "0.3: ActivateTranslatedRoom's map room id +0x1B8"},
      {0x6A1A9F, "0.3: ActivateTranslatedRoom's prefetched scenes +0x250"},
      {0x6A1A8D, "0.3: ActivateTranslatedRoom's prefetched scenes' count +0x258"},
      {0x6A1A9B, "0.3: ActivateTranslatedRoom's scene entry size (x3)"},
      {0x6B4107, "0.3: the engine's call of PrefetchRoomSet (it goes elsewhere)"},
      {0x6AE9FF, "0.3: PrefetchRoomSet's scenes +0x270"},
      {0x6AEA06, "0.3: PrefetchRoomSet's scenes +0x250"},
      // 0.4.0, aggro (aggro = "wide", the default): the stretch stays off, everything else is found.
      {0x595B05, "0.4: the players' distance call (its opcode)"},
      {0x595B06, "0.4: the players' distance call (it goes elsewhere)"},
      {0x595B77, "0.4: the followers' distance call (it goes elsewhere)"},
      {0x595BCE, "0.4: the third distance call (it goes elsewhere)"},
      {0x595C50, "0.4: the fourth distance call (it goes elsewhere)"},
      {0x595B1B, "0.4: the picker's 55 (0x37)"},
      {0x595B32, "0.4: the picker's limit compare"},
      {0x595F49, "0.4: the exit's mov rax, r12"},
      {0x595F4F, "0.4: the exit's [rbp-0x68]"},
      {0x595F50, "0.4: the exit's mov [rcx], r14d"},
      {0x595EE9, "0.4: the exit's test r12, r12"},
      {0x5968A0, "0.4: the distance routine's entry"},
      {0x59690E, "0.4: the distance routine's x at [path+0x10]"},
      {0x596952, "0.4: the distance routine's 2 max + min"},
      {0x59696E, "0.4: the distance routine's halving"},
      {0x341A23, "0.4: the x getter's word +2"},
      {0x341A33, "0.4: the y getter's word +6"},
  };
  for (const Damage& d : damages) {
    const uint8_t saved = g_image[d.at];
    g_image[d.at] ^= 0x01;
    const char* why = nullptr;
    const bool ok = locate(base, &why);
    char what[600];
    if (std::strncmp(d.what, "0.3:", 4) == 0) {
      // A draw-distance place: drawing further stays off, nothing of it known; the rest is found as in 0.2.1.
      std::snprintf(what, sizeof(what), "damaged %s (+0x%llX): drawing further off (%s), the rest found", d.what, static_cast<unsigned long long>(d.at),
                    g_far_refusal[0] ? g_far_refusal : "-");
      check(ok && !why && g_far_refusal[0] && !g_game.find_site && !g_game.reheight_site && g_game.bars_site && g_game.layout_site, what);
    } else if (std::strncmp(d.what, "0.4:", 4) == 0) {
      // An aggro place: the stretch stays off, nothing of it known; the rest is found as in 0.3.1.
      std::snprintf(what, sizeof(what), "damaged %s (+0x%llX): the aggro stretch off (%s), the rest found", d.what, static_cast<unsigned long long>(d.at),
                    g_aggro_refusal[0] ? g_aggro_refusal : "-");
      check(ok && !why && g_aggro_refusal[0] && !g_game.pick_calls && !g_game.distance && !g_game.pick_exit && g_game.bars_site && g_game.find_site &&
                !g_far_refusal[0],
            what);
    } else {
      std::snprintf(what, sizeof(what), "damaged %s (+0x%llX): refused (%s)", d.what, static_cast<unsigned long long>(d.at), why ? why : "-");
      check(!ok && why, what);
    }
    g_image[d.at] = saved;
  }
  check(locate(base, &missing) && !g_far_refusal[0] && g_game.find_site, "the undamaged copy is found again, drawing further with it");
  // 0.3.0: the game as it runs under loader 1.4.0 (read by the plugin's own check on 2026-12-12): the profiler scopes of
  // FindRoomsVisibleToRoomSet and of ProcessVisibleRoomSet's start stripped. That form is found as well; a byte of it
  // damaged is not.
  {
    std::vector<uint8_t> saved_find(g_image + 0x6A8F60, g_image + 0x6A8F60 + 760), saved_process(g_image + 0x6AF860, g_image + 0x6AF860 + 276);
    const auto strip = [&](uintptr_t at, const char* pattern) {
      const Pattern p = parse(pattern);
      size_t changed = 0;
      for (size_t i = 0; i < p.size; ++i)
        if (p.fixed[i] && g_image[at + i] != p.byte[i]) {
          g_image[at + i] = p.byte[i];
          ++changed;
        }
      return changed;
    };
    const size_t a = strip(0x6A8F60, kFindStripped), b = strip(0x6AF860, kProcessStartStripped);
    char what[200];
    std::snprintf(what, sizeof(what), "0.3: the game as it runs (%zu + %zu bytes of profiler scope stripped): found, drawing further with it", a, b);
    const char* why = nullptr;
    check(a > 100 && b > 50 && locate(base, &why) && g_game.find_site == g_image + 0x6B3F92 && g_game.reheight_site && !g_far_refusal[0], what);
    for (uintptr_t at : {static_cast<uintptr_t>(0x6A8F8B), static_cast<uintptr_t>(0x6A91B0), static_cast<uintptr_t>(0x6AF8AF), static_cast<uintptr_t>(0x6AF8E0)}) {
      g_image[at] ^= 0x01;
      std::snprintf(what, sizeof(what), "0.3: the stripped form damaged at +0x%llX: drawing further off (%s)", static_cast<unsigned long long>(at), g_far_refusal);
      check(locate(base, &why) && !g_game.find_site && g_far_refusal[0] && g_game.bars_site, what);
      g_image[at] ^= 0x01;
    }
    std::memcpy(g_image + 0x6A8F60, saved_find.data(), saved_find.size());
    std::memcpy(g_image + 0x6AF860, saved_process.data(), saved_process.size());
    check(locate(base, &missing) && g_game.find_site && !g_far_refusal[0], "0.3: the copy as read, again: found");
  }
  // With draw_distance = "game" the draw distance's places are not looked for: a copy damaged there is found as 0.2.1
  // found it, and nothing of the draw distance is known.
  g_settings.draw_far = false;
  {
    const uint8_t saved = g_image[0x6B3F92];
    g_image[0x6B3F92] ^= 0x01;
    const char* why = nullptr;
    check(locate(base, &why) && !g_game.find_site && !g_game.reheight_site,
          "0.3: draw_distance = \"game\": a copy damaged at the engine's call is still found, without the draw distance's places");
    g_image[0x6B3F92] = saved;
  }
  g_settings.draw_far = true;
  check(locate(base, &missing) && g_game.find_site, "0.3: draw_distance = \"far\" again: found with them");
  // 0.4.0: with aggro = "game" the aggro places are not looked for: a copy damaged there is found as 0.3.1 found it.
  g_settings.aggro = Aggro::Game;
  {
    const uint8_t saved = g_image[0x5968A0];
    g_image[0x5968A0] ^= 0x01;
    const char* why = nullptr;
    check(locate(base, &why) && !g_game.pick_calls && !g_game.distance && !g_aggro_refusal[0] && g_game.find_site,
          "0.4: aggro = \"game\": a copy damaged at the distance routine is still found, without the aggro places");
    g_image[0x5968A0] = saved;
  }
  g_settings.aggro = Aggro::Ratio;
  g_settings.aggro_ratio = 26.0 / 9.0;
  check(locate(base, &missing) && g_game.pick_calls && !g_aggro_refusal[0], "0.4: aggro = \"26:9\": found with them");
  g_settings.aggro = Aggro::Wide;
  g_settings.aggro_ratio = 0;
  check(locate(base, &missing) && g_game.pick_calls && g_game.pick_exit && !g_aggro_refusal[0], "0.4: aggro = \"wide\" again: found with them");
}

// --- part 2: the replacement instructions ------------------------------------------------------------------------------
float game_width(uint32_t h) { return static_cast<float>(h) * float_of(k19_9); }

uint8_t g_manager[0x100];
void* g_manager_ptr = nullptr;

void part2() {
  std::printf("part 2: the replacement instructions\n");
  uw_back_bars = reinterpret_cast<uintptr_t>(&uw_test_ret);
  uw_back_mouse = reinterpret_cast<uintptr_t>(&uw_test_ret);
  uw_back_vignette = reinterpret_cast<uintptr_t>(&uw_test_ret);
  uw_back_ui = reinterpret_cast<uintptr_t>(&uw_test_ret);
  struct Window {
    uint32_t w, h;
  } windows[] = {{5120, 1440}, {1600, 450}, {3440, 1440}, {2560, 1080}, {3840, 1080}, {1920, 1080}, {2560, 1440}, {1024, 768},
                 {3040, 1440}, {3041, 1440}, {2280, 1080}, {2281, 1080}, {7680, 1440}, {1, 1}, {640, 480}, {800, 1}};
  for (int active = 0; active <= 1; ++active) {
    uw_lift = static_cast<uint32_t>(active);
    uw_vig_on = static_cast<uint32_t>(active);
    for (const Window& win : windows) {
      const float game = game_width(win.h);
      const bool wide = static_cast<float>(win.w) > game;
      const uint64_t packed = static_cast<uint64_t>(win.h) << 32 | win.w;
      char what[200];
      // Bars.
      uw_seen_bars = 0;
      const float bars = uw_test_bars(static_cast<int32_t>(win.w), packed, static_cast<float>(win.h));
      const float bars_expected = active && wide ? static_cast<float>(win.w) : game;
      std::snprintf(what, sizeof(what), "bars %ux%u active %d: H*R = %.4f (expected %.4f)", win.w, win.h, active, bars, bars_expected);
      check(bits(bars) == bits(bars_expected), what);
      std::snprintf(what, sizeof(what), "bars %ux%u active %d: xmm1, eax and rbx kept; the size seen %s", win.w, win.h, active, active ? "recorded" : "not recorded");
      check(uw_test_xmm1 == 0x12345678 && static_cast<uint32_t>(uw_test_rax) == win.w && uw_test_rbx == packed && uw_seen_bars == (active ? packed : 0), what);
      // What the game then does with it: bar width (W - trunc(H*R)) / 2 and the rectangles drawn.
      const int32_t bw = (static_cast<int32_t>(win.w) - static_cast<int32_t>(bars)) / 2;
      if (active && wide) {
        std::snprintf(what, sizeof(what), "bars %ux%u: bar width %d (no bar)", win.w, win.h, bw);
        check(bw == 0, what);
      }
      // Mouse.
      const float mouse = uw_test_mouse(static_cast<int32_t>(win.w), static_cast<float>(win.h));
      std::snprintf(what, sizeof(what), "mouse %ux%u active %d: H*R = %.4f (expected %.4f)", win.w, win.h, active, mouse, bars_expected);
      check(bits(mouse) == bits(bars_expected), what);
      std::snprintf(what, sizeof(what), "mouse %ux%u active %d: xmm1 (W's bits), xmm3 and rbx kept", win.w, win.h, active);
      check(uw_test_xmm1 == win.w && uw_test_xmm3 == 0x0BADF00D && static_cast<uint32_t>(uw_test_rbx) == win.w, what);
      if (active && wide) {
        // The clamp as the game computes it: lo = trunc((W - H*R) * 0.5), hi = trunc(lo_float + H*R).
        const float lo_f = (static_cast<float>(win.w) - mouse) * 0.5f;
        const int32_t lo = static_cast<int32_t>(lo_f), hi = static_cast<int32_t>(lo_f + mouse);
        std::snprintf(what, sizeof(what), "mouse %ux%u: clamp [%d, %d] is the whole window", win.w, win.h, lo, hi);
        check(lo == 0 && hi == static_cast<int32_t>(win.w), what);
      }
      // Vignette, with and without the HD interface.
      for (int hd = 0; hd <= 2; ++hd) {  // 0 not HD, 1 HD, 2 no manager yet
        std::memset(g_manager, 0, sizeof(g_manager));
        g_manager[0xB9] = hd == 1 ? 1 : 0;
        g_manager_ptr = hd == 2 ? nullptr : g_manager;
        uw_mgr_slot = reinterpret_cast<uintptr_t>(&g_manager_ptr);
        uw_seen_vignette = 0;
        float values[4] = {-1.0f, -1.0f, -1.0f, -1.0f};
        uw_test_vignette(values, win.h, static_cast<float>(win.w));
        const float ratio = static_cast<float>(win.w) / static_cast<float>(win.h);
        const float vig_expected = active && hd == 1 && ratio > float_of(k19_9) ? ratio : float_of(k19_9);
        std::snprintf(what, sizeof(what), "vignette %ux%u active %d hd %d: %.5f (expected %.5f)", win.w, win.h, active, hd, values[2], vig_expected);
        check(bits(values[2]) == bits(vig_expected) && values[0] == -1.0f && values[1] == -1.0f && values[3] == -1.0f, what);
        std::snprintf(what, sizeof(what), "vignette %ux%u active %d hd %d: rcx, rax, xmm1 kept, xmm0 left 0", win.w, win.h, active, hd);
        check(uw_test_rcx == 0x1122334455667788ull && uw_test_rax == win.h && uw_test_xmm1 == bits(static_cast<float>(win.w)) && uw_test_xmm0 == 0, what);
        const uint64_t seen = active && hd == 1 ? (static_cast<uint64_t>(bits(static_cast<float>(win.w))) << 32 | win.h) : 0;
        check(uw_seen_vignette == seen, "vignette: the target seen is recorded only while active and HD");
      }
    }
  }
  // 0.2.1: the vignette follows its own switch, not the menus/game state - at the menus (not lifted) it is still the
  // window's ratio while the plugin is on; with vignette = "game" (switch off) it is the game's.
  {
    std::memset(g_manager, 0, sizeof(g_manager));
    g_manager[0xB9] = 1;
    g_manager_ptr = g_manager;
    uw_mgr_slot = reinterpret_cast<uintptr_t>(&g_manager_ptr);
    float values[4] = {};
    uw_lift = 0;
    uw_vig_on = 1;
    uw_test_vignette(values, 1440, 5120.0f);
    check(std::fabs(values[2] - 32.0f / 9.0f) < 1e-6f, "0.2.1: vignette at the menus (not lifted), switch on: the window's ratio");
    uw_lift = 1;
    uw_vig_on = 0;
    uw_test_vignette(values, 1440, 5120.0f);
    check(bits(values[2]) == k19_9, "0.2.1: vignette switch off (vignette = game or unloaded), even when lifted: 19/9");
    uw_lift = 0;
    uw_test_vignette(values, 1080, 1920.0f);
    check(bits(values[2]) == k19_9, "0.2.1: vignette, both off: 19/9");
  }
  // 0.3.1: vignette = a ratio: the shader gets max(19/9, min(ratio, W/H)) - only while the plugin's vignette is on and
  // the HD interface is active, exactly as before; "window" is no limit (+infinity).
  {
    std::memset(g_manager, 0, sizeof(g_manager));
    g_manager[0xB9] = 1;
    g_manager_ptr = g_manager;
    uw_mgr_slot = reinterpret_cast<uintptr_t>(&g_manager_ptr);
    const float inf = std::numeric_limits<float>::infinity();
    struct {
      float limit;
      uint32_t w, h;
      float expected;
    } cases[] = {{28.0f / 9.0f, 5120, 1440, 28.0f / 9.0f}, {30.0f / 9.0f, 5120, 1440, 30.0f / 9.0f}, {24.0f / 9.0f, 5120, 1440, 24.0f / 9.0f},
                 {40.0f / 9.0f, 5120, 1440, 5120.0f / 1440.0f}, {16.0f / 9.0f, 5120, 1440, float_of(k19_9)}, {28.0f / 9.0f, 1920, 1080, float_of(k19_9)},
                 {28.0f / 9.0f, 2560, 1080, 2560.0f / 1080.0f}, {3.1f, 1600, 450, 3.1f}, {inf, 5120, 1440, 5120.0f / 1440.0f},
                 {28.0f / 9.0f, 3440, 1440, 3440.0f / 1440.0f}};
    for (const auto& c : cases) {
      for (int hd = 0; hd <= 1; ++hd) {
        for (int on = 0; on <= 1; ++on) {
          g_manager[0xB9] = static_cast<uint8_t>(hd);
          uw_vig_on = static_cast<uint32_t>(on);
          uw_lift = 1;
          uw_vig_limit = c.limit;
          float values[4] = {-1.0f, -1.0f, -1.0f, -1.0f};
          uw_test_vignette(values, c.h, static_cast<float>(c.w));
          const float want = hd && on ? c.expected : float_of(k19_9);
          char what[200];
          std::snprintf(what, sizeof(what), "0.3.1: vignette limit %.4f, %ux%u, hd %d, on %d: %.5f (expected %.5f)", c.limit, c.w, c.h, hd, on, values[2], want);
          check(bits(values[2]) == bits(want) && bits(values[2]) == bits(hd && on ? vignette_value(static_cast<float>(c.w) / static_cast<float>(c.h), c.limit) : float_of(k19_9)) &&
                    values[0] == -1.0f && values[1] == -1.0f && values[3] == -1.0f && uw_test_rcx == 0x1122334455667788ull && uw_test_rax == c.h &&
                    uw_test_xmm0 == 0,
                what);
        }
      }
    }
    check(bits(19.0f / 9.0f) == k19_9, "0.3.1: vignette_value's 19/9 is the game's 0x40071C72");
    uw_vig_limit = inf;
    uw_vig_on = 0;
    uw_lift = 0;
  }
  // No manager pointer known at all, and a zero height: the game's value.
  uw_lift = 1;
  uw_vig_on = 1;
  uw_mgr_slot = 0;
  float values[4] = {};
  uw_test_vignette(values, 450, 1600.0f);
  check(bits(values[2]) == k19_9, "vignette: no manager pointer known: 19/9");
  g_manager[0xB9] = 1;
  g_manager_ptr = g_manager;
  uw_mgr_slot = reinterpret_cast<uintptr_t>(&g_manager_ptr);
  uw_test_vignette(values, 0, 1600.0f);
  check(bits(values[2]) == k19_9 && uw_test_rax == 0, "vignette: height 0: 19/9");
  uw_test_vignette(values, 1440, 5120.0f);
  char what[120];
  std::snprintf(what, sizeof(what), "vignette 5120x1440 HD: %.6f (= 32/9 = 3.555556)", values[2]);
  check(std::fabs(values[2] - 32.0f / 9.0f) < 1e-6f, what);
  uw_lift = 0;

  // The interface width: the limit the replacement gives, and what the game's own min() and centring make of it.
  struct Ui {
    uint32_t w, h;
  } screens[] = {{5120, 1440}, {3440, 1440}, {2560, 1440}, {1600, 450}};
  struct Choice {
    const char* text;  // the settings line
  } choices[] = {{"interface = \"window\""}, {"interface = \"game\""}, {"interface = \"16:9\""}, {"interface = \"24:9\""}, {"interface = 2.67"},
                 {"interface = \"26:9\""}, {"interface = \"40:9\""}, {"interface = \"100:1\""}};
  alignas(16) uint8_t manager[0x100] = {};
  for (const Ui& s : screens) {
    // As the game computes them: scale = H / 2160, virtual width = trunc(W / scale + 0.5).
    const float scale = static_cast<float>(s.h) / 2160.0f;
    const uint32_t virtual_width = static_cast<uint32_t>(static_cast<float>(s.w) / scale + 0.5f);
    std::memcpy(manager + 0x80, &scale, 4);
    for (const Choice& c : choices) {
      Settings set;
      char problems[200];
      parse_settings(c.text, &set, problems, sizeof(problems));
      uw_ui_limit = interface_limit(set);
      uw_ui_on = set.interface != Interface::Game ? 1u : 0u;
      for (int lift = 0; lift <= 1; ++lift) {
        uw_lift = static_cast<uint32_t>(lift);
        const uint32_t count = uw_layout_count;
        const uint32_t limit = uw_test_ui(virtual_width, manager);
        const uint32_t expected_limit = lift && set.interface != Interface::Game ? uw_ui_limit : 4560;
        const int32_t width = static_cast<int32_t>(virtual_width) > static_cast<int32_t>(limit) ? static_cast<int32_t>(limit) : static_cast<int32_t>(virtual_width);
        const float offset = (static_cast<float>(virtual_width) - width) * scale * 0.5f;
        char what[260];
        std::snprintf(what, sizeof(what), "interface %ux%u %s lift %d: limit %u (expected %u) -> width %d of %u, %.0f px in from each side", s.w, s.h,
                      c.text, lift, limit, expected_limit, width, virtual_width, offset);
        bool ok = limit == expected_limit && uw_layout_count == count + 1 && uw_layout_thread == GetCurrentThreadId() && uw_ui_used == limit &&
                  uw_test_rcx == 0x1122334455667788ull && uw_test_rbx == virtual_width &&
                  uw_seen_ui == (static_cast<uint64_t>(bits(scale)) << 32 | virtual_width);
        // The width as wanted: never narrower than the game's (unless the window is), never wider than the window.
        const uint32_t game_width = virtual_width < 4560 ? virtual_width : 4560;
        if (!lift || set.interface == Interface::Game) ok = ok && static_cast<uint32_t>(width) == game_width;
        else if (set.interface == Interface::Window) ok = ok && static_cast<uint32_t>(width) == virtual_width;
        else ok = ok && static_cast<uint32_t>(width) >= game_width && static_cast<uint32_t>(width) <= virtual_width;
        check(ok, what);
        if (std::getenv("ULTRAWIDE_ECHO")) std::printf("    %s\n", what);
      }
    }
  }
  // The exact numbers for a 5120 x 1440 screen.
  {
    Settings set;
    char problems[200];
    parse_settings("interface = \"24:9\"", &set, problems, sizeof(problems));
    check(interface_limit(set) == 5760, "24:9 -> limit 5760");
    parse_settings("interface = \"26:9\"", &set, problems, sizeof(problems));
    check(interface_limit(set) == 6240, "26:9 -> limit 6240");
    parse_settings("interface = 2.67", &set, problems, sizeof(problems));
    check(interface_limit(set) == 5767, "2.67 -> limit 5767 (2160 * 2.67 = 5767.2)");
    parse_settings("interface = \"16:9\"", &set, problems, sizeof(problems));
    check(interface_limit(set) == 4560, "16:9 -> the game's 4560 (never narrower)");
    parse_settings("interface = \"window\"", &set, problems, sizeof(problems));
    check(interface_limit(set) == 0x7FFFFFFF, "window -> no limit");
    parse_settings("interface = \"game\"", &set, problems, sizeof(problems));
    check(interface_limit(set) == 4560, "game -> 4560");
    parse_settings("interface = \"1000000:1\"", &set, problems, sizeof(problems));
    check(set.interface == Interface::Window, "an absurd ratio is not understood (window)");
  }
  uw_lift = 0;
}

// --- part 3 ----------------------------------------------------------------------------------------------------------
void part3() {
  std::printf("part 3: the settings file\n");
  struct {
    const char* text;
    int result;
    bool enabled, vignette_window;
    Interface interface = Interface::Window;
    double ratio = 0.0;
    bool title_wide = false;
    bool draw_far = true;
    double vignette_ratio = 0.0;
  } cases[] = {
      {"enabled = true\nvignette = \"28:9\"\n", 0, true, true, Interface::Window, 0.0, false, true, 28.0 / 9.0},
      {"enabled = true\nvignette = 28:9\n", 0, true, true, Interface::Window, 0.0, false, true, 28.0 / 9.0},
      {"enabled = true\nvignette = 3.1  # a bit\n", 0, true, true, Interface::Window, 0.0, false, true, 3.1},
      {"enabled = true\nvignette = \"2.5:1\"\n", 0, true, true, Interface::Window, 0.0, false, true, 2.5},
      {"enabled = true\nvignette = \"16:9\"\n", 0, true, true, Interface::Window, 0.0, false, true, 16.0 / 9.0},
      {"enabled = true\nvignette = \"28:\"\n", 2, true, true, Interface::Window, 0.0, false, true, 0.0},
      {"enabled = true\nvignette = \"wide\"\n", 2, true, true, Interface::Window, 0.0, false, true, 0.0},
      {"enabled = true\nvignette = 0\n", 2, true, true, Interface::Window, 0.0, false, true, 0.0},
      {"enabled = true\nvignette = \"28:9\" x\n", 2, true, true, Interface::Window, 0.0, false, true, 0.0},
      {"enabled = true\nvignette = \"28:9\"\nvignette = \"game\"\n", 0, true, false, Interface::Window, 0.0, false, true, 0.0},
      {"enabled = true\nvignette = \"game\"\nvignette = \"window\"\n", 0, true, true, Interface::Window, 0.0, false, true, 0.0},
      {kDefaultToml, 0, true, true, Interface::Window, 0.0, false, true},
      {"enabled = true\ndraw_distance = \"game\"\n", 0, true, true, Interface::Window, 0.0, false, false},
      {"enabled = true\ndraw_distance = \"far\"  # two rooms\n", 0, true, true, Interface::Window, 0.0, false, true},
      {"enabled = true\ndraw_distance = far\n", 2, true, true, Interface::Window, 0.0, false, true},
      {"enabled = true\ndraw_distance = \"near\"\n", 2, true, true, Interface::Window, 0.0, false, true},
      {"enabled = true\ndraw_distance = \"game\" x\n", 2, true, true, Interface::Window, 0.0, false, true},
      {"enabled = false\ndraw_distance = \"game\"\n", 0, false, true, Interface::Window, 0.0, false, false},
      {"enabled = true\ninterface = \"game\"\ntitle_screen = \"wide\"\n", 0, true, true, Interface::Game, 0.0, true},
      {"enabled = true\ninterface = \"24:9\"\n", 0, true, true, Interface::Ratio, 24.0 / 9.0, false},
      {"enabled = true\ninterface = 24:9\n", 0, true, true, Interface::Ratio, 24.0 / 9.0, false},
      {"enabled = true\ninterface = 2.67  # a bit wider\n", 0, true, true, Interface::Ratio, 2.67, false},
      {"enabled = true\ninterface = \"2.5:1\"\n", 0, true, true, Interface::Ratio, 2.5, false},
      {"enabled = true\ninterface = \"abc\"\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ninterface = \"24:\"\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ninterface = \":9\"\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ninterface = \"0:9\"\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ninterface = \"24:0\"\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ninterface = -3\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ninterface = 2.6.7\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ninterface = \"24:9\" x\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ntitle_screen = \"menus\"\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = true\ntitle_screen = wide\n", 2, true, true, Interface::Window, 0.0, false},
      {"enabled = false\n", 0, false, true},
      {"enabled=true\nvignette=\"game\"\n", 0, true, false},
      {"  enabled = true   # on\r\n  vignette = \"window\"  # edges\r\n", 0, true, true},
      {"# enabled = false\n", 1, true, true},
      {"", 1, true, true},
      {"enabled = yes\n", 2, true, true},
      {"enabled = true\nvignette = game\n", 2, true, true},
      {"enabled = true\nvignette = \"both\"\n", 2, true, true},
      {"enabled = true\nzoom = 2\n", 2, true, true},
      {"[ultrawide]\nenabled = false\nvignette = \"game\"\n", 0, false, false},
  };
  for (const auto& c : cases) {
    Settings s;
    char problems[300];
    const int r = parse_settings(c.text, &s, problems, sizeof(problems));
    char what[200];
    std::snprintf(what, sizeof(what), "settings \"%.45s\": result %d (expected %d), enabled %d, vignette window %d", c.text, r, c.result, s.enabled,
                  s.vignette_window);
    check(r == c.result && s.enabled == c.enabled && s.vignette_window == c.vignette_window && s.interface == c.interface &&
              std::fabs(s.ratio - c.ratio) < 1e-9 && s.title_wide == c.title_wide && s.draw_far == c.draw_far &&
              std::fabs(s.vignette_ratio - c.vignette_ratio) < 1e-9,
          what);
  }
  {
    Settings s;
    char problems[300];
    parse_settings("enabled = true\nvignette = \"wide\"\n", &s, problems, sizeof(problems));
    check(std::string(problems).find("\"vignette\" must be \"window\", \"game\" or a width such as \"28:9\" or 3.1 (\"window\" is used)") != std::string::npos &&
              s.vignette_window && s.vignette_ratio == 0.0 && vignette_limit(s) == std::numeric_limits<float>::infinity(),
          "0.3.1: a vignette not understood: said so, \"window\" used (no limit)");
    parse_settings("enabled = true\nvignette = \"28:9\"\n", &s, problems, sizeof(problems));
    check(vignette_limit(s) == static_cast<float>(28.0 / 9.0) && std::fabs(vignette_limit(s) - 28.0f / 9.0f) < 1e-6f, "0.3.1: vignette 28:9 -> limit 3.1111");
    char text[100];
    describe_vignette_setting(s, text, sizeof(text));
    check(std::string(text) == "a width of 3.111:1 (= 28.00:9)", "0.3.1: the settings line for 28:9");
    Settings d;
    describe_vignette_setting(d, text, sizeof(text));
    check(std::string(text) == "\"window\"" && vignette_limit(d) == std::numeric_limits<float>::infinity(), "0.3.1: the default is \"window\", no limit");
  }
  check(std::string(kDefaultToml).find("a width such as \\\"28:9\\\"") == std::string::npos &&
            std::string(kDefaultToml).find("a width such as \"28:9\" or 3.1 = the vignette's edges") != std::string::npos &&
            std::string(kDefaultToml).find("\nvignette = \"window\"\n") != std::string::npos,
        "0.3.1: the default text explains the ratio form and keeps vignette = \"window\"");
  {
    Settings s;
    char problems[300];
    parse_settings("enabled = true\ndraw_distance = \"near\"\n", &s, problems, sizeof(problems));
    check(std::string(problems).find("\"draw_distance\" must be \"far\" or \"game\" (\"far\" is used)") != std::string::npos,
          "0.3: a draw_distance not understood: said so, \"far\" used");
  }
  check(std::string(kDefaultToml).find("\ndraw_distance = \"far\"\n") != std::string::npos, "0.3: the default text has draw_distance = \"far\"");
  char text[400];
  describe_window(5120, 1440, text, sizeof(text));
  check(std::string(text).find("full width 5120 (the game's 19:9 width would be 3040, black bars of 1040 pixels each side)") != std::string::npos,
        "the log line for 5120 x 1440");
  describe_window(1920, 1080, text, sizeof(text));
  check(std::string(text).find("19:9 or narrower") != std::string::npos, "the log line for 1920 x 1080");
  describe_layout(7680, 1440.0f / 2160.0f, 0x7FFFFFFF, text, sizeof(text));
  check(std::string(text).find("limit none (\"window\") -> interface width 7680 (5120 pixels), 0 pixels in from each side") != std::string::npos,
        "the layout line for 5120 x 1440, window");
  describe_layout(7680, 1440.0f / 2160.0f, 4560, text, sizeof(text));
  check(std::string(text).find("interface width 4560 (3040 pixels), 1040 pixels in from each side (the game's 19:9)") != std::string::npos,
        "the layout line for 5120 x 1440, the game's width");
  // 0.4.0: aggro.
  {
    struct {
      const char* text;
      int result;
      Aggro aggro;
      double ratio;
    } cases[] = {
        {kDefaultToml, 0, Aggro::Wide, 0},
        {"enabled = true\n", 0, Aggro::Wide, 0},
        {"enabled = true\naggro = \"game\"\n", 0, Aggro::Game, 0},
        {"enabled = true\naggro = \"wide\"  # sideways\n", 0, Aggro::Wide, 0},
        {"enabled = true\naggro = \"26:9\"\n", 0, Aggro::Ratio, 26.0 / 9.0},
        {"enabled = true\naggro = 2.89\n", 0, Aggro::Ratio, 2.89},
        {"enabled = true\naggro = \"32:9\"\naggro = \"game\"\n", 0, Aggro::Game, 0},
        {"enabled = true\naggro = \"far\"\n", 2, Aggro::Wide, 0},
        {"enabled = true\naggro = wide\n", 2, Aggro::Wide, 0},
        {"enabled = true\naggro = \"26:\"\n", 2, Aggro::Wide, 0},
        {"enabled = true\naggro = \"0:9\"\n", 2, Aggro::Wide, 0},
        {"enabled = true\naggro = -3\n", 2, Aggro::Wide, 0},
        {"enabled = true\naggro = \"26:9\" x\n", 2, Aggro::Wide, 0},
    };
    for (const auto& c : cases) {
      Settings s;
      char problems[300];
      const int r = parse_settings(c.text, &s, problems, sizeof(problems));
      char what[200];
      std::snprintf(what, sizeof(what), "0.4: settings \"%.40s\": result %d (expected %d), aggro %d, ratio %.3f", c.text == kDefaultToml ? "(the default text)" : c.text, r,
                    c.result, static_cast<int>(s.aggro), s.aggro_ratio);
      check(r == c.result && s.aggro == c.aggro && std::fabs(s.aggro_ratio - c.ratio) < 1e-12, what);
    }
    Settings s;
    char problems[300];
    parse_settings("enabled = true\naggro = \"far\"\n", &s, problems, sizeof(problems));
    check(std::string(problems).find("\"aggro\" must be \"wide\", \"game\" or a shape such as \"26:9\" or 2.89 (\"wide\" is used)") != std::string::npos,
          "0.4: an aggro not understood: said so, \"wide\" used");
    check(std::string(kDefaultToml).find("\naggro = \"wide\"\n") != std::string::npos && std::strlen(kDefaultToml) < 16000,
          "0.4: the default text has aggro = \"wide\"");
    // k = (16/9) / ratio, never above 1.
    check(aggro_k(32.0 / 9.0) == 0.5 && std::fabs(aggro_k(21.0 / 9.0) - 16.0 / 21.0) < 1e-12 && aggro_k(16.0 / 9.0) == 1.0 && aggro_k(1.5) == 1.0 &&
              aggro_k(0.0) == 1.0 && aggro_k(-2.0) == 1.0 && std::fabs(aggro_k(26.0 / 9.0) - 16.0 / 26.0) < 1e-12,
          "0.4: k = (16/9) / ratio: 32:9 -> 0.5, 21:9 -> 0.762, 26:9 -> 0.615; 16:9 and narrower (or nonsense) -> 1");
  }
  // The installer writes the same default settings text as the plugin's own.
  std::printf("  (default settings text: %zu bytes)\n", std::strlen(kDefaultToml));
}

// --- part 4: in a game or at the menus -----------------------------------------------------------------------------------
uint32_t g_fake_thread = 0;
uint64_t g_fake_tick = 0;
uint32_t fake_thread() { return g_fake_thread; }
uint64_t fake_tick() { return g_fake_tick; }

void part4() {
  std::printf("part 4: in a game or at the menus\n");
  g_test_thread = fake_thread;
  g_test_tick = fake_tick;
  alignas(16) static uint8_t manager[0x100];
  static void* manager_ptr = nullptr;
  g_game.manager_slot = reinterpret_cast<const uint8_t*>(&manager_ptr);
  const auto stored = [&]() { uint32_t w; std::memcpy(&w, manager + 0xBC, 4); return w; };
  const auto reset = [&](const char* settings) {
    Settings s;
    char problems[200];
    parse_settings(settings, &s, problems, sizeof(problems));
    g_settings = s;
    g_hooked = true;
    g_bound = 1;
    g_in_game = -1;
    uw_ui_limit = interface_limit(s);
    uw_ui_on = s.interface != Interface::Game ? 1u : 0u;
    uw_lift = lifted(false) ? 1u : 0u;
    uw_vig_on = s.vignette_window ? 1u : 0u;
    std::memset(manager, 0, sizeof(manager));
    const uint32_t w = 1600;
    std::memcpy(manager + 0xBC, &w, 4);
    manager_ptr = manager;
    uw_layout_thread = 7;
    g_fake_thread = 7;
    g_relayout_tick = 0;
    g_relayout_pending = false;
    g_log.clear();
  };

  // Default: menus as the game has them; a game lifts everything and asks for a new layout, once.
  reset("interface = \"window\"\ntitle_screen = \"game\"\n");
  check(uw_lift == 0, "4: at the start (menus, title_screen game): not lifted");
  update_state(false, "test");
  check(uw_lift == 0 && stored() == 1600 && logged("At the menus (no game)"), "4: the first check at the menus: as the game has it, no new layout");
  update_state(true, "test");
  check(uw_lift == 1 && stored() == 1599 && logged("In a game") && logged("Asked the game to lay the interface out again"),
        "4: a game starts: lifted, a new layout asked for (stored width 1600 -> 1599)");
  g_log.clear();
  update_state(true, "test");
  check(stored() == 1599 && g_log.empty(), "4: still in the game: nothing more");
  g_fake_tick = 50;
  ++uw_layout_count;
  check_relayout();
  check(!g_relayout_pending && logged("laid out again after 50 ms"), "4: the game laid it out again: logged once");
  // The game's layout writes the real width back.
  { const uint32_t w = 1600; std::memcpy(manager + 0xBC, &w, 4); }
  update_state(false, "test");
  check(uw_lift == 0 && stored() == 1599 && logged("the game ended"), "4: the game ends: back to the game's own, a new layout asked for");
  check(uw_vig_on == 1, "4: 0.2.1: the vignette switch is not touched by a game starting or ending");
  // 0.3.0: the window size the bars step recorded is forgotten when the picture is lifted (it may be from before a window
  // change at the menus), and kept while it stays lifted.
  uw_seen_bars = static_cast<uint64_t>(1080) << 32 | 1920;
  update_state(true, "test");
  check(uw_lift == 1 && uw_seen_bars == 0, "4: 0.3: lifted: the old window size record is forgotten");
  uw_seen_bars = static_cast<uint64_t>(1440) << 32 | 5120;
  update_state(true, "test");
  check(uw_seen_bars == (static_cast<uint64_t>(1440) << 32 | 5120), "4: 0.3: still lifted: the record is kept");
  update_state(false, "test");
  check(uw_seen_bars == (static_cast<uint64_t>(1440) << 32 | 5120), "4: 0.3: back at the menus: the record is left (not used there)");
  uw_seen_bars = 0;

  // Not the thread of the layouts: nothing written, a warning.
  reset("interface = \"window\"\n");
  g_fake_thread = 8;
  update_state(true, "test");
  check(uw_lift == 1 && stored() == 1600 && logged("this is thread 8, the game lays it out on thread 7"), "4: another thread: no write, a warning");
  // No layout seen yet / no manager yet: no write.
  reset("interface = \"window\"\n");
  uw_layout_thread = 0;
  update_state(true, "test");
  check(stored() == 1600 && logged("has not been laid out yet"), "4: no layout seen yet: no write");
  reset("interface = \"window\"\n");
  manager_ptr = nullptr;
  update_state(true, "test");
  check(logged("no interface yet"), "4: no manager yet: nothing written");
  // A width that is not plausible: no write.
  reset("interface = \"window\"\n");
  { const uint32_t w = 0; std::memcpy(manager + 0xBC, &w, 4); }
  update_state(true, "test");
  check(stored() == 0 && logged("not plausible"), "4: an implausible stored width: no write");

  // interface = "game", or a ratio of 19:9 or less: the width does not change, so no new layout is asked for.
  reset("interface = \"game\"\n");
  update_state(true, "test");
  check(uw_lift == 1 && stored() == 1600 && !logged("Asked the game"), "4: interface game: lifted picture, no new layout");
  reset("interface = \"19:9\"\n");
  update_state(true, "test");
  check(stored() == 1600 && !logged("Asked the game"), "4: interface 19:9: no new layout");
  reset("interface = \"24:9\"\n");
  update_state(true, "test");
  check(stored() == 1599, "4: interface 24:9: a new layout");

  // title_screen = "wide": lifted everywhere, never a new layout.
  reset("interface = \"window\"\ntitle_screen = \"wide\"\n");
  check(uw_lift == 1, "4: title_screen wide: lifted at the start");
  update_state(true, "test");
  update_state(false, "test");
  check(uw_lift == 1 && stored() == 1600 && !logged("Asked the game"), "4: title_screen wide: in and out of a game, no new layout");

  // A layout that does not come: a warning after 10 s, once; it is still logged when it comes.
  reset("interface = \"window\"\n");
  g_fake_tick = 1000;
  update_state(true, "test");
  g_fake_tick = 12000;
  check_relayout();
  check(logged("not been laid out again within 10 s"), "4: no layout within 10 s: a warning");
  g_log.clear();
  check_relayout();
  check(g_log.empty(), "4: the warning only once");
  ++uw_layout_count;
  check_relayout();
  check(logged("laid out again"), "4: when it comes, it is logged");

  // Not bound (refused, off, unloaded): no state, nothing lifted.
  reset("interface = \"window\"\n");
  g_bound = 2;
  g_hooked = false;
  uw_lift = 0;
  update_state(true, "test");
  check(uw_lift == 0 && stored() == 1600, "4: unloaded: nothing");
  g_test_thread = nullptr;
  g_test_tick = nullptr;
  g_bound = 0;
  uw_lift = 0;
  uw_vig_on = 0;
}

// --- part 5: the draw distance --------------------------------------------------------------------------------------
void reset_far_stats() {
  g_far.ticks = 0;
  g_far.runs = 0;
  g_far.changes = 0;
  g_far.capped = 0;
  g_far.restored = 0;
  g_far.unusual = 0;
  g_far.waited = 0;
  g_far.waiting = 0;
  g_far.why = kFarOff;
  g_far.first_n = 0;
  g_far.final_n = 0;
  g_far.max_n = 0;
  g_far.cut_from = 0;
  g_far.thread = 0;
  g_far_centre = nullptr;
  uw_far_skipped = 0;
  uw_far_live = 0;
  uw_far_first_n = 0;
}

int chebyshev(const fake::Room* a, const fake::Room* b) { return std::max(std::abs(a->x - b->x), std::abs(a->y - b->y)); }

bool no_duplicates(const fake::List& l) {
  for (uint64_t i = 0; i < l.size; ++i)
    for (uint64_t j = i + 1; j < l.size; ++j)
      if (l.data[i] == l.data[j]) return false;
  return true;
}

// One tick: the list with the character's room, then the engine's call (through the plugin's replacement).
void tick(fake::List* l, fake::Room* centre) {
  fake::init(l);
  fake::push(l, centre);
  fake::calls = 0;
  uw_test_align = 99;
  uw_test_find(fake::layer, centre, l);
}

void part5() {
  std::printf("part 5: the draw distance\n");
  // A 9 x 9 map of outdoor rooms on level 1; each room's neighbours: the 8 around it and itself.
  std::vector<fake::Room> grid(81);
  const auto at = [&](int x, int y) -> fake::Room& { return grid[static_cast<size_t>(y * 9 + x)]; };
  for (int y = 0; y < 9; ++y)
    for (int x = 0; x < 9; ++x) {
      fake::Room& r = at(x, y);
      r.x = x;
      r.y = y;
      r.drlg = fake::new_drlg(1);  // outdoor rooms: no preset
    }
  fake::set_scenes({});
  for (int y = 0; y < 9; ++y)
    for (int x = 0; x < 9; ++x)
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
          if (x + dx >= 0 && x + dx < 9 && y + dy >= 0 && y + dy < 9) at(x, y).neighbours.push_back(&at(x + dx, y + dy));
  fake::Room* centre = &at(4, 4);
  // Lifted: in a game, HD, 5120 x 1440.
  alignas(16) static uint8_t manager[0x100];
  static void* manager_ptr = nullptr;
  std::memset(manager, 0, sizeof(manager));
  manager[0xB9] = 1;
  manager_ptr = manager;
  uw_mgr_slot = reinterpret_cast<uintptr_t>(&manager_ptr);
  uw_find_target = reinterpret_cast<uintptr_t>(&uw_test_probe_find);
  uw_reheight_target = reinterpret_cast<uintptr_t>(&uw_test_probe_reheight);
  const auto lifted_5120 = [&]() {
    uw_far_on = 1;
    uw_lift = 1;
    manager[0xB9] = 1;
    manager_ptr = manager;
    uw_seen_bars = static_cast<uint64_t>(1440) << 32 | 5120;
    fake::mode = 0;
    fake::visible_levels.clear();
  };
  reset_far_stats();
  lifted_5120();
  // What the game's own routine gives with one call, and with two (the reference).
  fake::List one, two, l;
  fake::init(&one);
  fake::push(&one, centre);
  fake::find(centre, &one);
  fake::init(&two);
  fake::push(&two, centre);
  fake::find(centre, &two);
  fake::find(centre, &two);
  check(one.size == 9 && two.size == 25, "5: the made-up map: the game's routine gives 9 rooms with one call, 25 with two");

  tick(&l, centre);
  char what[240];
  std::snprintf(what, sizeof(what), "5: lifted: the game's routine called twice (%d), rsp 16-aligned at its call (rsp mod 16 at entry %u)", fake::calls, uw_test_align);
  check(fake::calls == 2 && uw_test_align == 8, what);
  check(l.size == 25 && l.data[0] == centre, "5: lifted: 25 rooms, the character's room first");
  check(std::memcmp(l.data, one.data, 9 * sizeof(void*)) == 0, "5: the game's own 9 rooms first, in the game's order");
  bool ring_ok = true;
  for (uint64_t i = 9; i < l.size; ++i) ring_ok = ring_ok && chebyshev(static_cast<fake::Room*>(l.data[i]), centre) == 2;
  check(ring_ok, "5: the 16 after them are the ring two steps out");
  bool same_set = l.size == two.size && no_duplicates(l);
  for (uint64_t i = 0; i < two.size; ++i) same_set = same_set && fake::has(&l, two.data[i]);
  check(same_set, "5: exactly the rooms two calls of the game's routine give, each once");
  bool first_ok = uw_far_live == 1 && uw_far_first_n == 9;
  for (uint32_t i = 0; i < 9; ++i) first_ok = first_ok && uw_far_first_drlg[i] == reinterpret_cast<uintptr_t>(static_cast<fake::Room*>(one.data[i])->drlg);
  check(first_ok, "5: the game's own rooms' map rooms noted for the height re-check");
  check(g_far.runs == 1 && g_far.first_n == 9 && g_far.final_n == 25 && g_far.max_n == 25 && g_far.why == kFarOn && g_far.changes == 1,
        "5: counted: one far pass, 9 -> 25, the character's room new");

  // Not lifted, legacy, no interface, window unknown, 19:9 or narrower, switched off: the game's own call only.
  struct Off {
    const char* what;
    uint32_t why;
    void (*set)(uint8_t* mgr, void** mgr_ptr);
  } offs[] = {
      {"switched off (draw_distance = game / unloaded)", kFarOff, [](uint8_t*, void**) { uw_far_on = 0; }},
      {"at the menus (not lifted)", kFarMenus, [](uint8_t*, void**) { uw_lift = 0; }},
      {"no interface manager yet", kFarNoInterface, [](uint8_t*, void** p) { *p = nullptr; }},
      {"legacy graphics", kFarLegacy, [](uint8_t* m, void**) { m[0xB9] = 0; }},
      {"window size not known yet", kFarNoWindow, [](uint8_t*, void**) { uw_seen_bars = 0; }},
      {"1920 x 1080", kFarNarrow, [](uint8_t*, void**) { uw_seen_bars = static_cast<uint64_t>(1080) << 32 | 1920; }},
      {"3040 x 1440 (exactly 19:9)", kFarNarrow, [](uint8_t*, void**) { uw_seen_bars = static_cast<uint64_t>(1440) << 32 | 3040; }},
      {"2280 x 1080 (exactly 19:9)", kFarNarrow, [](uint8_t*, void**) { uw_seen_bars = static_cast<uint64_t>(1080) << 32 | 2280; }},
  };
  for (const Off& o : offs) {
    lifted_5120();
    o.set(manager, &manager_ptr);
    tick(&l, centre);
    std::snprintf(what, sizeof(what), "5: %s: the game's call once, its 9 rooms in its order, nothing noted (why %u)", o.what, g_far.why.load());
    check(fake::calls == 1 && l.size == 9 && std::memcmp(l.data, one.data, 9 * sizeof(void*)) == 0 && uw_far_live == 0 && g_far.why == o.why, what);
  }
  struct On {
    uint32_t w, h;
  } ons[] = {{3041, 1440}, {2281, 1080}, {3440, 1440}, {2560, 1080}, {1600, 450}, {7680, 1440}};
  for (const On& o : ons) {
    lifted_5120();
    uw_seen_bars = static_cast<uint64_t>(o.h) << 32 | o.w;
    tick(&l, centre);
    std::snprintf(what, sizeof(what), "5: %u x %u (wider than 19:9): 25 rooms", o.w, o.h);
    check(fake::calls == 2 && l.size == 25 && uw_far_live == 1, what);
  }

  // The level filter is the game's own and stays: rooms on a level the character's level does not see are not added -
  // not by the first pass, not by the second.
  lifted_5120();
  for (int y = 2; y <= 6; ++y) at(6, y).level = 2;  // the column two steps east: another level
  at(5, 4).level = 3;                                // a direct neighbour: a third level
  tick(&l, centre);
  bool filtered = fake::calls == 2 && l.size == 19 && no_duplicates(l) && l.data[0] == centre && !fake::has(&l, &at(5, 4));
  for (int y = 2; y <= 6; ++y) filtered = filtered && !fake::has(&l, &at(6, y));
  check(filtered, "5: levels not seen: neither the direct neighbour on level 3 nor the column on level 2 (25 - 1 - 5 = 19 rooms)");
  fake::visible_levels = {{1, 2}};
  tick(&l, centre);
  check(l.size == 24 && fake::has(&l, &at(6, 4)) && !fake::has(&l, &at(5, 4)), "5: level 2 seen from level 1 (its Vis): its rooms come, level 3's still not");
  for (int y = 2; y <= 6; ++y) at(6, y).level = 1;
  at(5, 4).level = 1;
  fake::visible_levels.clear();

  // Preset rooms of the added ring wait until the game has asked for their scene (its prefetched scenes, keyed by the
  // map room's id); preset rooms of the game's own set never wait (the game makes those as it does).
  reset_far_stats();
  lifted_5120();
  fake::set_type(at(6, 2).drlg, 2);
  fake::set_type(at(6, 3).drlg, 2);
  fake::set_type(at(5, 5).drlg, 2);
  fake::set_scenes({});
  tick(&l, centre);
  check(l.size == 23 && !fake::has(&l, &at(6, 2)) && !fake::has(&l, &at(6, 3)) && fake::has(&l, &at(5, 5)) && g_far.waiting == 2 && g_far.waited == 2,
        "5: two preset rooms of the ring without a scene asked for: held back (23 rooms); a preset of the game's own set kept");
  fake::set_scenes({12345, fake::id_of(at(6, 2).drlg), 777});
  tick(&l, centre);
  check(l.size == 24 && fake::has(&l, &at(6, 2)) && !fake::has(&l, &at(6, 3)) && g_far.waiting == 1 && g_far.waited == 3,
        "5: once the game has asked for one's scene: that one comes (24)");
  fake::set_scenes({fake::id_of(at(6, 3).drlg), fake::id_of(at(6, 2).drlg)});
  tick(&l, centre);
  check(l.size == 25 && g_far.waiting == 0 && std::memcmp(l.data, one.data, 9 * sizeof(void*)) == 0, "5: both asked for: all 25, the game's own 9 first");
  fake::set_type(at(6, 2).drlg, 1);
  fake::set_type(at(6, 3).drlg, 1);
  fake::set_type(at(5, 5).drlg, 1);
  fake::set_scenes({});

  // The character's room changes: counted.
  reset_far_stats();
  lifted_5120();
  tick(&l, centre);
  tick(&l, centre);
  tick(&l, &at(5, 4));
  check(g_far.changes == 2 && g_far.ticks == 3 && g_far.runs == 3, "5: three ticks, the character's room new twice");
  check(l.size == 25 && l.data[0] == &at(5, 4), "5: around another room: 25, that room first");
  tick(&l, &at(0, 0));
  check(l.size == 9 && l.data[0] == &at(0, 0), "5: in a corner of the map: only what is built (4 + 5 = 9)");

  // Many small rooms: a hub with 12 neighbours, each with 6 neighbours of its own: the second call gives 85; at most 64
  // are kept, the game's own 13 first.
  {
    std::vector<fake::Room> hub(1 + 12 + 72);
    for (size_t i = 0; i < hub.size(); ++i) {
      hub[i].x = static_cast<int>(i) + 100;  // no two in a row or column with the hub (the order is the game's)
      hub[i].y = static_cast<int>(i) * 3 + 100;
      hub[i].drlg = fake::new_drlg(1);
      hub[i].neighbours.push_back(&hub[i]);
    }
    for (size_t k = 0; k < 12; ++k) {
      hub[0].neighbours.push_back(&hub[1 + k]);
      hub[1 + k].neighbours.push_back(&hub[0]);
      for (size_t j = 0; j < 6; ++j) {
        fake::Room* leaf = &hub[13 + k * 6 + j];
        hub[1 + k].neighbours.push_back(leaf);
        leaf->neighbours.push_back(&hub[1 + k]);
      }
    }
    reset_far_stats();
    lifted_5120();
    fake::List h1;
    fake::init(&h1);
    fake::push(&h1, &hub[0]);
    fake::find(&hub[0], &h1);
    tick(&l, &hub[0]);
    bool capped = fake::calls == 2 && l.size == 64 && l.data[0] == &hub[0] && std::memcmp(l.data, h1.data, 13 * sizeof(void*)) == 0 && no_duplicates(l);
    for (uint64_t i = 13; i < l.size; ++i) capped = capped && static_cast<fake::Room*>(l.data[i]) >= &hub[13];
    check(capped, "5: 85 rooms from the second call: 64 kept, the game's own 13 first, then added ones");
    check(g_far.capped == 1 && g_far.cut_from == 85 && g_far.final_n == 64 && uw_far_first_n == 13, "5: the cut counted (85 -> 64)");
  }
  // More than 64 from the game's own call (it has 9 or so): no second call, the game's list as it is.
  {
    std::vector<fake::Room> big(71);
    for (size_t i = 0; i < big.size(); ++i) {
      big[i].x = static_cast<int>(i);
      big[i].y = static_cast<int>(i);
      big[i].drlg = fake::new_drlg(1);
    }
    for (size_t i = 0; i < big.size(); ++i) big[0].neighbours.push_back(&big[i]);
    reset_far_stats();
    lifted_5120();
    tick(&l, &big[0]);
    check(fake::calls == 1 && l.size == 71 && l.data[0] == &big[0] && g_far.unusual == 1 && uw_far_live == 0,
          "5: 71 rooms from the game's own call: no second call, its list as it is, counted");
  }
  // A second call that does not do what the game's routine does: that tick keeps the game's own rooms.
  for (int m = 1; m <= 2; ++m) {
    reset_far_stats();
    lifted_5120();
    fake::mode = m;
    tick(&l, centre);
    std::snprintf(what, sizeof(what), "5: a second call that %s: the game's own 9 rooms kept, in order; counted",
                  m == 1 ? "loses a room of the first" : "puts another room first");
    check(fake::calls == 2 && l.size == 9 && std::memcmp(l.data, one.data, 9 * sizeof(void*)) == 0 && g_far.restored == 1 && uw_far_live == 0, what);
    fake::mode = 0;
  }

  // The height re-check: left out only for added rooms without the game's flag, while this tick's list is the far one.
  reset_far_stats();
  lifted_5120();
  tick(&l, centre);  // the far list: the game's own 9 noted
  alignas(16) uint8_t entry[0x40] = {};
  void* const layer = reinterpret_cast<void*>(0x5678);
  const auto recheck = [&](void* drlg, uint8_t flag) {
    entry[0x3C] = flag;
    fake::reheight_calls = 0;
    fake::reheight_layer = fake::reheight_drlg = nullptr;
    uw_test_align = 99;
    uw_test_reheight(layer, drlg, entry);
    return fake::reheight_calls == 1 && fake::reheight_layer == layer && fake::reheight_drlg == drlg && uw_test_align == 8;
  };
  void* const own = static_cast<fake::Room*>(one.data[3])->drlg;
  void* const added = at(6, 4).drlg;
  check(recheck(own, 0), "5: re-check of one of the game's own rooms: made (layer and room handed on, rsp 16-aligned)");
  check(!recheck(added, 0) && fake::reheight_calls == 0 && uw_far_skipped == 1, "5: re-check of an added room: left out, counted");
  check(recheck(added, 1), "5: an added room with the game's own flag (+0x3C): made as the game does");
  uw_far_live = 0;
  check(recheck(added, 0) && uw_far_skipped == 1, "5: a tick whose list is the game's own: every re-check made");
  uw_far_live = 1;
  uw_far_first_n = 0;
  check(!recheck(added, 0) && !recheck(own, 0) && uw_far_skipped == 3, "5: none of the game's own noted: left out (only for a far list)");

  // The log lines (twice a second; only while the engine's step runs).
  g_test_tick = fake_tick;
  g_fake_tick = 100000;
  g_far_lines = 0;
  g_log.clear();
  reset_far_stats();
  FarWatch w;
  far_watch(w);
  check(g_log.empty(), "5: log: the engine's step not running (no game): nothing");
  g_far.ticks = 10;
  g_far.why = kFarMenus;
  far_watch(w);
  check(logged("Draw further: off for now - the picture is not lifted (at the menus)"), "5: log: off at the menus, said");
  g_log.clear();
  g_far.ticks = 20;
  g_far.why = kFarOn;
  uw_seen_bars = static_cast<uint64_t>(1440) << 32 | 5120;
  g_fake_tick += 1000;
  far_watch(w);
  check(g_log.empty(), "5: log: a new state within 5 s of the last state line: not yet");
  g_fake_tick += 5000;
  g_far.ticks = 30;
  g_far.runs = 1;
  g_far.first_n = 9;
  g_far.final_n = 25;
  g_far.max_n = 25;
  g_far.changes = 1;
  g_far.thread = 7;
  uw_layout_thread = 7;
  far_watch(w);
  check(logged("Draw further: on - in a game, HD graphics, window 5120 x 1440 (wider than 19:9)"), "5: log: on, with the window");
  check(logged("the far pass ran for the first time - 9 rooms from the game's own pass, 25 with the far ring; on thread 7 (the thread the "
               "game lays its interface out on)"),
        "5: log: the first far pass, its rooms and its thread");
  check(logged("Draw further: the picture's rooms now 9 from the game's own pass, 25 in all"), "5: log: the rooms, at the first change");
  g_log.clear();
  g_far.ticks = 40;
  g_far.changes = 5;
  g_fake_tick += 10000;
  far_watch(w);
  check(g_log.empty(), "5: log: more changes within 20 s: no line yet");
  g_far.ticks = 50;
  g_fake_tick += 11000;
  g_far.capped = 1;
  g_far.cut_from = 85;
  far_watch(w);
  check(logged("the character's room changed 4 times since the last such line") && logged("W Draw further: the far ring made 85 rooms; only the first 64 were kept"),
        "5: log: after 20 s the rooms again; a cut said once");
  g_log.clear();
  g_far.ticks = 60;
  g_far.capped = 2;
  far_watch(w);
  check(!logged("only the first 64 were kept"), "5: log: a cut said only once");
  g_far.ticks = 70;
  g_far.restored = 1;
  g_far.unusual = 1;
  far_watch(w);
  check(logged("did not keep the rooms of its first pass") && logged("was not as expected"), "5: log: an odd pass said");
  g_test_tick = nullptr;
  reset_far_stats();
  uw_far_on = 0;
  uw_lift = 0;
  uw_seen_bars = 0;
  uw_mgr_slot = 0;
  uw_layout_thread = 0;
}

// --- part 6: the aggro stretch (0.4.0) ---------------------------------------------------------------------------------
// The game's routine +0x5968A0 on a difference, copied instruction by instruction in 32-bit arithmetic: |dx|, |dy| by
// cmovns, eax = 2 max + min (lea), cdq / sub / sar 1.
int32_t reference_measure(int32_t dx, int32_t dy) {
  const int32_t edi = dx >= 0 ? dx : -dx, esi = dy >= 0 ? dy : -dy;
  int32_t eax = edi > esi ? esi + edi * 2 : edi + esi * 2;
  eax = (eax - (eax < 0 ? -1 : 0)) >> 1;
  return eax;
}

// Made-up units laid out as the game's are read: type at +0, path at +0x38; type 2/4/5 paths x, y at +0x10, +0x14
// (32-bit), the others x, y as words at +2, +6.
struct FakeUnit {
  uint32_t type = 1;
  uint8_t pad[0x34] = {};
  uint8_t* path = nullptr;
};
alignas(16) uint8_t g_path_a[0x20], g_path_b[0x20];
int g_distance_calls = 0;
extern "C" int32_t test_fake_distance(void* unit, int32_t x, int32_t y) {
  ++g_distance_calls;
  int32_t ux = 0, uy = 0;
  unit_position(unit, &ux, &uy);
  return reference_measure(ux - x, uy - y);
}
void place(FakeUnit& u, uint8_t* path, uint32_t type, int32_t x, int32_t y) {
  std::memset(path, 0, 0x20);
  u.type = type;
  u.path = path;
  if (type == 2 || type == 4 || type == 5) {
    std::memcpy(path + 0x10, &x, 4);
    std::memcpy(path + 0x14, &y, 4);
  } else {
    const uint16_t wx = static_cast<uint16_t>(x), wy = static_cast<uint16_t>(y);
    std::memcpy(path + 2, &wx, 2);
    std::memcpy(path + 6, &wy, 2);
  }
}

void part6() {
  std::printf("part 6: the aggro stretch\n");
  char what[300];
  // k = 1: the game's measure exactly, over every dx, dy in -200..200.
  {
    int bad = 0, bad_game = 0;
    for (int dx = -200; dx <= 200; ++dx)
      for (int dy = -200; dy <= 200; ++dy) {
        const int32_t want = reference_measure(dx, dy);
        if (stretched_measure(dx, dy, 1.0) != want) ++bad;
        if (game_measure(dx, dy) != want) ++bad_game;
      }
    std::snprintf(what, sizeof(what), "6: k = 1 equals the game's routine for all 161,601 dx, dy in -200..200 (%d differ; the plain copy: %d)", bad, bad_game);
    check(bad == 0 && bad_game == 0, what);
  }
  // k = 0.5 (32:9).
  {
    const int32_t a = stretched_measure(33, -33, 0.5), b = stretched_measure(-33, 33, 0.5), c = stretched_measure(19, 19, 0.5), d = stretched_measure(-19, -19, 0.5);
    std::snprintf(what, sizeof(what), "6: k = 0.5: (33,-33) %d and (-33,33) %d (the game: %d); (19,19) %d and (-19,-19) %d (the game: %d)", a, b, reference_measure(33, -33), c, d,
                  reference_measure(19, 19));
    check(a == 24 && b == 24 && c == reference_measure(19, 19) && d == reference_measure(-19, -19), what);
    std::printf("  %s\n", what + 3);
    bool symmetric = true, never_more = true, sideways_half = true;
    for (int dx = -200; dx <= 200; ++dx)
      for (int dy = -200; dy <= 200; ++dy) {
        const int32_t s = stretched_measure(dx, dy, 0.5);
        symmetric = symmetric && s == stretched_measure(-dx, -dy, 0.5) && s == stretched_measure(dy, dx, 0.5) && s == stretched_measure(-dy, -dx, 0.5);
        never_more = never_more && s <= reference_measure(dx, dy) && s >= 0;
        if (dx == -dy) sideways_half = sideways_half && std::abs(s - reference_measure(dx, dy) / 2) <= 1;
      }
    check(symmetric, "6: k = 0.5: symmetric under sign flips (dx, dy -> -dx, -dy) and across (dx <-> dy, the screen mirrored)");
    check(never_more, "6: k = 0.5: never larger than the game's value, never negative (all of -200..200)");
    check(sideways_half, "6: k = 0.5: straight across the screen (dx = -dy) half the game's value (within 1)");
    bool monotonic = true;
    for (double k = 0.05; k < 1.0; k += 0.05)
      for (int dx = -60; dx <= 60; dx += 3)
        for (int dy = -60; dy <= 60; dy += 3) monotonic = monotonic && stretched_measure(dx, dy, k) <= stretched_measure(dx, dy, k + 0.05);
    check(monotonic, "6: a smaller k never gives a larger distance");
    const int64_t big = 0x7FFFFFFFll, small = -0x80000000ll;
    const int32_t e1 = stretched_measure(big - small, 0, 0.5), e2 = stretched_measure(big - small, small - big, 0.5), e3 = stretched_measure(small - big, big - small, 0.5),
                  e4 = stretched_measure(0, 0, 0.5), e5 = game_measure(big - small, big - small);
    std::snprintf(what, sizeof(what), "6: the coordinate extremes: %d %d %d %d %d (no overflow: within 0..0x7FFFFFFF)", e1, e2, e3, e4, e5);
    check(e1 > 0 && e2 > 0 && e3 > 0 && e4 == 0 && e5 == 0x7FFFFFFF && e2 <= 0x7FFFFFFF, what);
  }
  // A unit's position as the game reads it.
  {
    FakeUnit u;
    int32_t x = 0, y = 0;
    place(u, g_path_a, 1, 5000, 4321);
    check(unit_position(&u, &x, &y) && x == 5000 && y == 4321, "6: a monster's (type 1) position from its path's words +2, +6");
    place(u, g_path_a, 0, 65535, 1);
    check(unit_position(&u, &x, &y) && x == 65535 && y == 1, "6: a player's (type 0) position: unsigned 16-bit words");
    place(u, g_path_a, 2, -7, 123456);
    check(unit_position(&u, &x, &y) && x == -7 && y == 123456, "6: type 2's position from its path's 32-bit +0x10, +0x14");
    u.type = 1;
    u.path = nullptr;
    check(unit_position(&u, &x, &y) && x == 0 && y == 0, "6: no path: 0, 0 (as the game)");
    check(!unit_position(nullptr, &x, &y), "6: no unit: not measured by the plugin");
  }
  // In place of the picker's calls: the game's own routine while the stretch is off, the stretch while it is on.
  {
    g_distance = test_fake_distance;
    FakeUnit player;
    place(player, g_path_a, 0, 5033, 4967);  // 33 squares across from the monster at (5000, 5000): dx = 33, dy = -33
    uw_aggro_k = 0;
    g_distance_calls = 0;
    check(aggro_distance(&player, 5000, 5000) == 49 && g_distance_calls == 1, "6: stretch off: the game's routine answers (49)");
    uw_aggro_k = float_bits(0.5f);
    g_distance_calls = 0;
    check(aggro_distance(&player, 5000, 5000) == 24 && g_distance_calls == 0, "6: stretch on (k = 0.5): 24, without the game's routine");
    place(player, g_path_a, 0, 5019, 5019);  // straight down the screen: unchanged
    check(aggro_distance(&player, 5000, 5000) == 28, "6: stretch on: straight up/down the screen unchanged (28)");
    uw_aggro_k = float_bits(1.0f);
    g_distance_calls = 0;
    check(aggro_distance(&player, 5000, 5000) == 28 && g_distance_calls == 1, "6: k = 1 (should not happen): the game's routine");
    uw_aggro_k = float_bits(0.5f);
    g_distance_calls = 0;
    check(aggro_distance(nullptr, 5000, 5000) == test_fake_distance(nullptr, 5000, 5000) && g_distance_calls == 2, "6: no unit: handed to the game's routine as it is");
    // Every unit kind and position over a grid: off = the game's routine bit for bit; on = the stretched measure.
    bool off_same = true, on_same = true;
    FakeUnit unit;
    for (uint32_t type : {0u, 1u, 2u, 3u, 4u, 5u})
      for (int dx = -60; dx <= 60; dx += 7)
        for (int dy = -60; dy <= 60; dy += 5) {
          place(unit, g_path_b, type, 3000 + dx, 2000 + dy);
          uw_aggro_k = 0;
          off_same = off_same && aggro_distance(&unit, 3000, 2000) == test_fake_distance(&unit, 3000, 2000);
          uw_aggro_k = float_bits(0.5f);
          on_same = on_same && aggro_distance(&unit, 3000, 2000) == stretched_measure(dx, dy, static_cast<double>(0.5f));
        }
    check(off_same && on_same, "6: every unit type over a grid: off = the game's routine, on = the stretched measure");
    // The replacements entered as the game's code enters them.
    g_distance = uw_test_probe_distance;
    place(player, g_path_a, 0, 5033, 4967);
    uw_aggro_k = 0;
    bool sites = true;
    for (int i = 0; i < 4; ++i) {
      uw_test_align = 99;
      sites = sites && uw_test_aggro_call(i, &player, 5000, 5000) == 49 && uw_test_align == 8;
    }
    check(sites, "6: the four call sites, stretch off: the game's routine gets the game's arguments (rsp 16-aligned at its call) and its answer goes back");
    uw_aggro_k = float_bits(0.5f);
    sites = true;
    for (int i = 0; i < 4; ++i) sites = sites && uw_test_aggro_call(i, &player, 5000, 5000) == 24;
    check(sites, "6: the four call sites, stretch on: 24 goes back");
    // The exit: the true distance written while on; what the picker found while off; rax = the target either way.
    FakeUnit monster;
    place(monster, g_path_b, 1, 5000, 5000);
    int32_t out = -1;
    g_aggro.picks = 0;
    g_aggro.beyond = 0;
    g_aggro.largest = 0;
    uw_test_align = 99;
    void* rax = uw_test_pick_exit(&player, &monster, 24, &out);
    check(rax == &player && out == 49 && uw_test_align == 8 && g_aggro.picks == 1 && g_aggro.beyond == 1 && g_aggro.largest == 49,
          "6: the picker's exit, stretch on: the true distance 49 goes to the monster's AI (not 24), the target returned, counted");
    uw_aggro_k = 0;
    out = -1;
    rax = uw_test_pick_exit(&player, &monster, 24, &out);
    check(rax == &player && out == 24 && g_aggro.picks == 1, "6: the picker's exit, stretch off: what the picker found, untouched, not counted");
    uw_aggro_k = float_bits(0.5f);
    out = -1;
    place(player, g_path_a, 0, 5010, 5010);
    rax = uw_test_pick_exit(&player, &monster, 15, &out);
    check(out == 15 && g_aggro.picks == 2 && g_aggro.beyond == 1 && g_aggro.largest == 49, "6: a near target (15): written as it is, counted, not beyond 35");
    uw_aggro_k = 0;
    g_distance = nullptr;
  }
  // When the stretch is on: hooked, aggro not "game", in a game, HD graphics, window wider than 16:9, k < 1.
  {
    alignas(16) static uint8_t manager[kManagerSize + 16] = {};
    static uint8_t* slot_value = manager;
    const Settings saved = g_settings;
    g_aggro_hooked = true;
    uw_mgr_slot = reinterpret_cast<uintptr_t>(&slot_value);
    manager[0xB9] = 1;
    const auto gate = [&](bool in_game, uint32_t w, uint32_t h, double* k_out) {
      uw_seen_bars = static_cast<uint64_t>(h) << 32 | w;
      const char* why = nullptr;
      uint32_t gw, gh;
      double ratio;
      const uint32_t bits = aggro_gate(in_game, &why, &gw, &gh, &ratio);
      *k_out = bits ? static_cast<double>(float_of(bits)) : 0.0;
      return std::string(why ? why : "on");
    };
    double k = 0;
    g_settings = Settings{};
    check(gate(true, 5120, 1440, &k) == "on" && k == 0.5, "6: 5120 x 1440 in a game, HD: on, k = 0.5");
    check(gate(true, 2560, 1080, &k) == "on" && std::fabs(k - 0.75) < 1e-6, "6: 2560 x 1080 (21:9): on, k = 0.75");
    check(gate(true, 3040, 1440, &k) == "on" && std::fabs(k - 16.0 / 19.0) < 1e-6, "6: 3040 x 1440 (19:9): on, k = 0.842");
    check(gate(true, 1920, 1080, &k) == "the window is 16:9 or narrower", "6: 1920 x 1080 (16:9): off");
    check(gate(true, 1600, 1200, &k) == "the window is 16:9 or narrower", "6: 1600 x 1200 (4:3): off");
    check(gate(false, 5120, 1440, &k) == "not in a game", "6: not in a game: off");
    check(gate(true, 0, 0, &k) == "the window size is not known yet", "6: the window not known yet: off");
    manager[0xB9] = 0;
    check(gate(true, 5120, 1440, &k) == "legacy graphics", "6: legacy graphics: off");
    manager[0xB9] = 1;
    slot_value = nullptr;
    check(gate(true, 5120, 1440, &k) == "the game's interface is not there yet", "6: no interface manager yet: off");
    slot_value = manager;
    g_settings.aggro = Aggro::Game;
    check(gate(true, 5120, 1440, &k) == "aggro = \"game\"", "6: aggro = \"game\": off");
    g_settings.aggro = Aggro::Ratio;
    g_settings.aggro_ratio = 26.0 / 9.0;
    check(gate(true, 5120, 1440, &k) == "on" && std::fabs(k - 16.0 / 26.0) < 1e-6, "6: aggro = \"26:9\" on 32:9: on, k = 0.615 (the shape set, not the window's)");
    check(gate(true, 2560, 1080, &k) == "on" && std::fabs(k - 16.0 / 26.0) < 1e-6, "6: aggro = \"26:9\" on 21:9: k = 0.615");
    g_settings.aggro_ratio = 16.0 / 9.0;
    check(gate(true, 5120, 1440, &k) == "the shape set is 16:9 or narrower", "6: aggro = \"16:9\": off (k would be 1)");
    g_settings.aggro = Aggro::Wide;
    g_aggro_hooked = false;
    check(gate(true, 5120, 1440, &k) == "not hooked", "6: not hooked: off");
    // The lines when it turns on and off, and the counters' line.
    g_aggro_hooked = true;
    g_aggro_lines = 0;
    g_log.clear();
    uw_aggro_k = 0;
    uw_seen_bars = static_cast<uint64_t>(1440) << 32 | 5120;
    aggro_update(true);
    check(uw_aggro_k == float_bits(0.5f) && logged("Aggro: stretch on - k = 0.500 (the window's shape 3.556 = 32.00:9; window 5120 x 1440): across the screen monsters notice you 2.00 times as far as the game"),
          "6: log: on, with k");
    g_log.clear();
    aggro_update(true);
    check(g_log.empty(), "6: log: no change, no line");
    aggro_update(false);
    check(uw_aggro_k == 0 && logged("Aggro: stretch off - not in a game; the game's own distances."), "6: log: off, with the reason");
    g_test_tick = fake_tick;
    g_fake_tick = 900000;
    AggroWatch w;
    g_log.clear();
    g_aggro.picks = 7;
    g_aggro.beyond = 3;
    g_aggro.largest = 52;
    aggro_watch(w);
    check(logged("Aggro: 7 picks ended with a target while the stretch was on since the last such line, 3 of them at a true distance of 35 or more"
                 " (the game alone would not have woken those); the largest true distance so far 52."),
          "6: log: the counters");
    g_log.clear();
    g_aggro.picks = 9;
    g_fake_tick += 5000;
    aggro_watch(w);
    check(g_log.empty(), "6: log: within 20 s: no line");
    g_fake_tick += 20000;
    aggro_watch(w);
    check(logged("Aggro: 2 picks ended with a target") && logged("0 of them at a true distance of 35 or more"), "6: log: after 20 s the counts since the last line");
    g_test_tick = nullptr;
    g_aggro_hooked = false;
    uw_aggro_k = 0;
    uw_seen_bars = 0;
    uw_mgr_slot = 0;
    g_settings = saved;
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  g_test_log = sink;
  if (argc > 1) {
    HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER size{};
    if (file == INVALID_HANDLE_VALUE || !GetFileSizeEx(file, &size)) {
      std::printf("cannot open %s\n", argv[1]);
      return 2;
    }
    g_image_size = static_cast<size_t>(size.QuadPart);
    g_image = static_cast<uint8_t*>(VirtualAlloc(nullptr, g_image_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD got = 0;
    size_t done = 0;
    while (g_image && done < g_image_size) {
      const DWORD chunk = static_cast<DWORD>(g_image_size - done > (1u << 30) ? (1u << 30) : g_image_size - done);
      if (!ReadFile(file, g_image + done, chunk, &got, nullptr) || !got) break;
      done += got;
    }
    CloseHandle(file);
    if (!g_image || done != g_image_size) {
      std::printf("cannot read %s\n", argv[1]);
      return 2;
    }
    part1();
  } else {
    std::printf("part 1 skipped (no image copy given)\n");
  }
  part2();
  part3();
  part4();
  part5();
  const int before_aggro = g_passed, failed_before_aggro = g_failed;
  part6();
  std::printf("parts 1-5: %d passed, %d failed; part 6 (aggro): %d passed, %d failed\n", before_aggro, failed_before_aggro, g_passed - before_aggro,
              g_failed - failed_before_aggro);
  std::printf("%d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}

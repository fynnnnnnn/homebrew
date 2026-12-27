// SPDX-License-Identifier: GPL-3.0-or-later
// Runs inside SceShellUI. One thread reads the controllers and answers the payload.
//
// While the black screen is there, frame() is called by the interface itself: the entry of ContainerScene.OnUpdate in the
// table of virtual functions of LayerScene points to hook(). That is one pointer in ordinary data; no code is changed.
// (Rewriting the start of Application.Update, as ps5-dualsense-overlay does, ended the interface on 14.40.) All drawing
// happens in frame(), so on the thread that owns the widgets.
//
// The way to the widgets is the one of ps5-dualsense-overlay / Common FPS (porhe911, khalifa007, erickdavestech; GPL-3.0).
// Every managed call goes through mono_runtime_invoke, which hands exceptions back instead of ending the interface.
//
// The helper takes the black screen away by itself: at any input, and if the payload no longer asks. The same goes for the
// sound: it is only off while the black screen is there.
#include "helper.h"
#include "pad.h"
#include "scene.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifndef PICTURE_FOLDERS
#define PICTURE_FOLDERS "/Temp", "/system_tmp"
#endif

using namespace helper;
__attribute__((used)) volatile Functions helper_functions = {HELPER_MARK, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}};
static Functions f; // a plain copy
static void *domain, *items[ItemCount];
static Answer answer;
static std::atomic<std::uint32_t> state{Idle}, frames{0}, step{0}, stop{0};
static std::atomic<std::uint64_t> midnight{0}; // of the console's own clock, in ms
static Message wish; // the Show that is being drawn
static std::uint32_t scene_handle, box_handle, label_handle, sprite_handles[scene::kMost];
static int sprites_made;
static char folder[24];
static bool pictures[scene::ThemeCount]; // of these themes, the images are there
static scene::OwnTheme own; // of the user, as the payload has checked it

static const unsigned char black[] = { // 64 x 36 pixels
    137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,64,0,0,0,36,8,2,0,0,0,182,110,171,197,0,0,0,29,73,68,65,84,120,218,237,193,1,1,0,0,0,130,32,255,175,
    110,72,64,1,0,0,0,0,0,192,151,1,27,36,0,1,165,106,169,166,0,0,0,0,73,69,78,68,174,66,96,130};

[[noreturn]] static void sleep_forever() { for (;;) sleep(60); } // the code stays loaded, so the thread must not end
static std::uint64_t now_us() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return std::uint64_t(t.tv_sec) * 1000000 + std::uint64_t(t.tv_nsec) / 1000;
}
static std::uint64_t now_ms() { return now_us() / 1000; }

// ---- looking things up (once, on the helper's thread) ----
static void look() {
    answer.missing = 0;
    step = Domain;
    domain = f.mono_get_root_domain();
    if (!domain) return;
    step = Attach;
    f.mono_thread_attach(domain);
    void *images[2] = {};
    const char *const files[2] = {"/system_ex/common_ex/lib/Sce.PlayStation.PUI.dll", "/system_ex/common_ex/lib/Sce.Vsh.ShellUI.AppSystem.dll"};
    for (int i = 0; i < 2; i++) {
        step = OpenPui + std::uint32_t(i);
        void *assembly = f.mono_domain_assembly_open(domain, files[i]);
        images[i] = assembly ? f.mono_assembly_get_image(assembly) : nullptr;
        if (!images[i]) return;
    }
    for (unsigned i = 0; i < ItemCount; i++) {
        step = i;
        const Want &w = wanted[i];
        void *found = nullptr;
        if (w.kind == 'c') found = f.mono_class_from_name(images[i == LayerManager ? 1 : 0], w.type, w.name);
        else {
            void *type = nullptr;
            for (unsigned k = 0; k <= UIColor; k++) if (!strcmp(wanted[k].name, w.type)) type = items[k];
            if (type && w.kind == 'm') found = f.mono_class_get_method_from_name(type, w.name, w.arguments);
            else if (type) {
                void *property = f.mono_class_get_property_from_name(type, w.name);
                if (property) found = w.kind == 'g' ? f.mono_property_get_get_method(property) : f.mono_property_get_set_method(property);
            }
        }
        items[i] = found;
        if (!found && i < NeededItems) answer.missing |= 1ull << i;
    }
    if (answer.missing) return;
    step = Picture; // the interface cannot read /data; ps5-dualsense-overlay found /Temp to work
    static const char *const folders[] = {PICTURE_FOLDERS};
    for (const char *place : folders) {
        char path[64];
        snprintf(path, sizeof path, "%s/screensaver_black.png", place);
        FILE *file = fopen(path, "wb");
        if (!file) continue;
        const bool ok = fwrite(black, 1, sizeof black, file) == sizeof black;
        if (fclose(file) || !ok) continue;
        snprintf(folder, sizeof folder, "%s", place);
        step = Ready;
        answer.looked = 1;
        return;
    }
}
static void image_path(char (&path)[96], const char *before, int image) { // the names of the user's images are the ones of own_image_name in src/own.cpp
    const int i = image - scene::kOwnFirst;
    if (i < 0) snprintf(path, sizeof path, "%s%s/screensaver_%s.png", before, folder, scene::image_names[image]);
    else snprintf(path, sizeof path, "%s%s/screensaver_own_%08x_%d.%s", before, folder, (unsigned)own.id, i, i < scene::kOwnPictures ? "jpg" : "png");
}
static bool picture_there(int image) {
    char path[96];
    image_path(path, "", image);
    FILE *in = fopen(path, "rb");
    unsigned char first[4] = {};
    const bool ok = in && fread(first, 1, 4, in) == 4 && ((first[1] == 'P' && first[2] == 'N') || (first[0] == 0xff && first[1] == 0xd8));
    if (in) fclose(in);
    return ok;
}
static bool pictures_there(scene::Theme theme) { // the payload has put them into our /Temp; on the helper's thread, before drawing begins
    if (theme == scene::Clock || pictures[theme]) return true;
    for (unsigned i = 0; i < scene::ImageCount; i++) if (scene::image_used(i, theme) && !picture_there(int(i))) return false;
    return pictures[theme] = true;
}
static bool own_there(std::uint32_t id) {
    if (own.id != id || !own.mark) {
        char path[96];
        snprintf(path, sizeof path, "%s/screensaver_own_%08x.bin", folder, (unsigned)id);
        FILE *in = fopen(path, "rb");
        own.mark = 0;
        const bool ok = in && fread(&own, 1, sizeof own, in) == sizeof own;
        if (in) fclose(in);
        if (!ok || own.id != id || !scene::usable(own)) { own.mark = 0; return false; }
    }
    for (unsigned i = 0; i < own.pictures; i++) if (!picture_there(scene::kOwnFirst + int(i))) return false;
    for (unsigned l = 0; l < own.layers; l++) for (unsigned v = 0; v < own.layer[l].versions; v++) if (!picture_there(scene::kOwnFirst + scene::kOwnPictures + int(l) * scene::kOwnVersions + int(v))) return false;
    return pictures_there(scene::Theme(own.effect));
}
static void look_front() { // what is in front?
    if (!answer.looked || !items[FocusLayer]) return;
    void *exception = nullptr, *boxed = f.mono_runtime_invoke(items[FocusLayer], nullptr, nullptr, &exception);
    if (boxed && !exception) answer.front = *(std::uint32_t *)f.mono_object_unbox(boxed);
}
// Over a game, its own layer is enough. The home menu has layers of its own, and this one is above them all
static const char *layer() { return at_home(answer.front) ? "SystemOverlay" : "Game"; }
static void survey() { // only reads; the payload looks from outside where in the table the function is
    void *exception = nullptr, *path = f.mono_string_new(domain, layer());
    void *scene = f.mono_runtime_invoke(items[FindScene], nullptr, &path, &exception);
    if (exception || !scene) return;
    void *method = nullptr; // Mono looks only in the class itself, not in the ones above it
    for (void *type = f.mono_object_get_class(scene); type && !method; type = f.mono_class_get_parent(type)) method = f.mono_class_get_method_from_name(type, "OnUpdate", 0);
    if (!method) return;
    answer.code = (std::uint64_t)f.mono_compile_method(method);
    answer.table = *(std::uint64_t *)scene;
}

// ---- drawing (on the interface's own thread) ----
static bool broken;
static void *call(unsigned item, void *object, void *argument0 = nullptr, void *argument1 = nullptr, void *argument2 = nullptr, void *argument3 = nullptr) {
    void *arguments[4] = {argument0, argument1, argument2, argument3}, *exception = nullptr;
    void *result = f.mono_runtime_invoke(items[item], object, arguments, &exception);
    if (exception) { broken = true; return nullptr; }
    return result;
}
static void number(unsigned item, void *object, float v) { call(item, object, &v); }
static void *text(const char *s) { return f.mono_string_new(domain, s); }
static void *create(unsigned type) {
    void *object = f.mono_object_new(domain, items[type]);
    if (object) f.mono_runtime_object_init(object); else broken = true;
    return object;
}
static bool keep(std::uint32_t &handle, void *object) { handle = object ? f.mono_gchandle_new(object, 1) : 0; return handle != 0; }
static void *kept(std::uint32_t handle) { return handle ? f.mono_gchandle_get_target(handle) : nullptr; }
static void drop(std::uint32_t &handle) { if (handle) f.mono_gchandle_free(handle); handle = 0; }

static std::uint32_t second_now() { return std::uint32_t((now_ms() - midnight) / 1000 % 86400); }
static scene::Scene moving;
static std::uint64_t began, moved, clock_moved;
static std::uint32_t shown_minute;
static float shown_label;
static float brightness() { // OLED mode: never bright, and completely black after 20 minutes
    float b = float(wish.brightness < 5 ? 5 : wish.brightness > 100 ? 100 : wish.brightness) / 100;
    if (!wish.oled) return b;
    if (b > 0.5f) b = 0.5f;
    return b * scene::clamp01((1200.0f - float(now_ms() - began) / 1000) / 20);
}
static void set_text(void *label) {
    const std::uint32_t s = second_now(), hour = s / 3600;
    shown_minute = s / 60;
    char t[8];
    if (wish.clock == 12) snprintf(t, sizeof t, "%u:%02u", hour % 12 ? hour % 12 : 12, s / 60 % 60);
    else snprintf(t, sizeof t, "%02u:%02u", hour, s / 60 % 60);
    call(LabelText, label, text(t));
}
static void place_clock(void *label) { // now and then at another place, so that nothing burns in
    static std::uint32_t random = 0x2545f491;
    random = random * 1664525 + 1013904223 + std::uint32_t(now_ms());
    number(LabelX, label, answer.width * (0.05f + 0.70f * float(random >> 16 & 0xff) / 255));
    number(LabelY, label, answer.height * (0.05f + 0.75f * float(random >> 24) / 255));
    clock_moved = now_ms();
}
static void *image_box(const char *path, float x, float y, float w, float h) {
    void *box = create(ImageBox);
    if (!box) return nullptr;
    number(BoxX, box, x);
    number(BoxY, box, y);
    number(BoxWidth, box, w);
    number(BoxHeight, box, h);
    int stretch = 1; // of Center, Stretch, AspectInside, AspectOutside, Custom, NinePatch
    call(BoxScale, box, &stretch);
    call(BoxLoad, box, text(path));
    return box;
}
static void take_away() {
    step = TakeAway;
    const std::uint64_t t = now_us();
    void *box = kept(box_handle), *label = kept(label_handle);
    if (label) call(Remove, label); // does nothing for a widget that was never added
    if (box) call(Remove, box);     // the sprites are inside, so all go at once
    for (int i = 0; i < sprites_made; i++) {
        void *sprite = kept(sprite_handles[i]);
        if (sprite) { call(Remove, sprite); call(Dispose, sprite); }
        drop(sprite_handles[i]);
    }
    sprites_made = 0;
    if (label) call(Dispose, label);
    if (box) call(Dispose, box);
    drop(label_handle);
    drop(box_handle);
    drop(scene_handle);
    answer.remove_us = std::uint32_t(now_us() - t);
}
static bool draw() {
    broken = false;
    step = FindGame;
    void *game = call(FindScene, nullptr, text(layer()));
    if (!game || !keep(scene_handle, game)) return false;
    step = Root;
    void *root = call(GetRoot, game);
    if (!root) return false;
    step = Size;
    float size[2] = {1920, 1080};
    for (int i = 0; i < 2; i++) {
        void *boxed = call(i ? GetHeight : GetWidth, root);
        if (boxed) { const float v = *(float *)f.mono_object_unbox(boxed); if (v > 100 && v < 10000) size[i] = v; }
    }
    answer.width = size[0];
    answer.height = size[1];
    began = moved = now_ms();
    answer.boxes = answer.steps = answer.step_us = answer.step_max_us = answer.make_us = answer.draw_count = 0;
    step = MakeBox;
    char path[96];
    snprintf(path, sizeof path, "file://%s/screensaver_black.png", folder);
    void *box = image_box(path, 0, 0, size[0], size[1]);
    if (!box || !keep(box_handle, box) || broken) return false;
    call(BoxName, box, text("id_screensaver"));
    number(BoxOpacity, box, 0);
    void *label = nullptr;
    if (wish.clock) {
        step = MakeFont;
        void *font = f.mono_object_new(domain, items[UIFont]);
        int font_size = 96, zero = 0;
        if (!font) return false;
        call(FontNew, f.mono_object_unbox(font), &font_size, &zero, &zero);
        step = MakeColor;
        void *color = f.mono_object_new(domain, items[UIColor]);
        float light = 0.62f, full = 1;
        if (!color || broken) return false;
        call(ColorNew, f.mono_object_unbox(color), &light, &light, &light, &full);
        step = MakeLabel;
        label = create(Label);
        if (!label || !keep(label_handle, label)) return false;
        bool yes = true;
        call(LabelName, label, text("id_screensaver_clock"));
        call(LabelFont, label, f.mono_object_unbox(font));
        call(LabelColor, label, f.mono_object_unbox(color));
        call(LabelFitW, label, &yes);
        call(LabelFitH, label, &yes);
        number(LabelOpacity, label, shown_label = 0);
        set_text(label);
        place_clock(label);
        if (broken) return false;
    }
    moving.start(scene::Theme(wish.theme), size[0], size[1], wish.seed, &own);
    answer.make_us = std::uint32_t(now_us() - began * 1000);
    step = AddBox;
    call(Append, root, box);
    step = AddLabel;
    if (!broken && label) call(Append, root, label);
    if (broken) return false;
    step = Drawn;
    return true;
}
static float drawn_alpha[scene::kMost], drawn_width[scene::kMost], drawn_x[scene::kMost], drawn_y[scene::kMost];
static std::uint8_t drawn_image[scene::kMost];
static void move() { // once for each picture on the screen
    const std::uint64_t t = now_us();
    void *box = kept(box_handle), *label = kept(label_handle);
    const float since = float(t / 1000 - began) / 1000;
    if (since < 1.7f) number(BoxOpacity, box, scene::clamp01(since / 1.5f));
    float dt = float(t / 1000 - moved) / 1000;
    moved = t / 1000;
    if (dt > 0.1f) dt = 0.1f;
    moving.step(dt);
    if (sprites_made < moving.count) { // a few at a time, so that nothing stutters
        step = MakeSprites;
        for (int i = 0; i < 30 && sprites_made < moving.count; i++) {
            const scene::Sprite &p = moving.s[sprites_made];
            char path[96];
            image_path(path, "file://", p.image);
            void *sprite = image_box(path, drawn_x[sprites_made] = p.x, drawn_y[sprites_made] = p.y, p.w, p.h);
            if (!sprite || !keep(sprite_handles[sprites_made], sprite)) return;
            number(BoxOpacity, sprite, drawn_alpha[sprites_made] = 0);
            drawn_width[sprites_made] = p.w;
            drawn_image[sprites_made] = p.image;
            sprites_made++;
            call(Append, box, sprite);
        }
        answer.boxes = std::uint32_t(sprites_made);
        answer.make_us += std::uint32_t(now_us() - t);
        return;
    }
    step = Moving;
    const float light = brightness();
    for (int i = 0; i < sprites_made; i++) {
        const scene::Sprite &p = moving.s[i];
        if (p.every > 1 && (unsigned(i) + answer.steps) % p.every) continue;
        const float alpha = p.alpha * light, change = alpha - drawn_alpha[i];
        if (p.changes && p.image != drawn_image[i]) { // the next picture of the user, while its box cannot be seen
            char path[96];
            image_path(path, "file://", drawn_image[i] = p.image);
            call(BoxLoad, kept(sprite_handles[i]), text(path));
        }
        if (alpha <= 0.004f && drawn_alpha[i] == 0) continue; // not visible: leave it alone
        void *sprite = kept(sprite_handles[i]);
        if (p.x != drawn_x[i]) number(BoxX, sprite, drawn_x[i] = p.x);
        if (p.y != drawn_y[i]) number(BoxY, sprite, drawn_y[i] = p.y);
        if (p.resizes && p.w != drawn_width[i]) { drawn_width[i] = p.w; number(BoxWidth, sprite, p.w); number(BoxHeight, sprite, p.h); }
        if (change > 0.006f || change < -0.006f || alpha <= 0.004f) number(BoxOpacity, sprite, drawn_alpha[i] = alpha <= 0.004f ? 0 : alpha);
    }
    if (label) {
        const float period = wish.oled ? 20 : 60, at = float(now_ms() - clock_moved) / 1000;
        const float alpha = light * scene::clamp01(at / 1.2f) * scene::clamp01((period - at) / 1.2f), change = alpha - shown_label;
        if (change > 0.006f || change < -0.006f || (alpha == 0 && shown_label > 0)) number(LabelOpacity, label, shown_label = alpha);
        if (second_now() / 60 != shown_minute) set_text(label);
        if (at >= period) place_clock(label);
    }
    if (items[DrawCount] && answer.steps % 64 == 63) {
        void *boxed = call(DrawCount, kept(scene_handle));
        if (boxed) answer.draw_count = *(std::uint32_t *)f.mono_object_unbox(boxed);
    }
    const std::uint32_t took = std::uint32_t(now_us() - t);
    answer.steps++;
    answer.step_us += took;
    if (took > answer.step_max_us) answer.step_max_us = took;
}
static void frame(void *caller) {
    frames++;
    std::uint32_t expected = Wanted;
    if (state.compare_exchange_strong(expected, Drawing)) {
        if (draw()) { answer.shows++; state = Shown; }
        else { answer.failed_step = step; take_away(); state = Failed; }
    } else if (state == Shown) {
        if (stop) {
            take_away();
            step = Removed;
            state = Gone;
        } else if (caller == kept(scene_handle) || now_ms() - moved > 100) { // many scenes come by for each picture, the game's one once
            move();
            if (broken) { answer.failed_step = step; take_away(); state = Failed; }
        }
    }
}

static std::atomic<std::uint64_t> original{0};
static std::uint64_t slot;
static void hook(void *scene) {
    static std::atomic<bool> inside{false};
    if (!inside.exchange(true)) { frame(scene); inside = false; }
    ((void (*)(void *))original.load())(scene);
}
static bool swap_entry(std::uint64_t from, std::uint64_t to) { // only if the expected function is there
    return __atomic_compare_exchange_n((std::uint64_t *)slot, &from, to, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}
static void take_away_soon() {
    std::uint32_t not_begun = Wanted;
    state.compare_exchange_strong(not_begun, Idle);
    stop = 1;
}

// ---- the sound ---- all of the console at once: the way to mute one program alone is not known
static void mute(bool on) {
    if (!f.sceAudioOutSetAllMute) return;
    if (on) answer.muted = 1; // even if it reports an error: then it is switched on again later in any case
    answer.mute_result = std::uint32_t(f.sceAudioOutSetAllMute(on));
    if (!on && !answer.mute_result) answer.muted = 0;
}

// ---- controllers: everybody who is signed in ----
struct Pad { int user = -1, handle = -1; unsigned failures = 0; bool lost = false; PadWatch watch; };
static Pad pads[5];
static void find_pads() {
    int users[5] = {-1, -1, -1, -1, -1};
    f.sceUserServiceGetLoginUserIdList(users);
    f.sceUserServiceGetForegroundUser(&users[4]);
    for (int i = 0; i < 4; i++) if (users[i] == users[4]) users[4] = -1;
    for (int i = 0; i < 5; i++) {
        Pad &p = pads[i];
        if (users[i] != p.user) { p = Pad(); p.user = users[i]; }
        if (p.user == -1 || p.handle >= 0) continue;
        p.handle = f.scePadGetHandle(p.user, 0, 0); // the one the interface already uses
        if (p.handle < 0) p.handle = f.scePadOpen(p.user, 0, 0, nullptr); // never closed again
        p.watch.known = false;
        p.failures = 0;
    }
}
static bool read_pads() { // true: somebody did something
    static unsigned char data[1024]; // larger than the real structure
    bool active = false;
    std::uint32_t count = 0;
    for (Pad &p : pads) {
        if (p.handle < 0) continue;
        memset(data, 0, sizeof data);
        if (f.scePadReadState(p.handle, data)) {
            if (++p.failures > 40) { p.handle = -1; p.lost = true; } // look for it again, but leave the old one alone
            continue;
        }
        p.failures = 0;
        count++;
        answer.reads++;
        active |= p.watch.activity(data) || p.lost;
        p.lost = false;
    }
    answer.pads = count;
    return active;
}

extern "C" __attribute__((visibility("default"))) void *elf_main(void *) {
    memcpy(&f, (const void *)&helper_functions, sizeof f);
    for (unsigned i = 0; i < needed_functions; i++) if (!((void **)((char *)&f + 16))[i]) sleep_forever();
    const int channel = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (channel < 0 || bind(channel, (sockaddr *)&a, sizeof a)) sleep_forever();
    answer.magic = magic;
    answer.build = HELPER_BUILD;
    std::uint64_t asked = 0, searched = 0, previous = now_ms(), wanted_at = 0, fronted = 0, mute_tried = 0;
    bool quiet = false;
    for (;;) {
        const std::uint64_t t = now_ms();
        const bool slept = t - previous > 3000; // the console was in rest mode
        previous = t;
        const bool alone = t - asked > 5000;    // the payload is gone
        if (!alone) {
            if (t - searched > 2000) { searched = t; find_pads(); }
            if (t - fronted > 300 && state != Wanted && state != Drawing) { fronted = t; look_front(); }
            if (read_pads()) { answer.inputs++; take_away_soon(); }
        }
        if (alone || slept) take_away_soon();
        const bool silence = quiet && state == Shown && !stop;
        if (silence != bool(answer.muted) && t - mute_tried > 1000 * unsigned(answer.mute_result != 0)) { mute_tried = t; mute(silence); }
        if (state == Wanted && t - wanted_at > 3000) { // nothing calls us
            std::uint32_t not_begun = Wanted;
            if (state.compare_exchange_strong(not_begun, Failed)) answer.failed_step = AddLabel + 100;
        }
        if (answer.hooked && (state == Gone || state == Failed || state == Idle) && swap_entry((std::uint64_t)hook, original)) answer.hooked = 0;

        Message m;
        sockaddr_in from;
        socklen_t size = sizeof from;
        while (recvfrom(channel, &m, sizeof m, MSG_DONTWAIT, (sockaddr *)&from, &size) == (long)sizeof m) {
            if (m.magic != magic) continue;
            const bool mine = m.build == HELPER_BUILD, busy = state == Wanted || state == Drawing || state == Shown;
            if (mine) {
                asked = now_ms();
                quiet = m.quiet;
                if (m.command == Loud) mute(false);
                const std::uint64_t start = asked - std::uint64_t(m.day_seconds) * 1000;
                if (start - midnight + 2000 > 4000) midnight = start; // whole seconds only: do not follow the jitter
                if (m.command == Look && !answer.look_ended) { look(); answer.look_ended = 1; }
                if (m.command == Survey && answer.looked) survey();
                if (m.command == Hide) take_away_soon();
                if (m.command == Show && answer.looked && !busy && !answer.hooked && m.slot && m.expected) {
                    slot = m.slot;
                    original = m.expected;
                    wish = m;
                    answer.missing &= ~(1ull << 63);
                    if (wish.theme == scene::Own ? !own_there(wish.own) : wish.theme >= scene::ThemeCount || !pictures_there(scene::Theme(wish.theme))) { wish.theme = scene::Clock; answer.missing |= 1ull << 63; if (!wish.clock) wish.clock = 24; }
                    answer.failed_step = 0;
                    frames = 0;
                    stop = 0;
                    wanted_at = asked;
                    state = Wanted;
                    answer.hooked = swap_entry(m.expected, (std::uint64_t)hook);
                    if (!answer.hooked) { state = Failed; answer.failed_step = AddLabel + 101; }
                }
            } else if (m.command == Retire) take_away_soon();
            answer.number = m.number;
            answer.state = state;
            answer.step = step;
            answer.frames = frames;
            sendto(channel, &answer, sizeof answer, MSG_DONTWAIT, (sockaddr *)&from, sizeof from);
            if (m.command == Retire && !busy && !answer.hooked) { close(channel); sleep_forever(); }
            size = sizeof from;
        }
        usleep(alone ? 200000 : 20000);
    }
}

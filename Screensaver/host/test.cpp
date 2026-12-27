// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the real helper on a PC against a small imitation of SceShellUI, and checks settings and decisions.
#include "../src/helper.cpp"
#include "../src/saver.h"
#include <chrono>
#include <cstdlib>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>
static int bad;
static void check(bool ok, const char *what) { printf("%s %s\n", ok ? "ok   " : "WRONG", what); bad += !ok; fflush(stdout); }
static void wait_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// ---- the mailbox ----
static std::mutex lock;
static std::deque<Message> to_helper;
static Answer from_helper;
int socket(int, int, int) { return 1; }
int bind(int, sockaddr *, int) { return 0; }
long recvfrom(int, void *d, std::size_t, int, sockaddr *, socklen_t *) {
    std::lock_guard g(lock);
    if (to_helper.empty()) return -1;
    memcpy(d, &to_helper.front(), sizeof(Message));
    to_helper.pop_front();
    return sizeof(Message);
}
long sendto(int, const void *d, std::size_t n, int, sockaddr *, int) { std::lock_guard g(lock); memcpy(&from_helper, d, n); return long(n); }
static std::uint64_t day_ms = 43200000, day_since; // the time of day at day_since
static void set_time(std::uint64_t ms) { day_since = now_ms(); day_ms = ms; }
static std::uint32_t want_theme = scene::Clock, want_oled, want_clock = 24, want_quiet, want_own;
static Answer ask(Command c, std::uint64_t at = 0, std::uint64_t expect = 0) {
    static std::uint32_t n;
    Message m{};
    m.magic = magic; m.build = HELPER_BUILD; m.command = c; m.number = ++n; m.day_seconds = std::uint32_t((day_ms + now_ms() - day_since) / 1000); m.clock = want_clock; m.theme = want_theme; m.oled = want_oled; m.own = want_own; m.brightness = 100; m.seed = 5; m.quiet = want_quiet; m.slot = at; m.expected = expect;
    { std::lock_guard g(lock); to_helper.push_back(m); }
    for (int i = 0; i < 200; i++) { wait_ms(5); std::lock_guard g(lock); if (from_helper.number == n) return from_helper; }
    check(false, "the helper answers");
    return {};
}
static bool reach(State s, int ms) { for (int i = 0; i < ms / 20; i++) { if (ask(Report).state == s) return true; wait_ms(15); } return false; }

// ---- the imitation of the interface: names are methods, objects carry their properties ----
struct Object { std::uint64_t *table; std::string type; std::map<std::string, float> numbers; std::string text; Object *parent = nullptr; bool disposed = false; };
static std::set<std::string> names;
static std::vector<Object *> children;
static std::set<Object *> held;
static std::thread::id ui;
static bool wrong_thread, no_game, throw_on_add;
static int disposed;
static std::vector<void *> handles;
static std::uint64_t scene_table[400];
static Object game_scene{scene_table, "LayerScene", {}, "", nullptr, false}, root{scene_table, "RootWidget", {}, "", nullptr, false};
static float width = 1920, height = 1080;
static int updates;
static std::uint32_t front = helper::Game, draws = 3;
static std::string asked_layer;
static std::atomic<int> all_mute{0}, mute_calls{0}, mute_error{0};
static void on_update(void *) { updates++; }
static void *name(const std::string &s) { return (void *)names.insert(s).first->c_str(); }
static void *invoke(void *method, void *object, void **a, void **exception) {
    const std::string m = (const char *)method;
    Object *o = (Object *)object;
    if (m == "LayerManager.GetFocusLayer") return &front;
    if (m == "LayerManager.FindContainerSceneByPath") { asked_layer = ((Object *)a[0])->text; return no_game ? nullptr : &game_scene; }
    if (std::this_thread::get_id() != ui) wrong_thread = true;
    if (m == "Scene.get_RootWidget") return &root;
    if (m == "Scene.get_LastDrawCount") return &draws;
    if (m == "Widget.get_Width") return &width;
    if (m == "Widget.get_Height") return &height;
    if (m == "Widget.AppendChild") {
        if (throw_on_add) { *exception = &game_scene; return nullptr; }
        ((Object *)a[0])->parent = o; children.push_back((Object *)a[0]);
    } else if (m == "Widget.RemoveFromParent") { o->parent = nullptr; std::erase(children, o); }
    else if (m == "Widget.Dispose") { if (o->disposed) *exception = &game_scene; o->disposed = true; disposed++; }
    else if (m == "Label.set_Text" || m == "ImageBox.LoadAsync") o->text = ((Object *)a[0])->text;
    else if (m.find("set_X") != m.npos || m.find("set_Y") != m.npos || m.find("Width") != m.npos || m.find("Height") != m.npos || m.find("Opacity") != m.npos) {
        if (m.find("Fit") == m.npos) o->numbers[m.substr(m.find("set_") + 4)] = *(float *)a[0];
    }
    return nullptr;
}
static std::atomic<std::uint32_t> buttons{0};
static std::atomic<int> stick{128}, second_stick{128};
static std::atomic<bool> pad_broken{false};
static void fill() {
    helper::Functions h{};
    h.sceUserServiceGetForegroundUser = [](int *u) { *u = 100; return 0; };
    h.sceUserServiceGetLoginUserIdList = [](int *u) { u[0] = 100; u[1] = 200; u[2] = u[3] = -1; return 0; };
    h.scePadGetHandle = [](int user, int, int) { return user == 100 ? 1 : -1; }; // the second one has to be opened
    h.scePadOpen = [](int user, int, int, const void *) { return user == 200 ? 2 : -1; };
    h.scePadReadState = [](int pad, void *d) {
        auto *b = (unsigned char *)d;
        if (pad == 1 && pad_broken) return -1;
        const std::uint32_t v = pad == 1 ? buttons.load() : 0;
        memcpy(b, &v, 4);
        for (int i = 4; i < 8; i++) b[i] = (unsigned char)(126 + rand() % 5); // drift
        b[4] = (unsigned char)((pad == 1 ? stick : second_stick) + rand() % 5 - 2);
        b[0x4c] = 1;
        return 0;
    };
    h.mono_get_root_domain = [] { return (void *)1; };
    h.mono_thread_attach = [](void *) { return (void *)1; };
    h.mono_domain_assembly_open = [](void *, const char *) { return (void *)1; };
    h.mono_assembly_get_image = [](void *) { return (void *)1; };
    h.mono_class_from_name = [](void *, const char *, const char *n) { return name(n); };
    h.mono_class_get_method_from_name = [](void *c, const char *n, int) { // like Mono: only what the class itself declares
        return !strcmp((const char *)c, "LayerScene") ? nullptr : name(std::string((const char *)c) + "." + n); };
    h.mono_class_get_parent = [](void *c) { return !strcmp((const char *)c, "LayerScene") ? name("ContainerScene") : nullptr; };
    h.mono_class_get_property_from_name = [](void *c, const char *n) { return name(std::string((const char *)c) + "|" + n); };
    h.mono_property_get_get_method = [](void *p) { std::string s = (const char *)p; return name(s.replace(s.find('|'), 1, ".get_")); };
    h.mono_property_get_set_method = [](void *p) { std::string s = (const char *)p; return name(s.replace(s.find('|'), 1, ".set_")); };
    h.mono_runtime_invoke = [](void *m, void *o, void **a, void **e) { return invoke(m, o, a, e); };
    h.mono_string_new = [](void *, const char *s) { return (void *)new Object{nullptr, "String", {}, s, nullptr, false}; };
    h.mono_object_new = [](void *, void *c) { return (void *)new Object{nullptr, (const char *)c, {}, "", nullptr, false}; };
    h.mono_runtime_object_init = [](void *) {};
    h.mono_object_unbox = [](void *o) { return o; };
    h.mono_object_get_class = [](void *) { return name("LayerScene"); };
    h.mono_compile_method = [](void *) { return (void *)on_update; };
    h.mono_gchandle_new = [](void *o, int) { held.insert((Object *)o); handles.push_back(o); return std::uint32_t(handles.size()); };
    h.mono_gchandle_get_target = [](std::uint32_t i) { return handles[i - 1]; };
    h.mono_gchandle_free = [](std::uint32_t i) { held.erase((Object *)handles[i - 1]); };
    h.sceAudioOutSetAllMute = [](int on) { mute_calls++; if (mute_error) return mute_error.load(); all_mute = on; return 0; };
    memcpy((void *)&helper_functions, &h, sizeof h);
}

static std::atomic<bool> frozen{false};
static void start_interface() {
    set_time(43200000);
    fill();
    for (auto &e : scene_table) e = 7;
    scene_table[314] = (std::uint64_t)on_update;
    std::thread([] { ui = std::this_thread::get_id(); for (;;) { if (!frozen) ((void (*)(void *))__atomic_load_n(&scene_table[314], __ATOMIC_SEQ_CST))(&game_scene); wait_ms(2); } }).detach();
    std::thread([] { elf_main(nullptr); }).detach();
}
static void test_themes(int first, int last) {
    start_interface();
    const std::uint64_t at = (std::uint64_t)&scene_table[314], there = (std::uint64_t)on_update;
    ask(Look);
    Answer a = ask(Survey);
    for (want_theme = std::uint32_t(first); want_theme <= std::uint32_t(last); want_theme++) {
        want_clock = want_theme == scene::Snow ? 0 : 12;
        want_oled = want_theme >= scene::Fireflies;
        ask(Show, at, there);
        bool ok = reach(Shown, 1000);
        wait_ms(1200);
        std::vector<Object *> sprites;
        for (Object *c : children) if (!children.empty() && c->parent == children[0]) sprites.push_back(c);
        std::map<Object *, std::pair<float, float>> places;
        for (Object *c : sprites) places[c] = {c->numbers["Y"], c->numbers["Opacity"]};
        a = ask(Report);
        ok = ok && a.boxes == sprites.size() && int(a.boxes) == moving.count && !(a.missing >> 63) && children.size() == sprites.size() + (want_clock ? 2 : 1);
        wait_ms(700);
        int moved_ones = 0, visible = 0;
        for (Object *c : sprites) {
            const float o = c->numbers["Opacity"];
            moved_ones += places[c] != std::pair(c->numbers["Y"], o); visible += o > 0;
            ok = ok && o >= 0 && o <= (want_oled ? 0.5f : 1) && c->numbers["Width"] >= 0 && c->text.find("file://./screensaver_") == 0;
        }
        ok = ok && moved_ones * (want_theme == scene::Fireworks ? 8 : 2) > int(sprites.size()) && visible * (want_theme == scene::Fireworks ? 12 : 5) > int(sprites.size()); // most sparks wait for their turn
        if (want_oled) { began -= 1200000; wait_ms(150); for (Object *c : sprites) ok = ok && c->numbers["Opacity"] == 0; }
        const int before_end = disposed;
        const std::size_t all = children.size();
        buttons = 0x4000; wait_ms(200); buttons = 0;
        ok = ok && children.empty() && held.empty() && disposed - before_end == int(all) && reach(Gone, 500) && scene_table[314] == there;
        char what[120];
        snprintf(what, sizeof what, "%s: %d images, %d of them move, %d visible, all given back", scene::theme_names[want_theme], int(sprites.size()), moved_ones, visible);
        check(ok, what);
    }
}
static void test_own(const char *folder) { // the pictures of a user, made by the real code
    std::string unread;
    const bool made = own_build(folder, 0xabc, [](const std::string &name, const std::string &data) { FILE *f = fopen(name.c_str(), "wb"); return f && fwrite(data.data(), 1, data.size(), f) == data.size() && !fclose(f); }, unread);
    check(made, "the theme of a user is made");
    start_interface();
    const std::uint64_t at = (std::uint64_t)&scene_table[314], there = (std::uint64_t)on_update;
    ask(Look);
    want_theme = scene::Own; want_own = 0xabd; want_clock = 0;
    ask(Show, at, there); reach(Shown, 1000);
    check(ask(Report).missing >> 63 && children.size() == 2, "one that is not there: only the clock");
    ask(Hide); reach(Gone, 500); wait_ms(50);
    want_own = 0xabc;
    ask(Show, at, there);
    check(reach(Shown, 1000) && !(ask(Report).missing >> 63), "it comes");
    wait_ms(1800);
    std::vector<Object *> sprites;
    for (Object *c : children) if (!children.empty() && c->parent == children[0]) sprites.push_back(c);
    check(int(sprites.size()) == moving.count && moving.count > 912, "pictures, snow and particles");
    if (sprites.size() < 3) return;
    const std::string first = sprites[0]->text, second = sprites[1]->text;
    check(first.find("file://./screensaver_own_00000abc_") == 0 && first != second && sprites[0]->numbers["Opacity"] > 0.9f && sprites[1]->numbers["Opacity"] == 0, "one picture is seen, the next one is waiting");
    int changes = 0; bool dark = false, flash = false;
    std::string a = first, b = second;
    for (int i = 0; i < 640; i++) { // 16 seconds: three changes
        wait_ms(25);
        const float up = sprites[1]->numbers["Opacity"], low = sprites[0]->numbers["Opacity"];
        dark |= up < 0.9f && low < 0.9f && up + low * (1 - up) < 0.9f;
        if (sprites[0]->text != a) { changes++; flash |= low > 0 && up < 0.99f; a = sprites[0]->text; }
        if (sprites[1]->text != b) { changes++; flash |= up > 0; b = sprites[1]->text; }
        want_theme = scene::Own; if (i % 20 == 0) ask(Report);
    }
    check(changes >= 2 && changes <= 4 && !dark && !flash, "the pictures change without a dark moment, and only while they cannot be seen");
    buttons = 0x4000; wait_ms(200); buttons = 0;
    check(children.empty() && held.empty() && reach(Gone, 500) && scene_table[314] == there && !wrong_thread, "all given back");
}
static void test_helper() {
    start_interface();
    const std::uint64_t at = (std::uint64_t)&scene_table[314], there = (std::uint64_t)on_update;

    Answer a = ask(Look);
    check(a.looked && !a.missing, "all drawing functions looked up");
    a = ask(Survey);
    check(a.table == (std::uint64_t)scene_table && a.code == there, "the function called for each picture is found");
    wait_ms(300);
    a = ask(Report);
    check(a.pads == 2, "both controllers are read, one of them opened");
    wait_ms(500);
    check(ask(Report).inputs == a.inputs, "drift is no input");
    second_stick = 250; wait_ms(100);
    check(ask(Report).inputs > a.inputs, "the stick of the second player is an input");

    set_time(86339000); // 23:58:59, a jump as with summer time
    ask(Show, at, there);
    check(reach(Shown, 800), "black comes");
    { bool ok = children.size() == 2 && children[0]->type == "ImageBox" && children[0]->numbers["Width"] == 1920 && children[0]->numbers["Height"] == 1080 && children[0]->text.find("screensaver_black.png") != std::string::npos;
      check(ok, "black over the whole screen, clock above it"); }
    check(children.size() == 2 && children[1]->text == "23:58", "the clock is right");
    const float x = children.size() == 2 ? children[1]->numbers["X"] : 0;
    wait_ms(1300); // over the full minute
    check(children.size() == 2 && children[1]->text == "23:59", "the next minute");
    clock_moved -= 60000; wait_ms(100);
    check(children.size() == 2 && children[1]->numbers["X"] != x, "after a minute the clock is at another place");
    wait_ms(500);
    check(children.size() == 2 && children[0]->numbers["Opacity"] == 1 && children[1]->numbers["Opacity"] > 0.2f, "faded in completely");
    const int before = updates;
    wait_ms(100);
    check(updates > before, "the interface keeps running underneath");
    buttons = 0x4000; wait_ms(150);
    check(children.empty() && held.empty(), "a button takes it away within 150 ms, nothing is left behind");
    buttons = 0;
    check(reach(Gone, 500) && !ask(Report).hooked && scene_table[314] == there, "the entry is back");

    int good = 0;
    for (int i = 0; i < 20; i++) {
        ask(Show, at, there);
        const bool came = reach(Shown, 1000);
        ask(Hide);
        for (int k = 0; k < 50 && ask(Report).hooked; k++) wait_ms(5);
        good += came && children.empty() && scene_table[314] == there;
    }
    check(good == 20 && disposed == 42, "twenty times in a row, everything given back");

    scene_table[314] = 1234; // somebody else is there already
    frozen = true;
    a = ask(Show, at, there);
    check(a.state == Failed && scene_table[314] == 1234, "a foreign entry is left alone");
    scene_table[314] = there;
    ask(Show, at, there);
    check(reach(Failed, 4500) && scene_table[314] == there, "gives up if nothing calls it");
    frozen = false;
    throw_on_add = true;
    ask(Show, at, there);
    check(reach(Failed, 1000) && children.empty() && held.empty(), "an exception while drawing leaves nothing behind");
    throw_on_add = false;
    ask(Show, at, there);
    check(reach(Shown, 1000), "works again afterwards");
    wait_ms(6000); // the payload is gone
    check(children.empty() && scene_table[314] == there, "black goes away if the payload is gone");
    pad_broken = true;
    wait_ms(100); ask(Report); wait_ms(1500);
    a = ask(Report);
    check(a.pads == 1, "a lost controller is noticed");
    pad_broken = false; wait_ms(2600);
    const auto now = ask(Report);
    check(now.pads == 2 && now.inputs > a.inputs, "its return counts as an input");
    check(!wrong_thread, "drawing only on the thread of the interface");
}

static void test_home_and_sound() { // in a run of its own
    start_interface();
    const std::uint64_t at = (std::uint64_t)&scene_table[314], there = (std::uint64_t)on_update;
    ask(Look);
    wait_ms(700);
    check(ask(Report).front == helper::Game && ask(Survey).table == (std::uint64_t)scene_table && asked_layer == "Game", "over a game: the layer of the game");
    ask(Show, at, there);
    check(reach(Shown, 800) && asked_layer == "Game" && !all_mute && !mute_calls, "the sound stays on if nobody wants it off");
    ask(Hide); reach(Gone, 500); wait_ms(50);
    front = helper::TopMenu; wait_ms(700);
    check(at_home(ask(Report).front), "the home menu is noticed");
    want_quiet = 1; wait_ms(200); ask(Report); wait_ms(100);
    check(!all_mute, "without the black screen the sound stays on");
    ask(Show, at, there);
    check(reach(Shown, 800) && asked_layer == "SystemOverlay", "in the home menu: the layer above everything");
    wait_ms(100);
    check(all_mute == 1 && ask(Report).muted, "the sound is off while it is there");
    for (int i = 0; i < 30 && !ask(Report).draw_count; i++) wait_ms(100); // it looks every 64 pictures
    check(ask(Report).draw_count == 3, "the interface says that it is drawn");
    want_quiet = 0; ask(Report); wait_ms(100);
    check(!all_mute && ask(Report).state == Shown, "music starts: sound on, the picture stays");
    want_quiet = 1; ask(Report); wait_ms(100);
    check(all_mute == 1, "music ends: sound off again");
    buttons = 0x4000; wait_ms(100);
    check(!all_mute && children.empty(), "a button brings the sound back within 100 ms");
    buttons = 0; reach(Gone, 500); wait_ms(100);
    ask(Show, at, there); reach(Shown, 800); wait_ms(100);
    mute_error = -5; ask(Hide); wait_ms(300);
    check(all_mute == 1 && ask(Report).muted, "an error when switching it on is noticed");
    const int calls = mute_calls;
    mute_error = 0; wait_ms(1200);
    check(!all_mute && !ask(Report).muted && mute_calls > calls, "and tried again");
    ask(Show, at, there); reach(Shown, 800); wait_ms(100);
    const bool off = all_mute;
    wait_ms(5600); // the payload is gone
    check(off && !all_mute && children.empty(), "the sound comes back if the payload is gone");
    all_mute = 1; ask(Loud);
    check(!all_mute, "sound on after a crash");
    check(!wrong_thread, "drawing only on the thread of the interface");
}
static void test_settings() {
    const Settings d = parse_settings(settings_text(Settings{}));
    check(d.minutes == 10 && d.clock == 24 && d.theme == scene::Stars && !d.oled && d.brightness == 100 && !d.videos && d.home && !d.quiet && d.skip.empty() && d.language.empty(), "the settings file that is written has the defaults");
    const Settings s = parse_settings("\xef\xbb\xbfminutes = 2,5\r\nclock=no\r\nvideos = yes\r\nnever_in = PPSA12345 , CUSA00001\r\n");
    check(s.minutes == 2.5 && !s.clock && s.videos && s.skip == std::vector<std::string>({"PPSA12345", "CUSA00001"}), "Windows line ends, comma, list");
    Settings all;
    bool same = true;
    for (int i = 0; i <= int(scene::ThemeCount); i++) {
        all.theme = i == int(scene::ThemeCount) ? kChanging : i; all.minutes = i * 1.5; all.oled = i & 1; all.videos = i & 2; all.home = i & 1; all.quiet = i & 2; all.clock = i % 3 * 12; all.brightness = 25 + i; all.language = language_codes[i % LanguageCount]; all.skip = {"PPSA12345", "CUSA00001"};
        const Settings b = parse_settings(settings_text(all));
        same &= b.theme == all.theme && b.minutes == all.minutes && b.oled == all.oled && b.videos == all.videos && b.home == all.home && b.quiet == all.quiet && b.clock == all.clock && b.brightness == all.brightness && b.language == all.language && b.skip == all.skip;
    }
    check(same, "everything survives saving and reading");
    check(parse_settings("clock = yes\ntheme = nonsense\nlanguage = xx\nbrightness = 900\nnever_in = <b>,PPSA1").clock == 24 && parse_settings("theme = nonsense").theme == scene::Stars && parse_settings("language = xx").language.empty() && parse_settings("brightness = 900").brightness == 100 &&
          parse_settings("never_in = <b>,PPSA1").skip.empty(), "nonsense in single lines");
    check(parse_settings("minutes = -3").minutes == 10 && parse_settings("minutes = abc").minutes == 10 && parse_settings("minutes = 0").minutes == 0, "nonsense keeps the default, 0 is off");
    check(!allowed(d, "PPSA1", is_video_app(65536, "")) && allowed(d, "PPSA1", is_video_app(0, "")) && allowed(d, "", is_video_app(-1, "")), "video apps are left out, games and unknown titles not");
    check(is_video_app(-1, "gde") && !is_video_app(-1, "gd"), "the same for PS4 titles");
    check(parse_settings("minuten = 1\nvideos = nein\n").home && !parse_settings("home = nein").home && parse_settings("stumm = ja").quiet, "a file of version 1.0: also in the home menu, with sound");
    // Every theme, written by the settings_text of version 1.1.0
    const char *const german[] = {"uhr", "sterne", "schnee", "regen", "gluehwuermchen", "polarlicht", "glut", "wechselnd"};
    bool taken = true;
    for (int i = 0; i <= 7; i++) {
        const std::string yes = i & 1 ? "ja" : "nein", no = i & 1 ? "nein" : "ja";
        const Settings b = parse_settings("# Bildschirmschoner für die PS5. Am einfachsten im Menü ändern. Änderungen hier gelten nach ein paar Sekunden.\n\n# Nach so vielen Minuten ohne Eingabe geht er an (0 = aus, höchstens 1440)\nminuten = 1.5\n\n"
            "# uhr, sterne, schnee, regen, gluehwuermchen, polarlicht, glut oder wechselnd\nthema = " + std::string(german[i]) + "\n\n# Uhrzeit: 24, 12 oder nein\nuhr = " + (i & 1 ? "nein" : "12") + "\n\n# 5 bis 100 Prozent\nhelligkeit = 50\n\noled = " + yes +
            "\n\n# Auch im Home-Menü angehen, ohne Spiel\nhome = " + no + "\n\nstumm = " + yes + "\n\nvideos = " + no + "\n\nnicht_bei = PPSA12345, CUSA00001\n\nsprache = pl\n");
        const Settings c = parse_settings(settings_text(b)); // as it is taken over
        for (const Settings &x : {b, c}) taken &= x.theme == (i == 7 ? kChanging : i) && x.minutes == 1.5 && x.clock == (i & 1 ? 0 : 12) && x.brightness == 50 && x.oled == bool(i & 1) && x.home == !(i & 1) && x.quiet == bool(i & 1) && x.videos == !(i & 1) && x.language == "pl" && x.skip == all.skip;
    }
    check(taken, "the German file of version 1.1.0 is taken over completely");
    const std::string now = settings_text(all);
    bool english = true;
    for (const char *w : {"minuten", "thema", "helligkeit", "stumm", "sprache", "nicht_bei", "nein", " ja", "ä", "ö", "ü", "ß"}) english &= now.find(w) == now.npos;
    check(english, "the new file is in English");
    check(place(false, 7) == 7 && place(true, 7) == kHome && place(true, -5) == kHome && !place(false, -5), "game, game behind the home menu, no game, nothing");
    check(music_state("{\"paused\":false}") == 1 && music_state("{\"paused\":true}") == 0 && music_state("") == -1, "is music playing?");
    check(!allowed(s, "PPSA12345", false) && allowed(s, "PPSA99999", true), "own list");
}
static void test_automatic() {
    Automatic a;
    double t = 0, shown_at = -1;
    const auto run = [&](double until, int app, bool may, bool ready, double minutes) { for (; t < until && shown_at < 0; t += 0.05) if (a.step(t, false, app, may, ready, false, minutes) == Automatic::Show) shown_at = t; };
    run(700, 0, true, true, 10); check(shown_at < 0, "never if nothing is in front");
    run(1200, 5, true, true, 10); check(shown_at < 0, "the time starts with the game");
    a.step(t, true, 5, true, true, false, 10); const double pressed = t;
    run(3000, 5, true, true, 10); check(shown_at > pressed + 599 && shown_at < pressed + 601, "ten minutes after the last input");
    check(a.step(t, false, 5, true, true, true, 10) == Automatic::None, "stays");
    check(a.step(t, true, 5, true, true, true, 10) == Automatic::Hide, "goes at an input");
    check(a.step(t, false, 6, true, true, true, 10) == Automatic::Hide, "goes when the game changes");
    shown_at = -1; const double home = t; run(t + 700, kHome, true, true, 10); check(shown_at > home + 599 && shown_at < home + 601, "in the home menu, too: the time starts there");
    check(a.step(t, false, 6, true, true, true, 10) == Automatic::Hide, "goes when a game comes to the front");
    shown_at = -1; run(t + 700, kHome, false, true, 10); check(shown_at < 0, "not in the home menu if that is switched off");
    shown_at = -1; run(t + 700, 6, false, true, 10); check(shown_at < 0, "not for a video app");
    run(t + 700, 6, true, false, 10); check(shown_at < 0, "not without a readable controller");
    run(t + 700, 6, true, true, 0); check(shown_at < 0, "not when switched off");
    check(a.step(t + 9000, false, 6, true, true, false, 10) == Automatic::None, "not right after rest mode");
}
int main(int argc, char **argv) {
    const std::string part = argc > 1 ? argv[1] : "";
    if (part == "helper") test_helper(); else if (part == "home") test_home_and_sound(); else if (part == "themes") test_themes(atoi(argv[2]), atoi(argv[3])); else if (part == "own") test_own(argv[2]); else { test_settings(); test_automatic(); }
    printf("%s\n", bad ? "FAILED" : "PASSED");
    fflush(stdout);
    _Exit(bad ? 1 : 0);
}

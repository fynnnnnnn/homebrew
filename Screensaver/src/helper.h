// SPDX-License-Identifier: GPL-3.0-or-later
// Contract between the payload and its helper inside SceShellUI (UDP on 127.0.0.1).
#pragma once
#include <cstdint>

namespace helper {
constexpr std::uint16_t port = 9315;
constexpr std::uint32_t magic = 0x53435256; // "SCRV"
// Report: only ask. Look: find the drawing functions. Survey: find the function called for each picture.
// Show / Hide: the black screen. Retire: give the port to a newer helper and sleep for good. Loud: sound on, whatever was before.
enum Command : std::uint32_t { Report = 1, Look, Survey, Show, Hide, Retire, Loud };
enum State : std::uint32_t { Idle = 0, Wanted, Drawing, Shown, Gone, Failed };
// What is in front: LayerManager.FocusLayer of the interface. TopMenu is the home menu, ShellApp a part of the system such as the settings
enum Front : std::uint32_t { Unknown = 0, Game, TopMenu, ShellApp };
inline bool at_home(std::uint32_t front) { return front == TopMenu || front == ShellApp; }

// Both have a fixed size, so that a helper of any later build understands Retire
struct alignas(128) Message {
    std::uint32_t magic, build, command, number;
    std::uint32_t day_seconds, clock;  // the time of day; 0 no clock, 24 or 12 hours
    std::uint32_t theme, brightness, oled, seed; // see scene.h; percent
    std::uint64_t slot, expected;      // Show: the entry in the table of virtual functions, and what must be there
    std::uint32_t own;                 // theme scene::Own: which one, see src/own.h
    std::uint32_t quiet;               // in every message: no sound of the console while the black screen is there
};
struct alignas(128) Answer {
    std::uint32_t magic, build, number;
    std::uint32_t inputs, reads;  // counters since the helper was loaded
    std::uint32_t pads;           // controllers it can read at the moment
    std::uint32_t state, step, failed_step, shows;
    std::uint32_t look_ended, looked, hooked, frames;
    std::uint64_t missing;        // one bit for each entry of wanted
    std::uint64_t table, code;    // Survey: the table of the game's scene, and its OnUpdate
    float width, height;
    std::uint32_t boxes, steps, step_us, step_max_us, make_us, remove_us; // how much time drawing takes; step_us: all together
    std::uint32_t front;          // see Front
    std::uint32_t muted, mute_result; // the sound is off because of us; what the console said to the last change
    std::uint32_t draw_count;     // of the scene we are in, from the interface itself: 0 if it is not on the screen
};
static_assert(sizeof(Message) == 128 && sizeof(Answer) == 128);

// Functions of SceShellUI. The payload finds them and writes the addresses into the helper before loading it.
#define HELPER_FUNCTIONS(F) \
    F("libSceUserService.sprx", int, sceUserServiceGetForegroundUser, (int *)) \
    F("libSceUserService.sprx", int, sceUserServiceGetLoginUserIdList, (int *)) \
    F("libScePad.sprx", int, scePadGetHandle, (int, int, int)) \
    F("libScePad.sprx", int, scePadOpen, (int, int, int, const void *)) \
    F("libScePad.sprx", int, scePadReadState, (int, void *)) \
    F("", void *, mono_get_root_domain, ()) \
    F("", void *, mono_thread_attach, (void *)) \
    F("", void *, mono_domain_assembly_open, (void *, const char *)) \
    F("", void *, mono_assembly_get_image, (void *)) \
    F("", void *, mono_class_from_name, (void *, const char *, const char *)) \
    F("", void *, mono_class_get_method_from_name, (void *, const char *, int)) \
    F("", void *, mono_class_get_property_from_name, (void *, const char *)) \
    F("", void *, mono_property_get_get_method, (void *)) \
    F("", void *, mono_property_get_set_method, (void *)) \
    F("", void *, mono_runtime_invoke, (void *, void *, void **, void **)) \
    F("", void *, mono_string_new, (void *, const char *)) \
    F("", void *, mono_object_new, (void *, void *)) \
    F("", void, mono_runtime_object_init, (void *)) \
    F("", void *, mono_object_unbox, (void *)) \
    F("", void *, mono_object_get_class, (void *)) \
    F("", void *, mono_class_get_parent, (void *)) \
    F("", void *, mono_compile_method, (void *)) \
    F("", std::uint32_t, mono_gchandle_new, (void *, int)) \
    F("", void *, mono_gchandle_get_target, (std::uint32_t)) \
    F("", void, mono_gchandle_free, (std::uint32_t)) \
    F("libSceAudioOut.sprx", int, sceAudioOutSetAllMute, (int))
struct Functions {
    unsigned char mark[16];
#define F(library, result, name, arguments) result (*name) arguments;
    HELPER_FUNCTIONS(F)
#undef F
};
struct FunctionName { const char *library, *name; }; // no library: Mono, the .NET runtime of the interface
inline const FunctionName function_names[] = {
#define F(library, result, name, arguments) {library, #name},
    HELPER_FUNCTIONS(F)
#undef F
};
constexpr unsigned function_count = sizeof function_names / sizeof *function_names;
static_assert(sizeof(Functions) == 16 + function_count * 8);
constexpr unsigned needed_functions = function_count - 1; // without the last one, there is only no way to mute
#define HELPER_MARK {0x6d, 0xa7, 0x12, 0xd8, 0x55, 0x6b, 0xf0, 0x81, 0x2c, 0x99, 0x4d, 0xe3, 0x70, 0xbe, 0x05, 0x1f}

// Classes and methods of the interface. kind: c class, m method, g getter, s setter
struct Want { char kind; const char *type, *name; int arguments; };
enum Item : unsigned {
    LayerManager, Scene, Widget, ImageBox, Label, UIFont, UIColor,
    FindScene, GetRoot, Append, Remove, Dispose, GetWidth, GetHeight,
    BoxName, BoxX, BoxY, BoxWidth, BoxHeight, BoxOpacity, BoxScale, BoxLoad,
    LabelName, LabelX, LabelY, LabelOpacity, LabelText, LabelFont, LabelColor, LabelFitW, LabelFitH, FontNew, ColorNew,
    FocusLayer, DrawCount,
    ItemCount, NeededItems = FocusLayer // without the others: only over games, as before
};
#define PUI2 "Sce.PlayStation.PUI.UI2"
inline const Want wanted[ItemCount] = {
    {'c', "Sce.Vsh.ShellUI.AppSystem", "LayerManager", 0}, {'c', PUI2, "Scene", 0}, {'c', PUI2, "Widget", 0},
    {'c', PUI2, "ImageBox", 0}, {'c', PUI2, "Label", 0}, {'c', PUI2, "UIFont", 0}, {'c', "Sce.PlayStation.PUI", "UIColor", 0},
    {'m', "LayerManager", "FindContainerSceneByPath", 1}, {'g', "Scene", "RootWidget", 0},
    {'m', "Widget", "AppendChild", 1}, {'m', "Widget", "RemoveFromParent", 0}, {'m', "Widget", "Dispose", 0}, {'g', "Widget", "Width", 0}, {'g', "Widget", "Height", 0},
    {'s', "ImageBox", "Name", 0}, {'s', "ImageBox", "X", 0}, {'s', "ImageBox", "Y", 0}, {'s', "ImageBox", "Width", 0}, {'s', "ImageBox", "Height", 0}, {'s', "ImageBox", "Opacity", 0}, {'s', "ImageBox", "ImageScaleType", 0}, {'m', "ImageBox", "LoadAsync", 1},
    {'s', "Label", "Name", 0}, {'s', "Label", "X", 0}, {'s', "Label", "Y", 0}, {'s', "Label", "Opacity", 0}, {'s', "Label", "Text", 0}, {'s', "Label", "Font", 0}, {'s', "Label", "TextColor", 0},
    {'s', "Label", "FitWidthToText", 0}, {'s', "Label", "FitHeightToText", 0}, {'m', "UIFont", ".ctor", 3}, {'m', "UIColor", ".ctor", 4},
    {'m', "LayerManager", "GetFocusLayer", 0}, {'g', "Scene", "LastDrawCount", 0},
};
// What the helper is doing, for the log. Steps up to 39 are the entries of wanted.
enum Step : std::uint32_t { Domain = 40, Attach, OpenPui, OpenAppSystem, Picture, Ready, FindGame, Root, Size, MakeBox, LoadBox, MakeFont, MakeColor, MakeLabel, AddBox, AddLabel, Drawn, Text, TakeAway, Removed, MakeSprites, Moving };
inline const char *const step_names[] = {"Domain", "Attach", "OpenPui", "OpenAppSystem", "Picture", "Ready", "FindGame", "Root", "Size", "MakeBox", "LoadBox", "MakeFont",
                                         "MakeColor", "MakeLabel", "AddBox", "AddLabel", "Drawn", "Text", "TakeAway", "Removed", "MakeSprites", "Moving"};
static_assert(unsigned(ItemCount) <= unsigned(Domain));
inline const char *step_name(std::uint32_t s) {
    if (s < ItemCount) return wanted[s].name;
    return s >= Domain && s <= Moving ? step_names[s - Domain] : "-";
}
}

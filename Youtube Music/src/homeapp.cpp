// SPDX-License-Identifier: GPL-3.0-or-later
// The tile works like the ones of Payload Manager and miami-ytradio: a folder in /user/app with
// param.json (deeplinkUri) and icon0.png, registered with sceAppInstUtilAppInstallTitleDir. No package, no kstuff.
#include "homeapp.h"
#include "app_icon.gen.h"
#include "files.h"
#include "lang.h"
#include "yt/log.hpp"
#include "../vendor/qrcodegen/qrcodegen.h"
#include <cstdio>
#include <cstring>
#include <mutex>

static const char kInstalled[] = "installed", kNone[] = "not installed";
static std::mutex state_mutex;
static std::string state = kNone;
static void set_state(const std::string &s) { std::lock_guard<std::mutex> l(state_mutex); state = s; }
std::string home_app_state() { std::lock_guard<std::mutex> l(state_mutex); return state; }
bool home_app_installed() { return home_app_state() == kInstalled; }
std::string app_icon_png() { return std::string((const char *)APP_ICON, sizeof APP_ICON); }

#ifdef VI_YTM_HOST // PC test: only the file that remembers it
static const char kDone[] = "ytmusic-data/app-registered";
void home_app_check(int) { set_state(load_file(kDone).empty() ? kNone : kInstalled); }
bool home_app_install(int) { set_state(store_file(kDone, "1") ? kInstalled : "failed"); return home_app_installed(); }
bool home_app_remove() { set_state(kNone); return true; }
bool home_app_takes_all() { return true; }
#else
#include <ps5/kernel.h>
#include <ps5/nid.h>
#include <sys/stat.h>
#include <unistd.h>
extern "C" {
int sceAppInstUtilInitialize(void);
int sceAppInstUtilTerminate(void);
int sceAppInstUtilAppInstallAll(void *);
}
static std::mutex work; // one change at a time
static const char kId[] = "YTMU00001", kFolder[] = "/user/app/YTMU00001/sce_sys", kDone[] = "/data/ytmusic/app-registered";

static bool report(const char *what, int rc) {
    yt::log::line("tile: %s: %08x", what, (unsigned)rc);
    char b[96];
    snprintf(b, sizeof b, "failed %s: %08x", what, (unsigned)rc);
    if (rc) set_state(b);
    return !rc;
}
// Looked up at run time, so the app also starts on firmwares that lack it
static intptr_t function(const char *name) {
    uint32_t lib = 0;
    char nid[12]{};
    return kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &lib) || !nid_encode(name, nid) ? 0 : kernel_dynlib_resolve(-1, lib, nid);
}
using InstallOne = int (*)(const char *, const char *, void *); // missing on 14.40
static InstallOne install_one() { static const InstallOne f = (InstallOne)function("sceAppInstUtilAppInstallTitleDir"); return f; }
bool home_app_takes_all() { return !install_one(); }

static std::string param_json(int port) {
    return std::string("{\"applicationCategoryType\":65536,\"titleId\":\"") + kId + "\",\"deeplinkUri\":\"http://127.0.0.1:" + std::to_string(port) +
        "/\",\"localizedParameters\":{\"defaultLanguage\":\"en-US\",\"en-US\":{\"titleName\":\"YT Music (Homebrew)\"},\"de-DE\":{\"titleName\":\"YT Music (Homebrew)\"}}}";
}
void home_app_check(int port) {
    struct stat st; // older versions left the file that remembers it empty: only its existence counts
    set_state(load_file(std::string(kFolder) + "/param.json") == param_json(port) && !stat(kDone, &st) ? kInstalled : kNone);
}
bool home_app_install(int port) {
    std::lock_guard<std::mutex> l(work);
    if (home_app_installed()) return true;
    const std::string dir = kFolder;
    mkdir(dir.substr(0, dir.rfind('/')).c_str(), 0755);
    mkdir(kFolder, 0755);
    if (!store_file(dir + "/param.json", param_json(port)) || !store_file(dir + "/icon0.png", app_icon_png())) { set_state("cannot write " + dir); yt::log::line("tile: cannot write %s", kFolder); return false; }
    if (!report("sceAppInstUtilInitialize", sceAppInstUtilInitialize())) return false;
    // Without the function for a single folder, the one that registers every folder in /user/app is used, as in Payload
    // Manager. The page says so before.
    const InstallOne one = install_one();
    const int rc = one ? one(kId, "/user/app/", nullptr) : sceAppInstUtilAppInstallAll(nullptr);
    sceAppInstUtilTerminate();
    if (!report(one ? "sceAppInstUtilAppInstallTitleDir" : "sceAppInstUtilAppInstallAll", rc)) return false;
    store_file(kDone, "1");
    set_state(kInstalled);
    return true;
}
bool home_app_remove() {
    std::lock_guard<std::mutex> l(work);
    struct stat st;
    if (stat(kFolder, &st)) { set_state(kNone); return true; }
    const auto uninstall = (int (*)(const char *, int *))function("sceAppInstUtilAppUnInstall");
    if (!uninstall) return report("sceAppInstUtilAppUnInstall is missing", -1);
    if (!report("sceAppInstUtilInitialize", sceAppInstUtilInitialize())) return false;
    int detail = 0;
    const int rc = uninstall(kId, &detail); // only ever this one id
    sceAppInstUtilTerminate();
    if (!report("sceAppInstUtilAppUnInstall", rc)) return false;
    set_state(kNone);
    return true;
}
#endif

static std::string qr_svg(const std::string &text) {
    uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
    if (!qrcodegen_encodeText(text.c_str(), tmp, qr, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) return {};
    const int n = qrcodegen_getSize(qr), w = n + 8;
    std::string p;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++)
        if (qrcodegen_getModule(qr, x, y)) p += "M" + std::to_string(x + 4) + "," + std::to_string(y + 4) + "h1v1h-1z";
    return "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 " + std::to_string(w) + " " + std::to_string(w) +
           "' shape-rendering='crispEdges'><rect width='100%' height='100%' fill='#fff'/><path d='" + p + "'/></svg>";
}
std::string app_page(const std::string &ip, int port, const std::string &code) {
    const std::string url = "http://" + (ip.empty() ? std::string("PS5-IP") : ip) + ":" + std::to_string(port) + "/";
    return std::string("<!doctype html><html lang='") + ui_code() + "'><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>YT Music</title><style>"
        "body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;gap:72px;background:#0f0f11;color:#f4f4f5;font:24px/1.45 system-ui,sans-serif}"
        ".qr{width:400px;height:400px;border-radius:20px;overflow:hidden;flex:none}h1{font-size:48px;margin:0 0 12px}p{margin:0 0 20px;max-width:640px;color:#c9c9cf}"
        "b{display:block;font-size:34px;color:#fff;margin-top:6px}a{display:inline-block;margin-top:16px;padding:16px 30px;border-radius:999px;background:#f4f4f5;color:#111;text-decoration:none;font-weight:600}"
        "a:focus,a:hover{outline:4px solid #ff4d5e;outline-offset:3px}</style>" +
        (ip.empty() ? std::string() : "<div class='qr'>" + qr_svg(url + (code.empty() ? "" : "#pair=" + code)) + "</div>") + "<div><h1>YT Music</h1><p>" +
        L("QR-Code mit dem Handy scannen oder diese Adresse öffnen. Das Gerät muss im selben WLAN sein.", "Scan the QR code with your phone or open this address. The device must be on the same Wi-Fi.") +
        "<b>" + url + "</b>" + (code.empty() ? std::string() : std::string("<b>") + L("Code: ", "Code: ") + code + "</b>") + "</p><a href='/' autofocus>" + L("Direkt auf der PS5 bedienen", "Use it here on the PS5") + "</a></div></html>";
}

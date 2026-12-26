// SPDX-License-Identifier: GPL-3.0-or-later
// The tile works like the ones of Payload Manager and miami-ytradio: a folder in /user/app with
// param.json (deeplinkUri) and icon0.png, registered with sceAppInstUtilAppInstallTitleDir. No package, no kstuff.
#include "homeapp.h"
#include "app_icon.gen.h"
#include "lang.h"
#include "yt/log.hpp"
#include "../vendor/qrcodegen/qrcodegen.h"
#include <cstdio>
#include <cstring>
#include <mutex>

static std::mutex state_mutex;
static std::string state = "not installed";
static void set_state(const std::string &s) { std::lock_guard<std::mutex> l(state_mutex); state = s; }
std::string home_app_state() { std::lock_guard<std::mutex> l(state_mutex); return state; }
std::string app_icon_png() { return std::string((const char *)APP_ICON, sizeof APP_ICON); }

#ifdef VI_YTM_HOST
void home_app_install(int) { set_state("PC test"); }
#else
#include <ps5/kernel.h>
#include <sys/stat.h>
#include <unistd.h>
extern "C" {
int sceAppInstUtilInitialize(void);
int sceAppInstUtilTerminate(void);
int sceAppInstUtilAppInstallAll(void *);
}

static bool same_file(const std::string &path, const std::string &want) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    std::string have;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) have.append(b, n);
    fclose(f);
    return have == want;
}
static bool write_file(const std::string &path, const std::string &body) {
    FILE *f = fopen((path + ".tmp").c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(body.data(), 1, body.size(), f) == body.size();
    if (fclose(f)) ok = false;
    return ok && !rename((path + ".tmp").c_str(), path.c_str());
}
static void report(const char *what, int rc) {
    char b[96];
    snprintf(b, sizeof b, "%s %s: %08x", rc ? "failed" : "installed", what, (unsigned)rc);
    set_state(b);
    yt::log::line("tile: %s", b);
}
void home_app_install(int port) {
    const char *id = "YTMU00001", *done = "/data/ytmusic/app-registered";
    const std::string dir = std::string("/user/app/") + id, sys = dir + "/sce_sys";
    const std::string param = std::string("{\"applicationCategoryType\":65536,\"titleId\":\"") + id + "\",\"deeplinkUri\":\"http://127.0.0.1:" + std::to_string(port) +
        "/\",\"localizedParameters\":{\"defaultLanguage\":\"en-US\",\"en-US\":{\"titleName\":\"YT Music (Homebrew)\"},\"de-DE\":{\"titleName\":\"YT Music (Homebrew)\"}}}";
    struct stat st;
    if (same_file(sys + "/param.json", param) && same_file(sys + "/icon0.png", app_icon_png()) && !stat(done, &st)) { set_state("installed"); return; }
    mkdir(dir.c_str(), 0755);
    mkdir(sys.c_str(), 0755);
    if (!write_file(sys + "/param.json", param) || !write_file(sys + "/icon0.png", app_icon_png())) { set_state("cannot write " + sys); yt::log::line("tile: cannot write %s", sys.c_str()); return; }
    int rc = sceAppInstUtilInitialize();
    if (rc) { report("sceAppInstUtilInitialize", rc); return; }
    // Newer firmwares no longer have the function for a single folder (it is missing on 14.40): there, as in Payload
    // Manager, the one that registers every folder in /user/app is used. Looked up by its id, so the app starts anywhere.
    uint32_t lib = 0;
    int (*one)(const char *, const char *, void *) = nullptr;
    if (!kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &lib)) one = (int (*)(const char *, const char *, void *))kernel_dynlib_resolve(-1, lib, "Wudg3Xe3heE");
    rc = one ? one(id, "/user/app/", nullptr) : sceAppInstUtilAppInstallAll(nullptr);
    sceAppInstUtilTerminate();
    report(one ? "sceAppInstUtilAppInstallTitleDir" : "sceAppInstUtilAppInstallAll", rc);
    if (!rc) if (FILE *f = fopen(done, "w")) fclose(f);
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

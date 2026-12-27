// SPDX-License-Identifier: GPL-3.0-or-later
// The deep link and the layout of the notification come from BrowserPS5 (poc/browser/side_card.c, GPL-3.0) and XPS5.
// Nothing is injected into the system interface: both are regular features of the console.
#include "console.h"
#include "json.h"
#include "lang.h"
#include "yt/log.hpp"
#include <cstdio>
#include <ctime>

static std::string percent(const std::string &in) {
    std::string o;
    for (unsigned char c : in) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += char(c);
        else { char b[4]; snprintf(b, sizeof b, "%%%02X", c); o += b; }
    }
    return o;
}
static std::string notice_json(const std::string &text, int port) {
    const std::string page = "http://127.0.0.1:" + std::to_string(port) + "/?card=1";
    const std::string link = "pscontrolcenter:main?target=action-card&type=ActionCardWebBrowser&mode=selected&anchor=" +
        percent("{\"vertical\":\"center\",\"horizontal\":\"center\"}") + "&param=" +
        percent("{\"url\":" + json_quote(page) + ",\"userAgent\":\"\",\"enableSplitScreen\":true,\"enablePinP\":true}");
    const std::string icon = "{\"type\":\"Url\",\"parameters\":{\"url\":\"http://127.0.0.1:" + std::to_string(port) + "/icon.png\"}}";
    const time_t now = time(nullptr);
    tm t{};
#ifdef _WIN32
    gmtime_s(&t, &now);
#else
    gmtime_r(&now, &t);
#endif
    char when[40];
    strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S.000Z", &t);
    return "{\"rawData\":{\"viewTemplateType\":\"InteractiveToastTemplateB\",\"channelType\":\"Downloads\",\"useCaseId\":\"IDC\",\"toastOverwriteType\":\"Always\","
        "\"isImmediate\":true,\"priority\":100,\"viewData\":{\"icon\":" + icon + ",\"message\":{\"body\":\"YT Music\"},\"subMessage\":{\"body\":" + json_quote(text) +
        "},\"actions\":[{\"actionName\":" + json_quote(L("Öffnen", "Open")) + ",\"actionType\":\"DeepLink\",\"defaultFocus\":true,\"parameters\":{\"actionUrl\":" + json_quote(link) + "}}]},"
        "\"platformViews\":{\"previewDisabled\":{\"viewData\":{\"icon\":" + icon + ",\"message\":{\"body\":\"YT Music\"}}}}},"
        "\"createdDateTime\":\"" + when + "\",\"localNotificationId\":\"" + std::to_string((long long)now) + "\"}";
}

#ifdef VI_YTM_HOST
void console_notify(const std::string &) {}
bool card_notice(const std::string &text, int port) { yt::log::line("card: %zu bytes", notice_json(text, port).size()); return true; }
#else
#include <ps5/kernel.h>
#include <unistd.h>
struct NotifyRequest { char head[45]; char message[3075]; };
extern "C" int sceKernelSendNotificationRequest(int, NotifyRequest *, size_t, int);
extern "C" int sceKernelLoadStartModule(const char *path, size_t argc, const void *argv, uint32_t flags, void *opt, int *res);

void console_notify(const std::string &text) { // not logged: it names songs and the address
    NotifyRequest r{};
    snprintf(r.message, 1024, "%s", text.c_str());
    sceKernelSendNotificationRequest(0, &r, sizeof r, 0);
}
bool card_notice(const std::string &text, int port) {
    // Looked up at run time: if a firmware lacks the library, the app still works
    using Send = int (*)(int, bool, const char *);
    static const Send send = [] {
        uint32_t lib = 0;
        for (const char *dir : {"/system/common/lib/", "/system/priv/lib/", "/system_ex/common_ex/lib/"}) {
            sceKernelLoadStartModule((std::string(dir) + "libSceNotification.sprx").c_str(), 0, nullptr, 0, nullptr, nullptr);
            if (!kernel_dynlib_handle(getpid(), "libSceNotification.sprx", &lib) && lib) return (Send)kernel_dynlib_dlsym(getpid(), lib, "sceNotificationSend");
        }
        return (Send) nullptr;
    }();
    if (!send) { yt::log::line("card: sceNotificationSend not available"); return false; }
    const int rc = send(0xfe, true, notice_json(text, port).c_str());
    yt::log::line("card: notification sent, result %x", (unsigned)rc);
    return rc >= 0;
}
#endif

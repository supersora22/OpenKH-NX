// OpenKH-NX: OpenKH mod manager for KINGDOM HEARTS HD 1.5+2.5 ReMIX on Nintendo Switch.
// Author: supersora22
#include <switch.h>
#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include "ui/app.h"
#include "roots.inc"

#ifndef __SWITCH2__
// IFileSystemProxy::OpenDataStorageWithProgramIndex [7.0.0+]; libnx doesn't include it
static Result openStorageByIndex(FsStorage* out, u8 index) {
    return serviceDispatchIn(fsGetServiceSession(), 205, index, .out_num_objects = 1, .out_objects = &out->s);
}

// Mounts the game's original files as "game:". Returns the reason if it can't.
// What the console answers to each attempt is saved in lectura.txt.
static std::string mountGame(const Game& g, const std::string& log) {
    u64 program = 0;
    svcGetInfo(&program, InfoType_ProgramId, CUR_PROCESS_HANDLE, 0);
    const u64 wanted = g.program();
    AppletType type = appletGetAppletType();
    u32 v = hosversionGet();
    std::string t = std::string(g.title) + fmt(": program %016llX, type %d, firmware %d.%d.%d, atmosphere %d\n", (unsigned long long)program, (int)type, HOSVER_MAJOR(v), HOSVER_MINOR(v), HOSVER_MICRO(v), (int)hosversionIsAtmosphere());
    bool ok = false;
    auto check = [&](const char* name, Result rc, bool fsdev) {
        if (R_SUCCEEDED(rc)) {
            ok = fileExists(std::string("game:/") + g.first() + ".hed");
            t += fmt("%s: %s\n", name, ok ? "ok" : "opens, but it isn't the game");
            if (!ok) { if (fsdev) fsdevUnmountDevice("game"); else romfsUnmount("game"); }
        } else t += fmt("%s: %04d-%04d\n", name, 2000 + R_MODULE(rc), R_DESCRIPTION(rc));
        return ok;
    };
    auto byIndex = [&] {
        FsStorage st;
        Result rc = openStorageByIndex(&st, g.index);
        return R_SUCCEEDED(rc) ? romfsMountFromStorage(st, 0, "game") : rc;
    };
    auto asFolder = [&] {
        FsFileSystem fs;
        Result rc = fsOpenDataFileSystemByProgramId(&fs, wanted);
        if (R_FAILED(rc)) return rc;
        if (fsdevMountDevice("game", fs) < 0) { fsFsClose(&fs); return (Result)MAKERESULT(Module_Libnx, LibnxError_OutOfMemory); }
        return (Result)0;
    };
    (program == wanted && check("own", romfsMountFromCurrentProcess("game"), false)) || check("index", byIndex(), false) ||
        check("program", romfsMountDataStorageFromProgram(wanted, "game"), false) || check("folder", asFolder(), true) ||
        (program != wanted && check("own", romfsMountFromCurrentProcess("game"), false));
    try { mkdirs(log.substr(0, log.rfind('/')));
        if (fileExists(log) && fileSize(log) < 4096) { Bytes old = readFile(log); t = std::string(old.begin(), old.end()) + "\n" + t; }    // with the previous attempts
        writeFile(log, t.data(), t.size()); } catch (const std::exception&) {}
    if (ok) return "";
    return type != AppletType_Application && type != AppletType_SystemApplication ? T("You opened the app from the Album, and the game can't be read from there.") : fmt(T("The console doesn't let me read %s from here."), g.title);
}

#endif

// TLS connection through the console's ssl service, which verifies the certificate and the name
class SwitchTls : public Stream {
public:
    static std::atomic<bool>& refused() { static std::atomic<bool> r{false}; return r; }
    static std::atomic<int>& current() { static std::atomic<int> f{-1}; return f; }     // the open socket
    explicit SwitchTls(const std::string& host) {
        ready();
        addrinfo hint{}, *list = nullptr;
        hint.ai_family = AF_INET;
        hint.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(host.c_str(), "443", &hint, &list) || !list) throw Error(T("Can't find ") + host + T(". Check the Internet connection."));
        for (auto* a = list; a && fd_ < 0; a = a->ai_next) {
            fd_ = socket(a->ai_family, SOCK_STREAM, 0);
            if (fd_ < 0) break;
            current() = fd_;
            if (refused()) { freeaddrinfo(list); end(); throw Error(T("Can't connect to ") + host); }
            timeval tv{20, 0};
            setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
            if (::connect(fd_, a->ai_addr, a->ai_addrlen)) { close(fd_); fd_ = -1; }
        }
        freeaddrinfo(list);
        if (fd_ < 0) throw Error(T("Can't connect to ") + host);
        try {
            check(sslContextCreateConnection(&ctx(), &c_), T("create the secure connection"));
            open_ = true;
            check(sslConnectionSetOption(&c_, SslOptionType_DoNotCloseSocket, true), T("prepare the secure connection"));
            errno = 0;
            if (socketSslConnectionSetSocketDescriptor(&c_, fd_) == -1 && errno != ENOENT) throw Error(T("The secure connection can't be attached"));
            check(sslConnectionSetHostName(&c_, host.c_str(), host.size()), T("set the server"));
            check(sslConnectionSetVerifyOption(&c_, SslVerifyOption_PeerCa | SslVerifyOption_HostName), T("turn on verification"));
            check(sslConnectionSetIoMode(&c_, SslIoMode_Blocking), T("prepare the secure connection"));
            check(sslConnectionDoHandshake(&c_, nullptr, nullptr, nullptr, 0), T("verify ") + host);
        } catch (...) { end(); throw; }
    }
    ~SwitchTls() override { end(); }
    void write(const void* d, size_t n) override {
        for (size_t p = 0; p < n;) {
            u32 k = 0;
            check(sslConnectionWrite(&c_, (const u8*)d + p, n - p, &k), T("send data"));
            if (!k) throw Error(T("The connection was closed"));
            p += k;
        }
    }
    size_t read(void* d, size_t n) override {
        u32 k = 0;
        check(sslConnectionRead(&c_, d, n, &k), T("receive data"));
        return k;
    }
    static void shutdown() {
        if (state() < 2) return;
        sslContextClose(&ctx());
        sslExit();
        socketExit();
        state() = 0;
    }
private:
    SslConnection c_{};
    int fd_ = -1;
    bool open_ = false;
    void end() { if (open_) sslConnectionClose(&c_); current() = -1; if (fd_ >= 0) close(fd_); open_ = false; fd_ = -1; }
    static SslContext& ctx() { static SslContext c; return c; }
    static int& state() { static int s = 0; return s; }
    static void check(Result rc, const std::string& what) {
        if (R_FAILED(rc)) throw Error(fmt(T("Network error: couldn't %s (%04d-%04d)"), what.c_str(), 2000 + R_MODULE(rc), R_DESCRIPTION(rc)));
    }
    static void ready() {       // the network is only opened the first time it is needed
        if (state() == 2) return;
        SocketInitConfig cfg = *socketGetDefaultInitConfig();
        cfg.tcp_rx_buf_size = 0x40000;
        cfg.tcp_rx_buf_max_size = 0x80000;
        check(socketInitialize(&cfg), T("start the network"));
        Result rc = sslInitialize(2);
        if (R_SUCCEEDED(rc)) {
            rc = sslCreateContext(&ctx(), SslVersion_Auto | SslVersion_TlsV12);
            if (R_FAILED(rc)) sslExit();
        }
        if (R_FAILED(rc)) { socketExit(); check(rc, T("start the secure connection")); }
        for (auto* pem : RootCerts) { u64 id; sslContextImportServerPki(&ctx(), pem, strlen(pem), SslCertificateFormat_Pem, &id); }
        state() = 2;
    }
};

class SwitchHost : public Host {
public:
    SwitchHost() {
        framebufferCreate(&fb_, nwindowGetDefault(), 1280, 720, PIXEL_FORMAT_RGBA_8888, 2);
        framebufferMakeLinear(&fb_);
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad);
    }
    ~SwitchHost() { framebufferClose(&fb_); }
    void present(Canvas& c) override {
        u32 stride;
        u8* d = (u8*)framebufferBegin(&fb_, &stride);
        for (int y = 0; y < c.h; y++) memcpy(d + y * stride, &c.px[y * c.w], c.w * 4);
        framebufferEnd(&fb_);
    }
    bool cancelRequested() override {
        if (!appletMainLoop()) closing = true;
        padUpdate(&pad);
        return closing || (padGetButtons(&pad) & HidNpadButton_B);
    }
    void busy(bool on) override {
        appletSetMediaPlaybackState(on);    // don't let it sleep halfway through a write
        appletSetCpuBoostMode(on ? ApmCpuBoostMode_FastLoad : ApmCpuBoostMode_Normal);
    }
    std::unique_ptr<Stream> connect(const std::string& h) override { return std::make_unique<SwitchTls>(h); }
    void refuse(bool on) override {
        SwitchTls::refused() = on;
        const int fd = SwitchTls::current();
        if (on && fd >= 0) ::shutdown(fd, SHUT_RDWR);
    }
    std::string keyboard(const std::string& title, const std::string& guide) override {
        SwkbdConfig k;
        char out[256] = {};
        if (R_FAILED(swkbdCreate(&k, 0))) return "";
        swkbdConfigMakePresetDefault(&k);
        swkbdConfigSetHeaderText(&k, title.c_str());
        swkbdConfigSetGuideText(&k, guide.c_str());
        swkbdConfigSetStringLenMax(&k, 200);
        Result rc = swkbdShow(&k, out, sizeof out);
        swkbdClose(&k);
        return R_SUCCEEDED(rc) ? out : "";
    }
    std::string openGame(Paths& p) override {
#ifdef __SWITCH2__
        p.contents = p.data() + "/out";         // homebrew can't read the games here: the module does it (module-nx2)
        p.game.clear();
        return "";
#else
        romfsUnmount("game");
        fsdevUnmountDevice("game");
        p.contents = "sdmc:/atmosphere/contents/" + p.g->folder() + "/romfs";
        std::string err = mountGame(*p.g, p.root + "/lectura.txt");
        p.game = err.empty() ? "game:" : "";
        return err;
#endif
    }
    bool online() override {
        if (R_FAILED(nifmInitialize(NifmServiceType_User))) return true;       // unknown: let it try
        NifmInternetConnectionType type; u32 signal; NifmInternetConnectionStatus st = (NifmInternetConnectionStatus)0;
        Result rc = nifmGetInternetConnectionStatus(&type, &signal, &st);
        nifmExit();
        return R_SUCCEEDED(rc) && st == NifmInternetConnectionStatus_Connected;
    }
    double seconds() override { return armTicksToNs(armGetSystemTick()) / 1e9; }
    PadState pad;
    bool closing = false;
private:
    Framebuffer fb_;
};

int main(int argc, char** argv) {
    plInitialize(PlServiceType_User);
    appletLockExit();                       // lets it finish properly if it is closed during a write
    {
        Paths p;
        const std::string name = nx2 ? "openkh-nx2" : "openkh-nx";
        p.root = "sdmc:/switch/" + name;
        // Language chosen in the app; otherwise the console's (Spanish), or English for the rest
        std::string lang = "en";
        auto saved = readLines(p.languageFile());
        if (!saved.empty()) lang = saved[0];
        else if (R_SUCCEEDED(setInitialize())) {
            u64 code = 0; SetLanguage l = SetLanguage_ENUS;
            if (R_SUCCEEDED(setGetSystemLanguage(&code)) && R_SUCCEEDED(setMakeLanguage(code, &l)) && (l == SetLanguage_ES || l == SetLanguage_ES419)) lang = "es";
            setExit();
        }
        setLanguage(lang);
        p.sd = "sdmc:";
        p.self = p.root + "/" + name + ".nro";
        if (argc > 0 && argv[0] && startsWith(argv[0], "sdmc:/") && endsWith(toLower(argv[0]), ".nro") && fileExists(argv[0])) p.self = argv[0];
        SwitchHost host;
        App app(host, p);
        PlFontData f;
        for (auto t : {PlSharedFontType_Standard, PlSharedFontType_NintendoExt})
            if (R_SUCCEEDED(plGetSharedFontByType(&f, t))) app.canvas.font.add((const unsigned char*)f.address);
        app.start();

        PadRepeater rep;
        padRepeaterInitialize(&rep, 20, 5);
        while (!host.closing && appletMainLoop()) {
            padUpdate(&host.pad);
            const u64 up = HidNpadButton_AnyUp, down = HidNpadButton_AnyDown;
            padRepeaterUpdate(&rep, padGetButtons(&host.pad) & (up | down));
            u64 k = padGetButtonsDown(&host.pad), r = padRepeaterGetButtons(&rep) | (k & (up | down));   // the repeater doesn't include the first press
            u32 b = 0;
            if (k & HidNpadButton_A) b |= BtnA;
            if (k & HidNpadButton_B) b |= BtnB;
            if (k & HidNpadButton_X) b |= BtnX;
            if (k & HidNpadButton_Y) b |= BtnY;
            if (k & HidNpadButton_L) b |= BtnL;
            if (k & HidNpadButton_R) b |= BtnR;
            if (k & HidNpadButton_AnyLeft) b |= BtnLeft;
            if (k & HidNpadButton_AnyRight) b |= BtnRight;
            if (k & HidNpadButton_Left) b |= BtnPadLeft;
            if (k & HidNpadButton_Right) b |= BtnPadRight;
            if (k & HidNpadButton_ZL) b |= BtnZL;
            if (k & HidNpadButton_ZR) b |= BtnZR;
            if (k & HidNpadButton_Plus) b |= BtnPlus;
            if (k & HidNpadButton_Minus) b |= BtnMinus;
            if (r & up) b |= BtnUp;
            if (r & down) b |= BtnDown;
            if (!app.frame(b)) break;
            svcSleepThread(16'000'000);
        }
    }
    SwitchTls::shutdown();
    romfsUnmount("game");
    fsdevUnmountDevice("game");
    plExit();
    appletUnlockExit();
    return 0;
}

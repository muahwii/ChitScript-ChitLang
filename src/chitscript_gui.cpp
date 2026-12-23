#include <shlobj.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <thread>
#include <cmath>
#include <atomic>
#include <mutex>
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <dwmapi.h>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <unordered_set>

namespace fs = std::filesystem;

#define IDC_TAB         1001
#define IDC_PATH_EDIT   1002
#define IDC_BTN_NEW     1003
#define IDC_BTN_OPEN    1004
#define IDC_BTN_SAVE    1005
#define IDC_CODE_EDIT   1006
#define IDC_LOG_EDIT    1007
#define IDC_BTN_FMT     1008
#define IDC_BTN_LINT    1009
#define IDC_BTN_AUDIT   1010
#define IDC_BTN_EMIT    1011
#define IDC_BTN_BUILD   1012
#define IDC_BTN_DEV     1013
#define IDC_BTN_DOCTOR  1014
#define IDC_LIVE_EDIT   1015
#define IDC_BTN_RELOAD  1016
#define IDC_LUA_INJECT  1017
#define IDC_BTN_INJECT  1018
#define IDC_BTN_PACK    1019
#define IDC_CFG_EDIT    1020
#define IDC_OMWLOG_EDIT 1021
#define IDC_STATUS_BAR  1022
#define IDC_BTN_AUTOFIX 1023
#define IDC_PLG_LIST    1024
#define IDC_BTN_TOGGLE  1025
#define IDC_BTN_PING    1026
#define IDC_CON_INPUT   1027
#define IDC_BTN_CONSOLE 1028

static HWND g_hWnd = nullptr, g_hPath = nullptr, g_hCode = nullptr, g_hLog = nullptr;
static HWND g_hBtnNew = nullptr, g_hBtnOpen = nullptr, g_hBtnSave = nullptr;
static HWND g_hBtnFmt = nullptr, g_hBtnLint = nullptr, g_hBtnAudit = nullptr, g_hBtnEmit = nullptr;
static HWND g_hBtnBuild = nullptr, g_hBtnDev = nullptr;
static HWND g_hLive = nullptr, g_hBtnReload = nullptr, g_hLuaInj = nullptr, g_hBtnInj = nullptr;
static HWND g_hPlgList = nullptr, g_hBtnToggle = nullptr, g_hBtnPing = nullptr, g_hConIn = nullptr, g_hBtnCon = nullptr;

static HWND g_hBtnPack = nullptr, g_hCfg = nullptr, g_hOmwLog = nullptr, g_hStatus = nullptr, g_hBtnAutofix = nullptr;
static WNDPROC g_origCodeProc = nullptr;
static UINT g_findMsg = 0;
static FINDREPLACEA g_fr{};
static char g_findBuf[128]{};
static HFONT g_hUiFont = nullptr, g_hCodeFont = nullptr;
static HBRUSH g_hBgBrush = nullptr, g_hEditBrush = nullptr;
static bool g_isHighlighting = false;

static std::string GetWinText(HWND h) {
    int len = GetWindowTextLengthA(h);
    std::string s((size_t)len + 1, '\0');
    if (len > 0) GetWindowTextA(h, s.data(), len + 1);
    s.resize((size_t)len);
    return s;
}

static void AppendLog(const std::string& msg) {
    std::string norm;
    for (char c : msg) {
        if (c == '\n') norm += "\r\n";
        else if (c != '\r') norm += c;
    }
    if (!norm.empty() && norm.back() != '\n') norm += "\r\n";
    int len = GetWindowTextLengthA(g_hLog);
    SendMessageA(g_hLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageA(g_hLog, EM_REPLACESEL, FALSE, (LPARAM)norm.c_str());
}

static void SetRangeColor(HWND hRich, LONG start, LONG end, COLORREF col) {
    CHARRANGE cr{ start, end };
    SendMessageA(hRich, EM_EXSETSEL, 0, (LPARAM)&cr);
    CHARFORMATA cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = col;
    SendMessageA(hRich, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}

static void HighlightChitSyntax() {
    if (!g_hCode || g_isHighlighting) return;
    g_isHighlighting = true;
    SendMessageA(g_hCode, WM_SETREDRAW, FALSE, 0);

    CHARRANGE savedSel{};
    SendMessageA(g_hCode, EM_EXGETSEL, 0, (LPARAM)&savedSel);
    POINT scrollPt{};
    SendMessageA(g_hCode, EM_GETSCROLLPOS, 0, (LPARAM)&scrollPt);

    std::string text = GetWinText(g_hCode);
    std::string clean;
    for (char c : text) if (c != '\r') clean += c;

    SetRangeColor(g_hCode, 0, (LONG)clean.size(), RGB(230, 237, 243));

    static const std::unordered_set<std::string> kws = {
        "mod", "version", "import", "from", "include", "class", "def", "return",
        "if", "elif", "else", "for", "in", "while", "guard", "say", "state",
        "match", "case", "const", "enum", "unless", "until", "repeat", "break", "spawn", "sound", "vfx", "give", "take", "heal", "banner", "damage", "knockback", "push", "shake", "rumble", "hitstop", "restore_magicka", "restore_fatigue", "teleport", "set_scale", "notify", "log", "broadcast", "cap_fps", "once", "cooldown", "after", "until", "forever", "slowmo", "normal_time", "stop_music", "hud_clear_all", "bench_start", "bench_end", "borderless", "windowed", "gc_step", "set_time_scale", "advance_time", "set_hour", "set_weather", "play_music", "kill", "resurrect", "calm", "flee", "follow", "attack_target", "add_spell", "remove_spell", "set_attr", "set_skill", "add_item", "remove_item", "equip_item", "add_gold", "spend_gold", "toast", "hud_text", "hud_bar", "hud_clear", "emit", "emit_global", "slowmo_25", "slowmo_50", "turbo_time", "dawn", "noon", "dusk", "midnight", "clear_weather", "rain_weather", "storm_weather", "ash_weather", "blight_weather", "snow_weather", "unequip_all", "show_hud", "hide_hud", "bleed", "cripple", "sunder", "absorb_health", "absorb_magicka", "absorb_fatigue", "cleave", "chain_lightning", "ignite", "frost_slow", "shock_stun", "execute", "disarm", "stagger", "and", "or", "not", "True", "False", "None", "self"
    };
    static const std::unordered_set<std::string> natives = { "cpp_native", "raw_lua" };
    static const std::unordered_set<std::string> stdmods = {
        "math", "entity", "combat", "world", "native", "events", "ui", "inventory", "cpp", "player", "ray", "camera", "input", "time", "target", "shader", "ai", "magic", "alchemy"
    };

    LONG n = (LONG)clean.size();
    LONG i = 0;
    while (i < n) {
        if (clean[i] == '#' || (clean[i] == '/' && i + 1 < n && clean[i + 1] == '/')) {
            LONG start = i;
            while (i < n && clean[i] != '\n') i++;
            SetRangeColor(g_hCode, start, i, RGB(139, 148, 158));
        } else if (clean[i] == '"' || clean[i] == '\'') {
            char q = clean[i];
            LONG start = i++;
            while (i < n && clean[i] != '\n') {
                if (clean[i] == '\\' && i + 1 < n) { i += 2; continue; }
                if (clean[i] == q) { i++; break; }
                i++;
            }
            SetRangeColor(g_hCode, start, i, RGB(165, 214, 255));
        } else if (std::isalpha((unsigned char)clean[i]) || clean[i] == '_') {
            LONG start = i;
            while (i < n && (std::isalnum((unsigned char)clean[i]) || clean[i] == '_')) i++;
            std::string tok = clean.substr((size_t)start, (size_t)(i - start));
            if (tok == "on" || tok == "every") SetRangeColor(g_hCode, start, i, RGB(121, 192, 255));
            else if (natives.count(tok)) SetRangeColor(g_hCode, start, i, RGB(210, 168, 255));
            else if (kws.count(tok)) SetRangeColor(g_hCode, start, i, RGB(255, 123, 114));
            else if (stdmods.count(tok)) SetRangeColor(g_hCode, start, i, RGB(126, 231, 135));
        } else if (std::isdigit((unsigned char)clean[i])) {
            LONG start = i;
            while (i < n && (std::isalnum((unsigned char)clean[i]) || clean[i] == '.')) i++;
            SetRangeColor(g_hCode, start, i, RGB(121, 192, 255));
        } else {
            i++;
        }
    }

    SendMessageA(g_hCode, EM_EXSETSEL, 0, (LPARAM)&savedSel);
    SendMessageA(g_hCode, EM_SETSCROLLPOS, 0, (LPARAM)&scrollPt);
    SendMessageA(g_hCode, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_hCode, nullptr, FALSE);
    g_isHighlighting = false;
}
static void LoadChitFileToEditor(const fs::path& p) {
    if (!fs::exists(p)) return;
    SetWindowTextA(g_hPath, p.string().c_str());
    std::ifstream f(p, std::ios::binary);
    std::string raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF) {
        raw.erase(0, 3);
    }
    std::string crlf;
    for (char c : raw) {
        if (c == '\n') crlf += "\r\n";
        else if (c != '\r') crlf += c;
    }
    SetWindowTextA(g_hCode, crlf.c_str());
    HighlightChitSyntax();
    AppendLog("[LOADED] " + p.string());
}

static bool SaveEditorToFile() {
    std::string pStr = GetWinText(g_hPath);
    if (pStr.empty()) return false;
    std::string code = GetWinText(g_hCode);
    std::string lf;
    for (char c : code) {
        if (c != '\r') lf += c;
    }
    if (!lf.empty() && lf.back() != '\n') lf += '\n';
    std::ofstream f(pStr, std::ios::binary);
    if (!f) {
        AppendLog("[ERR] Could not write " + pStr);
        return false;
    }
    f.write(lf.data(), (std::streamsize)lf.size());
    AppendLog("[SAVED] " + pStr);
    return true;
}

static fs::path ResolveChitExe() {
    char exeBuf[MAX_PATH]{};
    GetModuleFileNameA(nullptr, exeBuf, MAX_PATH);
    fs::path dir = fs::path(exeBuf).parent_path();
    if (fs::exists(dir / "chitlang.exe")) return dir / "chitlang.exe";
    if (fs::exists(dir / "dist" / "chitlang.exe")) return dir / "dist" / "chitlang.exe";
    return "chitlang.exe";
}

static void DrawModernButton(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    char text[128]{};
    GetWindowTextA(dis->hwndItem, text, sizeof(text));
    std::string lbl(text);
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool focused = (dis->itemState & ODS_FOCUS) != 0;
    COLORREF bg = RGB(33, 38, 45), border = RGB(56, 62, 71), fg = RGB(230, 237, 243);
    if (lbl.find("Modlist Health") != std::string::npos || lbl.find("Quick Health") != std::string::npos || lbl.find("Auto-Fix") != std::string::npos || lbl.find("Build") != std::string::npos) {
        bg = pressed ? RGB(26, 107, 45) : RGB(35, 134, 54);
        border = RGB(63, 185, 80);
        fg = RGB(255, 255, 255);
    } else if (lbl.find("Live") != std::string::npos || lbl.find("Audit") != std::string::npos || lbl.find("Package") != std::string::npos || lbl.find("Inject") != std::string::npos) {
        bg = pressed ? RGB(24, 83, 173) : RGB(31, 111, 235);
        border = RGB(88, 166, 255);
        fg = RGB(255, 255, 255);
    } else if (pressed) {
        bg = RGB(48, 54, 61);
    }
    if (focused) border = RGB(121, 192, 255);
    HBRUSH fillBg = CreateSolidBrush(RGB(13, 17, 23));
    FillRect(hdc, &rc, fillBg);
    DeleteObject(fillBg);
    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, fg);
    HFONT fnt = (HFONT)SendMessageA(dis->hwndItem, WM_GETFONT, 0, 0);
    HGDIOBJ oldFnt = fnt ? SelectObject(hdc, fnt) : nullptr;
    DrawTextA(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (oldFnt) SelectObject(hdc, oldFnt);
}
struct DetectedProfile { std::string label; fs::path modsDir, cfgPath; };
static std::vector<DetectedProfile> EnumerateOpenMWProfiles() {
    std::vector<DetectedProfile> list;
    for (const auto& r : { R"(C:\Modlists)", R"(C:\Games)", R"(D:\Modlists)", R"(D:\Games)" }) {
        if (!fs::exists(r) || !fs::is_directory(r)) continue;
        for (const auto& e : fs::directory_iterator(r, fs::directory_options::skip_permission_denied)) {
            if (!e.is_directory() || !fs::exists(e.path() / "mods") || !fs::exists(e.path() / "profiles")) continue;
            for (const auto& p : fs::directory_iterator(e.path() / "profiles", fs::directory_options::skip_permission_denied)) {
                if (fs::exists(p.path() / "openmw.cfg")) list.push_back({ e.path().filename().string() + " [" + p.path().filename().string() + "]", e.path() / "mods", p.path() / "openmw.cfg" });
            }
        }
    }
    if (const char* up = std::getenv("USERPROFILE")) {
        fs::path docCfg = fs::path(up) / "Documents" / "My Games" / "OpenMW" / "openmw.cfg";
        if (fs::exists(docCfg)) list.push_back({ "Standard OpenMW (My Games\\OpenMW)", fs::path(R"(C:\OpenMW 0.51.0)"), docCfg });
    }
    if (fs::exists(R"(C:\OpenMW 0.51.0\openmw.cfg)")) list.push_back({ "Portable OpenMW 0.51.0", fs::path(R"(C:\OpenMW 0.51.0)"), fs::path(R"(C:\OpenMW 0.51.0\openmw.cfg)") });
    return list;
}
static std::string RunDoctorProcess(const fs::path& modsDir, const fs::path& cfgPath, const std::string& flags) {
    fs::path exe = ResolveChitExe(), rep = exe.parent_path() / "CHITSCRIPT_DOCTOR_REPORT.md";
    std::string cmd = "\"" + exe.string() + "\" doctor \"" + modsDir.string() + "\" \"" + cfgPath.string() + "\" \"" + rep.string() + "\"" + flags;
    AppendLog("> " + cmd);
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE }; HANDLE hR = nullptr, hW = nullptr;
    if (!CreatePipe(&hR, &hW, &sa, 0)) return "";
    SetHandleInformation(hR, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; si.hStdOutput = hW; si.hStdError = hW;
    PROCESS_INFORMATION pi{}; std::vector<char> cb(cmd.begin(), cmd.end()); cb.push_back('\0'); std::string out;
    if (CreateProcessA(nullptr, cb.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) {
        CloseHandle(hW); char buf[512]; DWORD n = 0;
        while (ReadFile(hR, buf, sizeof(buf) - 1, &n, nullptr) && n > 0) { buf[n] = '\0'; out += buf; }
        WaitForSingleObject(pi.hProcess, 30000); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        if (!out.empty()) AppendLog(out);
    } else CloseHandle(hW);
    CloseHandle(hR); return out;
}
struct HealthWizardState { std::vector<DetectedProfile> profiles; HWND hCombo = nullptr, hLbl = nullptr; fs::path cMods, cCfg; bool useCustom = false, done = false; };
static LRESULT CALLBACK HealthWizardProc(HWND hDlg, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<HealthWizardState*>(GetWindowLongPtrA(hDlg, GWLP_USERDATA));
    if (msg == WM_CREATE) {
        st = reinterpret_cast<HealthWizardState*>(reinterpret_cast<CREATESTRUCTA*>(lp)->lpCreateParams);
        SetWindowLongPtrA(hDlg, GWLP_USERDATA, (LONG_PTR)st);
        BOOL dm = TRUE; DwmSetWindowAttribute(hDlg, 20, &dm, sizeof(dm)); CreateWindowExA(0, "STATIC", "Select OpenMW / MO2 / Wabbajack Modlist:", WS_CHILD | WS_VISIBLE, 14, 12, 480, 18, hDlg, nullptr, nullptr, nullptr);
        st->hCombo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, 14, 34, 386, 180, hDlg, (HMENU)2001, nullptr, nullptr);
        CreateWindowExA(0, "BUTTON", "Browse...", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 408, 33, 88, 25, hDlg, (HMENU)2002, nullptr, nullptr);
        st->hLbl = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE | SS_PATHELLIPSIS, 14, 66, 482, 34, hDlg, nullptr, nullptr, nullptr);
        CreateWindowExA(0, "BUTTON", "Quick Health Scan (0.2s)", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 14, 112, 166, 32, hDlg, (HMENU)2003, nullptr, nullptr);
        CreateWindowExA(0, "BUTTON", "Scan && Auto-Fix (--fix)", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 188, 112, 166, 32, hDlg, (HMENU)2004, nullptr, nullptr);
        CreateWindowExA(0, "BUTTON", "Deep Full Re-Scan", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 362, 112, 134, 32, hDlg, (HMENU)2005, nullptr, nullptr);
        CreateWindowExA(0, "BUTTON", "Simulate Mod Install (Predict Conflicts Before Installing)...", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 14, 152, 482, 32, hDlg, (HMENU)2006, nullptr, nullptr);
        for (const auto& p : st->profiles) SendMessageA(st->hCombo, CB_ADDSTRING, 0, (LPARAM)p.label.c_str());
        if (!st->profiles.empty()) { SendMessageA(st->hCombo, CB_SETCURSEL, 0, 0); SetWindowTextA(st->hLbl, ("Mods: " + st->profiles[0].modsDir.string() + "\nConfig: " + st->profiles[0].cfgPath.string()).c_str()); }
        else SetWindowTextA(st->hLbl, "Click Browse... to select openmw.cfg");
        EnumChildWindows(hDlg, [](HWND c, LPARAM f) -> BOOL { SendMessageA(c, WM_SETFONT, f, TRUE); return TRUE; }, (LPARAM)g_hUiFont);
        return 0;
    } else if (msg == WM_DRAWITEM) { DrawModernButton(reinterpret_cast<const DRAWITEMSTRUCT*>(lp)); return TRUE; } else if (msg == WM_CTLCOLORSTATIC) { HDC hdc = (HDC)wp; SetTextColor(hdc, RGB(230, 237, 243)); SetBkColor(hdc, RGB(13, 17, 23)); return (LRESULT)g_hBgBrush; } else if (msg == WM_COMMAND && st) {
        int id = LOWORD(wp);
        if (id == 2001 && HIWORD(wp) == CBN_SELCHANGE) {
            int i = (int)SendMessageA(st->hCombo, CB_GETCURSEL, 0, 0);
            if (i >= 0 && i < (int)st->profiles.size()) { st->useCustom = false; SetWindowTextA(st->hLbl, ("Mods: " + st->profiles[i].modsDir.string() + "\nConfig: " + st->profiles[i].cfgPath.string()).c_str()); }
        } else if (id == 2002) {
            char fb[MAX_PATH]{}; OPENFILENAMEA ofn{}; ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = hDlg; ofn.lpstrFilter = "openmw.cfg\0openmw.cfg\0All\0*.*\0"; ofn.lpstrFile = fb; ofn.nMaxFile = MAX_PATH; ofn.Flags = OFN_FILEMUSTEXIST;
            if (GetOpenFileNameA(&ofn)) { st->cCfg = fs::path(fb); fs::path m = st->cCfg.parent_path().parent_path().parent_path() / "mods"; st->cMods = fs::exists(m) ? m : st->cCfg.parent_path(); st->useCustom = true; SetWindowTextA(st->hLbl, ("Mods: " + st->cMods.string() + "\nConfig: " + st->cCfg.string()).c_str()); }
        } else if (id == 2006) {
            fs::path mD, cF;
            if (st->useCustom) { mD = st->cMods; cF = st->cCfg; }
            else { int i = (int)SendMessageA(st->hCombo, CB_GETCURSEL, 0, 0); if (i >= 0 && i < (int)st->profiles.size()) { mD = st->profiles[i].modsDir; cF = st->profiles[i].cfgPath; } }
            BROWSEINFOA bi{}; bi.hwndOwner = hDlg; bi.lpszTitle = "Select Candidate Mod Folder to Simulate Installing"; bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            LPITEMIDLIST pidl = SHBrowseForFolderA(&bi);
            if (pidl && !cF.empty()) {
                char candPath[MAX_PATH]{};
                if (SHGetPathFromIDListA(pidl, candPath)) {
                    fs::path exe = ResolveChitExe(), rep = exe.parent_path() / "CHITSCRIPT_SIMULATE_REPORT.md";
                    std::string cmd = "\"" + exe.string() + "\" simulate \"" + std::string(candPath) + "\" \"" + mD.string() + "\" \"" + cF.string() + "\" \"" + rep.string() + "\"";
                    AppendLog("> " + cmd);
                    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE }; HANDLE hR = nullptr, hW = nullptr;
                    if (CreatePipe(&hR, &hW, &sa, 0)) {
                        SetHandleInformation(hR, HANDLE_FLAG_INHERIT, 0);
                        STARTUPINFOA si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; si.hStdOutput = hW; si.hStdError = hW;
                        PROCESS_INFORMATION pi{}; std::vector<char> cb(cmd.begin(), cmd.end()); cb.push_back('\0'); std::string out;
                        if (CreateProcessA(nullptr, cb.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) {
                            CloseHandle(hW); char buf[512]; DWORD n = 0;
                            while (ReadFile(hR, buf, sizeof(buf) - 1, &n, nullptr) && n > 0) { buf[n] = '\0'; out += buf; }
                            WaitForSingleObject(pi.hProcess, 30000); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
                            if (!out.empty()) AppendLog(out);
                        } else CloseHandle(hW);
                        CloseHandle(hR);
                        size_t sp = out.find("[SIMULATE]");
                        MessageBoxA(hDlg, (sp != std::string::npos ? out.substr(sp) : "Simulation complete. See Output Log & CHITSCRIPT_SIMULATE_REPORT.md.").c_str(), "ChitScript Predictive Conflict Simulator", MB_OK | MB_ICONINFORMATION);
                    }
                }
                CoTaskMemFree(pidl);
                st->done = true; DestroyWindow(hDlg);
            }
        } else if (id == 2003 || id == 2004 || id == 2005) {
            fs::path mD, cF;
            if (st->useCustom) { mD = st->cMods; cF = st->cCfg; }
            else { int i = (int)SendMessageA(st->hCombo, CB_GETCURSEL, 0, 0); if (i >= 0 && i < (int)st->profiles.size()) { mD = st->profiles[i].modsDir; cF = st->profiles[i].cfgPath; } }
            if (!cF.empty()) {
                std::string out = RunDoctorProcess(mD, cF, (id == 2004) ? " --fix" : ((id == 2005) ? " --full" : ""));
                size_t sp = out.rfind("[DOCTOR]");
                MessageBoxA(hDlg, (sp != std::string::npos ? out.substr(sp) : "Scan complete. See Output Log & CHITSCRIPT_DOCTOR_REPORT.md.").c_str(), "ChitScript Modlist Health Check", MB_OK | MB_ICONINFORMATION);
                st->done = true; DestroyWindow(hDlg);
            }
        }
    } else if (msg == WM_CLOSE) { if (st) st->done = true; DestroyWindow(hDlg); return 0; }
    return DefWindowProcA(hDlg, msg, wp, lp);
}
[[maybe_unused]] static void ShowModlistHealthWizard(HWND parent) {
    WNDCLASSA wc{}; wc.lpfnWndProc = HealthWizardProc; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "ChitHealthWizardDlg"; wc.hbrBackground = CreateSolidBrush(RGB(13, 17, 23));
    RegisterClassA(&wc); HealthWizardState st; st.profiles = EnumerateOpenMWProfiles();
    RECT rc{}; GetWindowRect(parent, &rc); int w = 520, h = 238;
    EnableWindow(parent, FALSE);
    CreateWindowExA(WS_EX_DLGMODALFRAME, "ChitHealthWizardDlg", "ChitScript - One-Click Modlist Health Check", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, rc.left + ((rc.right - rc.left) - w) / 2, rc.top + ((rc.bottom - rc.top) - h) / 2, w, h, parent, nullptr, wc.hInstance, &st);
    MSG msg{}; while (!st.done && GetMessageA(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    EnableWindow(parent, TRUE); SetForegroundWindow(parent);
}
static void RunChitCommand(const std::string& subcmd, bool reloadAfter = false) {
    if (subcmd != "doctor" && !SaveEditorToFile()) return;
    fs::path exe = ResolveChitExe();
    std::string fileArg = GetWinText(g_hPath);
    std::string cmd = "\"" + exe.string() + "\" " + subcmd;
    if (subcmd != "doctor") { cmd += " \"" + fileArg + "\""; } else { fs::path mDir = R"(C:\OpenMW 0.51.0)", cFile = R"(C:\OpenMW 0.51.0\openmw.cfg)"; for (const auto& r : {R"(C:\Modlists)", R"(C:\Games)", R"(D:\Modlists)", R"(D:\Games)"}) { if (!fs::exists(r)) continue; for (const auto& e : fs::directory_iterator(r, fs::directory_options::skip_permission_denied)) { if (e.is_directory() && fs::exists(e.path() / "mods") && fs::exists(e.path() / "profiles")) { for (const auto& p : fs::directory_iterator(e.path() / "profiles", fs::directory_options::skip_permission_denied)) { if (fs::exists(p.path() / "openmw.cfg")) { mDir = e.path() / "mods"; cFile = p.path() / "openmw.cfg"; break; } } } } } fs::path rOut = exe.parent_path() / "CHITSCRIPT_DOCTOR_REPORT.md"; cmd += " \"" + mDir.string() + "\" \"" + cFile.string() + "\" \"" + rOut.string() + "\""; if (GetAsyncKeyState(VK_SHIFT) & 0x8000) cmd += " --full"; }
    AppendLog("> " + cmd);

    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE hRead = nullptr, hWrite = nullptr;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;

    PROCESS_INFORMATION pi{};
    std::vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');
    if (CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) {
        CloseHandle(hWrite);
        char buf[512];
        DWORD n = 0;
        std::string out;
        while (ReadFile(hRead, buf, sizeof(buf) - 1, &n, nullptr) && n > 0) {
            buf[n] = '\0';
            out += buf;
        }
        WaitForSingleObject(pi.hProcess, 15000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (!out.empty()) AppendLog(out);
    } else {
        CloseHandle(hWrite);
        AppendLog("[ERR] Failed to launch " + exe.string());
    }
    CloseHandle(hRead);
    if (reloadAfter) LoadChitFileToEditor(fileArg);
}

static std::string ReadOpenMWSharedState() {
    HANDLE hMap = OpenFileMappingA(FILE_MAP_READ, FALSE, "Local\\OpenMW_PluginState");
    if (!hMap) return "[DISCONNECTED] OpenMW is not running (or OpenMW_NativeLoader version.dll is not loaded).\r\nLaunch OpenMW with 'Build & Launch' to stream live C++20 & LuaJIT C-VM telemetry.";
    const char* ptr = (const char*)MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 8192);
    if (!ptr) { CloseHandle(hMap); return "[ERR] MapViewOfFile failed."; }
    std::string raw(ptr, strnlen(ptr, 8191));
    UnmapViewOfFile(ptr);
    CloseHandle(hMap);
    std::string out = "[CONNECTED] Live OpenMW Shared Memory (Local\\OpenMW_PluginState)\r\n==================================================================\r\n";
    for (char c : raw) {
        if (c == '\n') out += "\r\n";
        else if (c != '\r') out += c;
    }
    return out;
}

static void SendOpenMWPluginCmd(const std::string& channel, const std::string& payload = "1") {
    static uint32_t s_cmdSeq = 1;
    HANDLE hMap = OpenFileMappingA(FILE_MAP_WRITE, FALSE, "Local\\OpenMW_PluginCmd");
    if (!hMap) { AppendLog("[LIVE] OpenMW not running -- cannot send " + channel); return; }
    char* ptr = (char*)MapViewOfFile(hMap, FILE_MAP_WRITE, 0, 0, 4096);
    if (ptr) {
        std::string wire = std::to_string(s_cmdSeq++) + "|" + channel + "|" + payload;
        memset(ptr, 0, 4096);
        memcpy(ptr, wire.c_str(), std::min<size_t>(wire.size(), 4090));
        UnmapViewOfFile(ptr);
        AppendLog("[LIVE CMD] Sent '" + wire + "' to CSSE!");
    }
    CloseHandle(hMap);
}
static void RefreshCssePluginList() {
    if (!g_hPlgList) return;
    int sel = (int)SendMessageA(g_hPlgList, LB_GETCURSEL, 0, 0);
    SendMessageA(g_hPlgList, LB_RESETCONTENT, 0, 0);
    fs::path pDir = R"(C:\OpenMW 0.51.0\OpenMW_Plugins)", dDir = pDir / ".disabled";
    if (fs::exists(pDir)) for (const auto& e : fs::directory_iterator(pDir))
        if (e.is_regular_file() && e.path().extension() == ".dll")
            SendMessageA(g_hPlgList, LB_ADDSTRING, 0, (LPARAM)("[ACTIVE]   " + e.path().filename().string()).c_str());
    if (fs::exists(dDir)) for (const auto& e : fs::directory_iterator(dDir))
        if (e.is_regular_file() && e.path().extension() == ".dll")
            SendMessageA(g_hPlgList, LB_ADDSTRING, 0, (LPARAM)("[DISABLED] " + e.path().filename().string()).c_str());
    if (sel >= 0) SendMessageA(g_hPlgList, LB_SETCURSEL, sel, 0);
}
static void ToggleSelectedCssePlugin() {
    if (!g_hPlgList) return;
    int sel = (int)SendMessageA(g_hPlgList, LB_GETCURSEL, 0, 0);
    if (sel < 0) return;
    char buf[256]{}; SendMessageA(g_hPlgList, LB_GETTEXT, sel, (LPARAM)buf);
    std::string item(buf);
    fs::path pDir = R"(C:\OpenMW 0.51.0\OpenMW_Plugins)", dDir = pDir / ".disabled";
    fs::create_directories(dDir);
    std::error_code ec;
    if (item.rfind("[ACTIVE]", 0) == 0) {
        std::string dll = item.substr(11);
        fs::rename(pDir / dll, dDir / dll, ec);
        AppendLog(ec ? ("[CSSE] Cannot disable in-use DLL (exit OpenMW first): " + dll) : ("[CSSE] Disabled " + dll));
    } else if (item.rfind("[DISABLED]", 0) == 0) {
        std::string dll = item.substr(11);
        fs::rename(dDir / dll, pDir / dll, ec);
        if (!ec) { SendOpenMWPluginCmd("reload_all", "now"); AppendLog("[CSSE] Enabled & triggered hot-reload: " + dll); }
    }
    RefreshCssePluginList();
}

static std::string ReadOpenMWCfgSummary() {
    fs::path cfg = R"(C:\Modlists\NEMAS\profiles\NEMAS\openmw.cfg)";
    if (!fs::exists(cfg)) return "[INFO] openmw.cfg not found at C:\\Morrowind Remastered\\profiles\\DEv\\openmw.cfg";
    std::ifstream f(cfg);
    std::string line, out = "[ACTIVE PROFILE] " + cfg.string() + "\r\n==================================================================\r\n";
    int nData = 0, nContent = 0;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("data=", 0) == 0) { nData++; out += "[DATA]    " + line.substr(5) + "\r\n"; }
        else if (line.rfind("content=", 0) == 0) { nContent++; out += "[CONTENT] " + line.substr(8) + "\r\n"; }
    }
    return "Data Paths: " + std::to_string(nData) + " | Active Content Plugins: " + std::to_string(nContent) + "\r\n" + out;
}

static std::string ReadOpenMWLogErrors() {
    char* up = nullptr; size_t len = 0;
    _dupenv_s(&up, &len, "USERPROFILE");
    fs::path logP = fs::path(up ? up : "C:\\Users\\s9045") / "OneDrive\\Documents\\My Games\\OpenMW\\openmw.log";
    if (up) free(up);
    if (!fs::exists(logP)) return "[INFO] openmw.log not found at " + logP.string();
    std::ifstream f(logP);
    std::string line, errs;
    int errCount = 0;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.find(" E]") != std::string::npos || line.find("Lua error") != std::string::npos || line.find("Warning:") != std::string::npos) {
            errCount++;
            errs += line + "\r\n";
        }
    }
    if (errs.empty()) errs = "[CLEAN] 0 errors or warnings in latest openmw.log!\r\n";
    return "[OPENMW.LOG] " + logP.string() + " | Errors/Warnings: " + std::to_string(errCount) + "\r\n==================================================================\r\n" + errs;
}

static void UpdateCursorStatus() {
    if (!g_hCode || !g_hStatus) return;
    CHARRANGE cr{};
    SendMessageA(g_hCode, EM_EXGETSEL, 0, (LPARAM)&cr);
    LRESULT ln = SendMessageA(g_hCode, EM_EXLINEFROMCHAR, 0, (LPARAM)cr.cpMin);
    LRESULT lineStart = SendMessageA(g_hCode, EM_LINEINDEX, (WPARAM)ln, 0);
    std::string st = "  Ln " + std::to_string((long)ln + 1) + ", Col " + std::to_string((long)(cr.cpMin - lineStart) + 1) + "   |   ChitLang v8.3.1 (SDK v20) (Pure C++20)   |   Ctrl+S Save | Ctrl+F Find | Ctrl+L Lint | F5 Build & Launch";
    SetWindowTextA(g_hStatus, st.c_str());
}

static LRESULT CALLBACK CodeEditSubProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_CHAR && wParam == '\t') {
        SendMessageA(hWnd, EM_REPLACESEL, TRUE, (LPARAM)"    ");
        UpdateCursorStatus();
        return 0;
    }
    if (msg == WM_CHAR && wParam == '\r') {
        CHARRANGE cr{};
        SendMessageA(hWnd, EM_EXGETSEL, 0, (LPARAM)&cr);
        LRESULT ln = SendMessageA(hWnd, EM_EXLINEFROMCHAR, 0, (LPARAM)cr.cpMin);
        char lineBuf[512]{};
        *(WORD*)lineBuf = sizeof(lineBuf) - 1;
        LRESULT len = SendMessageA(hWnd, EM_GETLINE, (WPARAM)ln, (LPARAM)lineBuf);
        lineBuf[len] = '\0';
        std::string cur(lineBuf);
        std::string indent = "\r\n";
        for (char c : cur) { if (c == ' ') indent += ' '; else break; }
        while (!cur.empty() && (cur.back() == ' ' || cur.back() == '\r' || cur.back() == '\n')) cur.pop_back();
        if (!cur.empty() && cur.back() == ':') indent += "    ";
        SendMessageA(hWnd, EM_REPLACESEL, TRUE, (LPARAM)indent.c_str());
        UpdateCursorStatus();
        return 0;
    }
    LRESULT r = CallWindowProcA(g_origCodeProc, hWnd, msg, wParam, lParam);
    if (msg == WM_KEYUP || msg == WM_LBUTTONUP) UpdateCursorStatus();
    return r;
}

static void OpenFindDialog() {
    if (!g_findMsg) g_findMsg = RegisterWindowMessageA(FINDMSGSTRINGA);
    ZeroMemory(&g_fr, sizeof(g_fr));
    g_fr.lStructSize = sizeof(g_fr);
    g_fr.hwndOwner = g_hWnd;
    g_fr.lpstrFindWhat = g_findBuf;
    g_fr.wFindWhatLen = sizeof(g_findBuf);
    g_fr.Flags = FR_DOWN;
    FindTextA(&g_fr);
}

static int g_navPage = 0, g_issueBadge = 0, g_csseBadge = 0, g_scanState = 0; static bool g_modToolsOpen = false;
static float g_scanAngle = 0.0f, g_scanPct = 0.0f; static LARGE_INTEGER g_qpcFreq{}, g_qpcLast{};
static std::atomic<bool> g_scanRunning{false};
static std::mutex g_scanMtx;
static std::string g_scanResultRaw, g_scanHeadline = "All clear! No issues found.", g_scanDetail = "Your OpenMW scripts, .omwscripts, and plugin load order look healthy.";
static HWND g_hWinMin = nullptr, g_hWinMax = nullptr, g_hWinClose = nullptr, g_hNavHealth = nullptr, g_hNavFolder = nullptr, g_hNavEditor = nullptr, g_hNavLive = nullptr, g_hNavCfg = nullptr, g_hNavLog = nullptr;
static HWND g_hHeroScan = nullptr, g_hHeroFix = nullptr, g_hHeroSwitch = nullptr, g_hHeroDeep = nullptr, g_hBotAction = nullptr, g_hResBack = nullptr;
static HFONT g_hHeroTitleFont = nullptr, g_hHeroSubFont = nullptr, g_hBoldFont = nullptr, g_hBadgeFont = nullptr;
static std::string g_lastHealthSummary = "Ready to scan your OpenMW scripts, .omwscripts, and plugin load order.";
static size_t g_activeProfileIdx = 0;
static std::vector<DetectedProfile> g_detectedProfiles;
static fs::path g_selModsDir, g_selCfgPath;
static bool g_hasCustomSel = false;

static void GdipFillRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, Gdiplus::Color fill, Gdiplus::Color stroke = Gdiplus::Color(0,0,0,0)) {
    Gdiplus::GraphicsPath path; float d = std::min(r * 2.0f, std::min(h, w));
    path.AddArc(x, y, d, d, 180, 90); path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90); path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure(); Gdiplus::SolidBrush br(fill); g.FillPath(&br, &path);
    if (stroke.GetA() > 0) { Gdiplus::Pen pen(stroke, 1.0f); g.DrawPath(&pen, &path); }
}

static void DrawModernControl(const DRAWITEMSTRUCT* dis) {
    if (!dis) return;
    HDC hdc = dis->hDC; RECT rc = dis->rcItem; int id = (int)dis->CtlID;
    int w = rc.right - rc.left, h = rc.bottom - rc.top; if (w <= 0 || h <= 0) return;
    HDC memDC = CreateCompatibleDC(hdc); HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h); HGDIOBJ oldBmp = SelectObject(memDC, memBmp);
    char text[128]{}; GetWindowTextA(dis->hwndItem, text, sizeof(text)); std::string lbl(text);
    bool pressed = (dis->itemState & ODS_SELECTED) != 0, isNav = (id >= 3001 && id <= 3005), isAct = (isNav && (id - 3001) == g_navPage);
    bool isWinBtn = (id >= 3020 && id <= 3022); COLORREF pCol = isWinBtn ? RGB(20, 23, 32) : (isNav ? RGB(25, 29, 40) : ((id == 3012) ? RGB(33, 38, 52) : ((id == 3014) ? RGB(27, 32, 44) : RGB(35, 40, 54))));
    HBRUSH fb = CreateSolidBrush(pCol); RECT zrc{0, 0, w, h}; FillRect(memDC, &zrc, fb); DeleteObject(fb);
    Gdiplus::Graphics g(memDC); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); Gdiplus::Color bg(255, 43, 50, 69), bd(255, 58, 67, 92); COLORREF fg = RGB(226, 232, 240); float rad = 8.0f;
    if (isWinBtn) { bg = pressed ? (id == 3022 ? Gdiplus::Color(255, 225, 29, 72) : Gdiplus::Color(255, 43, 50, 69)) : Gdiplus::Color(255, 20, 23, 32); bd = Gdiplus::Color(0,0,0,0); fg = RGB(203, 213, 225); rad = 0.0f; } else if (isNav) { bg = isAct ? Gdiplus::Color(255, 43, 50, 69) : (pressed ? Gdiplus::Color(255, 34, 39, 54) : Gdiplus::Color(255, 25, 29, 40)); bd = Gdiplus::Color(0,0,0,0); fg = isAct ? RGB(255,255,255) : RGB(160,174,192); }
    else if (id == 3010 || id == 3014 || lbl.find("Build") != std::string::npos) { bg = pressed ? Gdiplus::Color(255, 29, 78, 216) : Gdiplus::Color(255, 37, 99, 235); bd = Gdiplus::Color(0,0,0,0); fg = RGB(255,255,255); rad = (float)h * 0.5f; }
    else if (id == 3011 || id == 3012 || lbl.find("AutoFix") != std::string::npos) { bg = pressed ? Gdiplus::Color(255, 21, 128, 61) : Gdiplus::Color(255, 22, 163, 74); bd = Gdiplus::Color(0,0,0,0); fg = RGB(255,255,255); rad = (float)h * 0.5f; }
    else if (id == 3013 || id == 3015) { bg = pressed ? Gdiplus::Color(255, 55, 65, 81) : Gdiplus::Color(255, 43, 50, 69); rad = (float)h * 0.5f; }
    else if (pressed) bg = Gdiplus::Color(255, 55, 65, 81);
    GdipFillRoundRect(g, 0.5f, 0.5f, (float)w - 1.5f, (float)h - 1.5f, rad, bg, bd);
    int badge = (id == 3001) ? g_issueBadge : ((id == 3003) ? g_csseBadge : 0);
    if (isNav && badge > 0) GdipFillRoundRect(g, (float)w - 34.0f, ((float)h - 20.0f) * 0.5f, 24.0f, 20.0f, 10.0f, Gdiplus::Color(255, 37, 99, 235));
    SetBkMode(memDC, TRANSPARENT); SetTextColor(memDC, fg);
    HFONT fnt = ((isAct || id == 3010 || id == 3014) && g_hBoldFont) ? g_hBoldFont : g_hUiFont;
    HGDIOBJ of = fnt ? SelectObject(memDC, fnt) : nullptr;
    if (isNav) {
        RECT tr{ (id >= 3002 && id <= 3005) ? 28 : 16, 0, w - 40, h }; DrawTextA(memDC, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        if (badge > 0) { if (g_hBadgeFont) SelectObject(memDC, g_hBadgeFont); SetTextColor(memDC, RGB(255,255,255)); std::string bs = std::to_string(badge); RECT br{ w - 34, 0, w - 10, h }; DrawTextA(memDC, bs.c_str(), -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); }
    } else if (isWinBtn) { Gdiplus::Pen wPen(Gdiplus::Color(255, 203, 213, 225), 1.35f); float mx = w * 0.5f, my = h * 0.5f; if (id == 3020) g.DrawLine(&wPen, mx - 5.0f, my, mx + 5.0f, my); else if (id == 3021) g.DrawRectangle(&wPen, mx - 4.5f, my - 4.5f, 9.0f, 9.0f); else { g.DrawLine(&wPen, mx - 4.5f, my - 4.5f, mx + 4.5f, my + 4.5f); g.DrawLine(&wPen, mx + 4.5f, my - 4.5f, mx - 4.5f, my + 4.5f); } } else DrawTextA(memDC, text, -1, &zrc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (of) { SelectObject(memDC, of); } BitBlt(hdc, rc.left, rc.top, w, h, memDC, 0, 0, SRCCOPY); SelectObject(memDC, oldBmp); DeleteObject(memBmp); DeleteDC(memDC);
}
static void SyncActiveProfileSelection() {
    if (g_hasCustomSel && !g_selCfgPath.empty()) return;
    if (!g_detectedProfiles.empty()) {
        if (g_activeProfileIdx >= g_detectedProfiles.size()) g_activeProfileIdx = 0;
        g_selModsDir = g_detectedProfiles[g_activeProfileIdx].modsDir;
        g_selCfgPath = g_detectedProfiles[g_activeProfileIdx].cfgPath;
    } else { g_selModsDir = R"(C:\OpenMW 0.51.0)"; g_selCfgPath = R"(C:\OpenMW 0.51.0\openmw.cfg)"; }
}

static void SyncHealthButtonsVisibility() {
    bool isHero = (g_navPage == 0);
    if (g_hHeroScan) ShowWindow(g_hHeroScan, (isHero && g_scanState == 0) ? SW_SHOW : SW_HIDE);
    if (g_hHeroDeep) ShowWindow(g_hHeroDeep, (isHero && g_scanState == 0) ? SW_SHOW : SW_HIDE);
    if (g_hHeroFix)  ShowWindow(g_hHeroFix,  (isHero && (g_scanState == 0 || g_scanState == 2)) ? SW_SHOW : SW_HIDE);
    if (g_hResBack)  ShowWindow(g_hResBack,  (isHero && g_scanState == 2) ? SW_SHOW : SW_HIDE);
    if (g_hBotAction) ShowWindow(g_hBotAction, isHero ? SW_SHOW : SW_HIDE);
}

static void SwitchNavPage(HWND hWnd, int page) {
    g_navPage = page;
    SyncHealthButtonsVisibility();
    for (HWND c : { g_hPath, g_hBtnNew, g_hBtnOpen, g_hBtnSave, g_hCode, g_hLog, g_hBtnFmt, g_hBtnLint, g_hBtnAudit, g_hBtnEmit, g_hBtnPack, g_hBtnAutofix, g_hBtnBuild, g_hBtnDev }) if (c) ShowWindow(c, page == 1 ? SW_SHOW : SW_HIDE);
    for (HWND c : { g_hLive, g_hLuaInj, g_hBtnInj, g_hBtnReload, g_hPlgList, g_hBtnToggle, g_hBtnPing, g_hConIn, g_hBtnCon }) if (c) ShowWindow(c, page == 2 ? SW_SHOW : SW_HIDE);
    if (g_hCfg) ShowWindow(g_hCfg, page == 3 ? SW_SHOW : SW_HIDE);
    if (g_hOmwLog) ShowWindow(g_hOmwLog, page == 4 ? SW_SHOW : SW_HIDE);
    if (page == 2) { RefreshCssePluginList(); SetWindowTextA(g_hLive, ReadOpenMWSharedState().c_str()); }
    if (page == 3) {
        if (!g_selCfgPath.empty() && fs::exists(g_selCfgPath)) {
            std::ifstream cf(g_selCfgPath, std::ios::binary);
            std::string txt((std::istreambuf_iterator<char>(cf)), std::istreambuf_iterator<char>());
            SetWindowTextA(g_hCfg, ("[OPENMW.CFG] " + g_selCfgPath.string() + "\r\n========================================\r\n" + txt).c_str());
        } else SetWindowTextA(g_hCfg, ReadOpenMWCfgSummary().c_str());
    }
    if (page == 4) SetWindowTextA(g_hOmwLog, ReadOpenMWLogErrors().c_str());
    for (HWND nb : { g_hNavHealth, g_hNavEditor, g_hNavLive, g_hNavCfg, g_hNavLog }) if (nb) InvalidateRect(nb, nullptr, TRUE);
    InvalidateRect(hWnd, nullptr, TRUE);
}

static void ParseScanSummaryForUser(const std::string& out, bool wasFix) {
    size_t sp = out.rfind("[DOCTOR]");
    if (sp == std::string::npos) { g_scanHeadline = wasFix ? "Auto-Fix complete!" : "Scan complete!"; g_scanDetail = "Click 'Open Report' below to inspect your full modlist audit."; return; }
    std::string line = out.substr(sp); size_t nl = line.find_first_of("\r\n"); if (nl != std::string::npos) line = line.substr(0, nl);
    g_lastHealthSummary = line;
    auto ex = [&](const char* k) { size_t p = line.find(k); return (p != std::string::npos) ? std::atoi(line.c_str() + p + strlen(k)) : 0; };
    int total = ex("Scanned ") + ex("auto-skipped "); int plg = ex("& "), boms = ex("BOMs: "), cas = ex("Casing: "), dead = ex("Dead .omwscripts: "), reqs = ex("Missing require(): "), mst = ex("Master issues: "), mcfg = ex("Missing content=: ");
    g_issueBadge = dead + reqs + mst + mcfg;
    if (wasFix) { g_scanHeadline = "Auto-Fix finished with backups saved"; g_scanDetail = "Cleaned " + std::to_string(boms + cas) + " script formatting issues and commented out broken entries (.bak backups saved)."; }
    else if (g_issueBadge == 0) { g_scanHeadline = "Your modlist looks great!"; g_scanDetail = "Checked " + std::to_string(total) + " scripts & " + std::to_string(plg) + " plugins - 0 broken .omwscripts, 0 missing masters, 0 missing plugins."; }
    else { g_scanHeadline = "Found " + std::to_string(g_issueBadge) + " items to review"; g_scanDetail = "Checked " + std::to_string(total) + " scripts & " + std::to_string(plg) + " plugins: " + std::to_string(dead) + " broken .omwscripts, " + std::to_string(reqs) + " missing Lua modules, " + std::to_string(mst + mcfg) + " load-order issues."; }
}

static void StartAnimatedScan(HWND hWnd, const std::string& flags) {
    if (g_scanRunning.load()) return;
    SyncActiveProfileSelection();
    if (g_selCfgPath.empty() || !fs::exists(g_selCfgPath)) { MessageBoxA(hWnd, "Click 'Switch Modlist...' in the bottom-left sidebar to select openmw.cfg.", "Chit Studio Ã¢â‚¬â€ Health Check", MB_OK | MB_ICONWARNING); return; }
    g_scanState = 1; g_scanPct = 4.0f; g_scanAngle = 0.0f; g_scanRunning.store(true);
    SyncHealthButtonsVisibility(); InvalidateRect(hWnd, nullptr, TRUE); QueryPerformanceFrequency(&g_qpcFreq); QueryPerformanceCounter(&g_qpcLast); SetTimer(hWnd, 2, 4, nullptr);
    fs::path mDir = g_selModsDir, cPath = g_selCfgPath;
    std::thread([hWnd, mDir, cPath, flags]() {
        ULONGLONG t0 = GetTickCount64();
        std::string res = RunDoctorProcess(mDir, cPath, flags);
        ULONGLONG el = GetTickCount64() - t0;
        if (el < 950) Sleep((DWORD)(950 - el));
        { std::lock_guard<std::mutex> lk(g_scanMtx); g_scanResultRaw = std::move(res); }
        g_scanRunning.store(false);
        PostMessageA(hWnd, WM_APP + 1, flags.find("--fix") != std::string::npos ? 1 : 0, 0);
    }).detach();
}
static void LayoutControls(int w, int h) {
    int topH = 40, sideW = 228, cx = sideW + 16, cw = std::max(300, w - sideW - 32); if (g_hWinMin) MoveWindow(g_hWinMin, w - 138, 0, 46, topH, TRUE); if (g_hWinMax) MoveWindow(g_hWinMax, w - 92, 0, 46, topH, TRUE); if (g_hWinClose) MoveWindow(g_hWinClose, w - 46, 0, 46, topH, TRUE);
    if (g_hNavHealth) MoveWindow(g_hNavHealth, 12, topH + 16, sideW - 24, 38, TRUE);
    if (g_hNavFolder) MoveWindow(g_hNavFolder, 12, topH + 60, sideW - 24, 36, TRUE);
    if (g_hNavEditor) MoveWindow(g_hNavEditor, 18, topH + 100, sideW - 30, 34, TRUE);
    if (g_hNavLive)   MoveWindow(g_hNavLive,   18, topH + 136, sideW - 30, 34, TRUE);
    if (g_hNavCfg)    MoveWindow(g_hNavCfg,    18, topH + 172, sideW - 30, 34, TRUE);
    if (g_hNavLog)    MoveWindow(g_hNavLog,    18, topH + 208, sideW - 30, 34, TRUE);
    if (g_hHeroSwitch) MoveWindow(g_hHeroSwitch, 24, h - 54, sideW - 48, 32, TRUE);
    int midX = sideW + (w - sideW) / 2, heroY = topH + (h - topH - 76) / 2 + 44;
    if (g_hHeroScan) MoveWindow(g_hHeroScan, midX - 155, heroY, 146, 38, TRUE);
    if (g_hHeroFix)  MoveWindow(g_hHeroFix,  (g_scanState == 2) ? (midX - 155) : (midX + 9), heroY, 146, 38, TRUE);
    if (g_hResBack)  MoveWindow(g_hResBack,  midX + 9, heroY, 146, 38, TRUE);
    if (g_hHeroDeep) MoveWindow(g_hHeroDeep, midX - 80,  heroY + 48, 160, 28, TRUE);
    if (g_hBotAction) MoveWindow(g_hBotAction, w - 156, h - 54, 134, 34, TRUE);
    int top = topH + 54, logH = 136, codeY = top + 40, codeH = std::max(120, h - codeY - logH - 56);
    if (g_hPath) MoveWindow(g_hPath, cx + 8, top + 4, cw - 262, 22, TRUE);
    if (g_hBtnNew)  MoveWindow(g_hBtnNew,  cx + cw - 238, top, 74, 26, TRUE);
    if (g_hBtnOpen) MoveWindow(g_hBtnOpen, cx + cw - 160, top, 74, 26, TRUE);
    if (g_hBtnSave) MoveWindow(g_hBtnSave, cx + cw - 82,  top, 82, 26, TRUE);
    if (g_hCode) MoveWindow(g_hCode, cx + 6, codeY + 6, cw - 12, codeH - 12, TRUE);
    int btnY = codeY + codeH + 8;
    if (g_hBtnFmt)     MoveWindow(g_hBtnFmt,     cx,       btnY, 82, 28, TRUE);
    if (g_hBtnLint)    MoveWindow(g_hBtnLint,    cx + 88,  btnY, 76, 28, TRUE);
    if (g_hBtnAudit)   MoveWindow(g_hBtnAudit,   cx + 170, btnY, 92, 28, TRUE);
    if (g_hBtnEmit)    MoveWindow(g_hBtnEmit,    cx + 268, btnY, 80, 28, TRUE);
    if (g_hBtnPack)    MoveWindow(g_hBtnPack,    cx + 354, btnY, 88, 28, TRUE);
    if (g_hBtnAutofix) MoveWindow(g_hBtnAutofix, cx + 448, btnY, 98, 28, TRUE);
    if (g_hBtnBuild)   MoveWindow(g_hBtnBuild,   cx + cw - 216, btnY, 102, 28, TRUE);
    if (g_hBtnDev)     MoveWindow(g_hBtnDev,     cx + cw - 108, btnY, 108, 28, TRUE);
    if (g_hLog) MoveWindow(g_hLog, cx + 6, btnY + 40, cw - 12, h - (btnY + 58), TRUE);
    int mgrW = 260;
    if (g_hLive)      MoveWindow(g_hLive,      cx + 6, 62, cw - mgrW - 24, h - 200, TRUE);
    if (g_hPlgList)   MoveWindow(g_hPlgList,   cx + cw - mgrW + 6, 62, mgrW - 12, h - 236, TRUE);
    if (g_hBtnToggle) MoveWindow(g_hBtnToggle, cx + cw - mgrW, h - 162, mgrW, 28, TRUE);
    if (g_hConIn)     MoveWindow(g_hConIn,     cx, h - 124, cw - 170, 28, TRUE);
    if (g_hBtnCon)    MoveWindow(g_hBtnCon,    cx + cw - 162, h - 124, 162, 28, TRUE);
    if (g_hLuaInj)    MoveWindow(g_hLuaInj,    cx, h - 90, cw - 170, 28, TRUE);
    if (g_hBtnInj)    MoveWindow(g_hBtnInj,    cx + cw - 162, h - 90, 162, 28, TRUE);
    if (g_hBtnReload) MoveWindow(g_hBtnReload, cx, h - 52, 160, 28, TRUE);
    if (g_hBtnPing)   MoveWindow(g_hBtnPing,   cx + 168, h - 52, 160, 28, TRUE);
    if (g_hCfg)    MoveWindow(g_hCfg,    cx + 6, 62, cw - 12, h - 84, TRUE);
    if (g_hOmwLog) MoveWindow(g_hOmwLog, cx + 6, 62, cw - 12, h - 84, TRUE);
}
static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            BOOL dm = TRUE; DwmSetWindowAttribute(hWnd, 20, &dm, sizeof(dm)); int rPref = 2; DwmSetWindowAttribute(hWnd, 33, &rPref, sizeof(rPref)); COLORREF bCol = RGB(20, 23, 32); DwmSetWindowAttribute(hWnd, 34, &bCol, sizeof(bCol)); g_hWinMin = CreateWindowExA(0, "BUTTON", "-", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3020, nullptr, nullptr); g_hWinMax = CreateWindowExA(0, "BUTTON", "[]", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3021, nullptr, nullptr); g_hWinClose = CreateWindowExA(0, "BUTTON", "X", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3022, nullptr, nullptr);
            g_hBgBrush = CreateSolidBrush(RGB(35, 40, 54)); g_hEditBrush = CreateSolidBrush(RGB(25, 29, 40));
            g_hUiFont = CreateFontA(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI Variable Text");
            g_hBoldFont = CreateFontA(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI Variable Text");
            g_hBadgeFont = CreateFontA(-11, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI Variable Text");
            g_hHeroTitleFont = CreateFontA(-28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI Variable Display");
            g_hHeroSubFont = CreateFontA(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI Variable Text");
            g_hCodeFont = CreateFontA(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, "Cascadia Code");
            g_detectedProfiles = EnumerateOpenMWProfiles(); SyncActiveProfileSelection();
            g_hNavHealth = CreateWindowExA(0, "BUTTON", "Health Check", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3001, nullptr, nullptr); g_hNavFolder = CreateWindowExA(0, "BUTTON", "Modding Tools  >", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3009, nullptr, nullptr);
            g_hNavEditor = CreateWindowExA(0, "BUTTON", "Script Studio", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3002, nullptr, nullptr);
            g_hNavLive = CreateWindowExA(0, "BUTTON", "Live OpenMW (CSSE)", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3003, nullptr, nullptr);
            g_hNavCfg = CreateWindowExA(0, "BUTTON", "Load Order & Config", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3004, nullptr, nullptr);
            g_hNavLog = CreateWindowExA(0, "BUTTON", "Engine Logs", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3005, nullptr, nullptr);
            g_hHeroScan = CreateWindowExA(0, "BUTTON", "Scan now", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3010, nullptr, nullptr);
            g_hHeroFix = CreateWindowExA(0, "BUTTON", "Scan & Auto-Fix", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3011, nullptr, nullptr);
            g_hHeroSwitch = CreateWindowExA(0, "BUTTON", "Switch Modlist...", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3012, nullptr, nullptr);
            g_hHeroDeep = CreateWindowExA(0, "BUTTON", "Deep Full Re-Scan", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3013, nullptr, nullptr);
            g_hBotAction = CreateWindowExA(0, "BUTTON", "Open Report", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3014, nullptr, nullptr);
            g_hResBack = CreateWindowExA(0, "BUTTON", "Scan Again", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)3015, nullptr, nullptr);
            g_hPath = CreateWindowExA(0, "EDIT", "", WS_CHILD | ES_AUTOHSCROLL, 0,0,0,0, hWnd, (HMENU)IDC_PATH_EDIT, nullptr, nullptr);
            g_hBtnNew = CreateWindowExA(0, "BUTTON", "New", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_NEW, nullptr, nullptr);
            g_hBtnOpen = CreateWindowExA(0, "BUTTON", "Open", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_OPEN, nullptr, nullptr);
            g_hBtnSave = CreateWindowExA(0, "BUTTON", "Save", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_SAVE, nullptr, nullptr);
            g_hCode = CreateWindowExA(0, RICHEDIT_CLASSA, "", WS_CHILD | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN, 0,0,0,0, hWnd, (HMENU)IDC_CODE_EDIT, nullptr, nullptr);
            SendMessageA(g_hCode, EM_SETBKGNDCOLOR, 0, (LPARAM)RGB(25, 29, 40)); SendMessageA(g_hCode, EM_SETEVENTMASK, 0, ENM_CHANGE);
            g_hLog = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY, 0,0,0,0, hWnd, (HMENU)IDC_LOG_EDIT, nullptr, nullptr);
            g_hBtnFmt = CreateWindowExA(0, "BUTTON", "Format", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_FMT, nullptr, nullptr);
            g_hBtnLint = CreateWindowExA(0, "BUTTON", "Lint", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_LINT, nullptr, nullptr);
            g_hBtnAudit = CreateWindowExA(0, "BUTTON", "Audit 100/100", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_AUDIT, nullptr, nullptr);
            g_hBtnEmit = CreateWindowExA(0, "BUTTON", "Emit Lua", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_EMIT, nullptr, nullptr);
            g_hBtnPack = CreateWindowExA(0, "BUTTON", "Package ZIP", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_PACK, nullptr, nullptr);
            g_hBtnAutofix = CreateWindowExA(0, "BUTTON", "Engine AutoFix", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_AUTOFIX, nullptr, nullptr);
            g_hBtnBuild = CreateWindowExA(0, "BUTTON", "Build & Install", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_BUILD, nullptr, nullptr);
            g_hBtnDev = CreateWindowExA(0, "BUTTON", "Dev Hot-Reload", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_DEV, nullptr, nullptr);
            g_hCfg = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY, 0,0,0,0, hWnd, (HMENU)IDC_CFG_EDIT, nullptr, nullptr);
            g_hOmwLog = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY, 0,0,0,0, hWnd, (HMENU)IDC_OMWLOG_EDIT, nullptr, nullptr);
            g_origCodeProc = (WNDPROC)SetWindowLongPtrA(g_hCode, GWLP_WNDPROC, (LONG_PTR)CodeEditSubProc);
            g_hLive = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY, 0,0,0,0, hWnd, (HMENU)IDC_LIVE_EDIT, nullptr, nullptr);
            g_hPlgList = CreateWindowExA(0, "LISTBOX", "", WS_CHILD | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0,0,0,0, hWnd, (HMENU)IDC_PLG_LIST, nullptr, nullptr);
            g_hBtnToggle = CreateWindowExA(0, "BUTTON", "Enable / Disable Plugin", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_TOGGLE, nullptr, nullptr);
            g_hConIn = CreateWindowExA(0, "EDIT", "help", WS_CHILD | ES_AUTOHSCROLL, 0,0,0,0, hWnd, (HMENU)IDC_CON_INPUT, nullptr, nullptr);
            g_hBtnCon = CreateWindowExA(0, "BUTTON", "Run CSSE Command", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_CONSOLE, nullptr, nullptr);
            g_hLuaInj = CreateWindowExA(0, "EDIT", "ui.showMessage('ChitStudio Live!')", WS_CHILD | ES_AUTOHSCROLL, 0,0,0,0, hWnd, (HMENU)IDC_LUA_INJECT, nullptr, nullptr);
            g_hBtnInj = CreateWindowExA(0, "BUTTON", "Inject Live Lua", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_INJECT, nullptr, nullptr);
            g_hBtnReload = CreateWindowExA(0, "BUTTON", "Hot-Reload Plugins", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_RELOAD, nullptr, nullptr);
            g_hBtnPing = CreateWindowExA(0, "BUTTON", "Ping CSSE Bridge", WS_CHILD | BS_OWNERDRAW, 0,0,0,0, hWnd, (HMENU)IDC_BTN_PING, nullptr, nullptr);
            for (HWND ctl : { g_hPath, g_hLog, g_hLive, g_hPlgList, g_hConIn, g_hLuaInj, g_hCfg, g_hOmwLog }) { SendMessageA(ctl, WM_SETFONT, (WPARAM)g_hCodeFont, TRUE); SetWindowTheme(ctl, L"DarkMode_Explorer", nullptr); } SetWindowTheme(g_hCode, L"DarkMode_Explorer", nullptr);
            if (fs::exists("examples_kinetic_feel.chit")) LoadChitFileToEditor("examples_kinetic_feel.chit");
            SwitchNavPage(hWnd, 0); SetTimer(hWnd, 1, 500, nullptr); return 0;
        }
        case WM_NCCALCSIZE: if (wParam == TRUE) return 0; break; case WM_NCHITTEST: { LRESULT hit = DefWindowProcA(hWnd, msg, wParam, lParam); if (hit == HTCLIENT) { POINT pt{ (short)LOWORD(lParam), (short)HIWORD(lParam) }; ScreenToClient(hWnd, &pt); RECT rc{}; GetClientRect(hWnd, &rc); if (pt.x < 6 && pt.y < 6) return HTTOPLEFT; if (pt.x > rc.right - 6 && pt.y < 6) return HTTOPRIGHT; if (pt.x < 6 && pt.y > rc.bottom - 6) return HTBOTTOMLEFT; if (pt.x > rc.right - 6 && pt.y > rc.bottom - 6) return HTBOTTOMRIGHT; if (pt.x < 6) return HTLEFT; if (pt.x > rc.right - 6) return HTRIGHT; if (pt.y < 6) return HTTOP; if (pt.y > rc.bottom - 6) return HTBOTTOM; if (pt.y < 40 && pt.x < rc.right - 140) return HTCAPTION; } return hit; } case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{}; HDC hdc = BeginPaint(hWnd, &ps); RECT cr{}; GetClientRect(hWnd, &cr);
            int topH = 40, w = cr.right, h = cr.bottom, sideW = 228;
            if (w <= 0 || h <= 0) { EndPaint(hWnd, &ps); return 0; }
            HDC memDC = CreateCompatibleDC(hdc); HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h); HGDIOBJ oldBmp = SelectObject(memDC, memBmp);
            HBRUSH mainBr = CreateSolidBrush(RGB(35, 40, 54)); FillRect(memDC, &cr, mainBr); DeleteObject(mainBr);
            RECT topRc{ 0, 0, w, topH }; HBRUSH tb = CreateSolidBrush(RGB(20, 23, 32)); FillRect(memDC, &topRc, tb); DeleteObject(tb); RECT sideRc{ 0, topH, sideW, h }; HBRUSH sb = CreateSolidBrush(RGB(25, 29, 40)); FillRect(memDC, &sideRc, sb); DeleteObject(sb);
            Gdiplus::Graphics g(memDC); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias); GdipFillRoundRect(g, 14.0f, 8.0f, 24.0f, 24.0f, 6.0f, Gdiplus::Color(255, 37, 99, 235)); SetBkMode(memDC, TRANSPARENT); SetTextColor(memDC, RGB(255,255,255)); SelectObject(memDC, g_hBadgeFont); RECT icr{ 14, 8, 38, 32 }; DrawTextA(memDC, "CS", -1, &icr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); SetTextColor(memDC, RGB(241, 245, 249)); SelectObject(memDC, g_hBoldFont); RECT wtr{ 46, 0, 320, topH }; DrawTextA(memDC, "Chit Studio", -1, &wtr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            GdipFillRoundRect(g, 12.0f, (float)h - 108.0f, (float)sideW - 24.0f, 96.0f, 10.0f, Gdiplus::Color(255, 33, 38, 52), Gdiplus::Color(255, 48, 55, 74));
            SetBkMode(memDC, TRANSPARENT); SetTextColor(memDC, RGB(148, 163, 184)); SelectObject(memDC, g_hUiFont);
            RECT l1{ 24, h - 98, sideW - 24, h - 80 }; DrawTextA(memDC, "Active Modlist Profile", -1, &l1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
            SetTextColor(memDC, RGB(241, 245, 249)); SelectObject(memDC, g_hBoldFont);
            std::string pn = g_hasCustomSel ? g_selCfgPath.parent_path().filename().string() : (!g_detectedProfiles.empty() ? g_detectedProfiles[g_activeProfileIdx].label : "No modlist detected");
            RECT l2{ 24, h - 80, sideW - 24, h - 60 }; DrawTextA(memDC, pn.c_str(), -1, &l2, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            if (g_navPage == 0) {
int midX = sideW + (w - sideW) / 2, midY = topH + (h - topH - 76) / 2;
if (g_scanState == 0) {
GdipFillRoundRect(g, (float)midX - 46.0f, (float)midY - 152.0f, 92.0f, 92.0f, 46.0f, Gdiplus::Color(255, 43, 50, 69), Gdiplus::Color(255, 59, 130, 246));
SetTextColor(memDC, RGB(96, 165, 250)); SelectObject(memDC, g_hHeroTitleFont);
RECT ir{ midX - 46, midY - 152, midX + 46, midY - 60 }; DrawTextA(memDC, "CS", -1, &ir, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
SetTextColor(memDC, RGB(248, 250, 252));
RECT tr{ sideW + 24, midY - 46, w - 24, midY - 10 }; DrawTextA(memDC, "Run your modlist health check", -1, &tr, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
SetTextColor(memDC, RGB(148, 163, 184)); SelectObject(memDC, g_hHeroSubFont);
RECT sr{ sideW + 40, midY - 6, w - 40, midY + 38 }; DrawTextA(memDC, "Scan your OpenMW scripts, .omwscripts, and plugin load order in 0.2 seconds.\nDon't worry, no files will be modified without asking you first.", -1, &sr, DT_CENTER | DT_NOPREFIX);
} else if (g_scanState == 1) {
float cx = (float)midX - 58.0f, cy = (float)midY - 136.0f, dia = 116.0f;
Gdiplus::Pen trackPen(Gdiplus::Color(255, 45, 52, 72), 8.0f); g.DrawEllipse(&trackPen, cx, cy, dia, dia);
Gdiplus::Pen spinPen(Gdiplus::Color(255, 59, 130, 246), 8.0f); spinPen.SetStartCap(Gdiplus::LineCapRound); spinPen.SetEndCap(Gdiplus::LineCapRound);
g.DrawArc(&spinPen, cx, cy, dia, dia, g_scanAngle, 85.0f + g_scanPct * 2.4f);
int pctInt = std::min(99, (int)g_scanPct); std::string pctStr = std::to_string(pctInt) + "%";
SetTextColor(memDC, RGB(248, 250, 252)); SelectObject(memDC, g_hHeroTitleFont);
RECT pr{ midX - 58, midY - 136, midX + 58, midY - 20 }; DrawTextA(memDC, pctStr.c_str(), -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
const char* stT = (pctInt < 25) ? "Checking your OpenMW setup..." : ((pctInt < 55) ? "Scanning your mod folders..." : ((pctInt < 85) ? "Checking scripts & dependencies..." : "Verifying plugin load order..."));
const char* stS = (pctInt < 25) ? "Reading openmw.cfg and locating your active mod directories." : ((pctInt < 55) ? "Looking across all installed mods for file conflicts and missing scripts." : ((pctInt < 85) ? "Making sure Lua require() links and .omwscripts files are valid." : "Checking that master files load before the mods that depend on them."));
RECT tr{ sideW + 24, midY + 4, w - 24, midY + 40 }; DrawTextA(memDC, stT, -1, &tr, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
SetTextColor(memDC, RGB(148, 163, 184)); SelectObject(memDC, g_hHeroSubFont);
RECT sr{ sideW + 40, midY + 46, w - 40, midY + 86 }; DrawTextA(memDC, stS, -1, &sr, DT_CENTER | DT_NOPREFIX);
} else {
Gdiplus::Color rcCol = (g_issueBadge == 0) ? Gdiplus::Color(255, 34, 197, 94) : Gdiplus::Color(255, 59, 130, 246);
GdipFillRoundRect(g, (float)midX - 46.0f, (float)midY - 152.0f, 92.0f, 92.0f, 46.0f, Gdiplus::Color(255, 33, 42, 60), rcCol);
SetTextColor(memDC, (g_issueBadge == 0) ? RGB(74, 222, 128) : RGB(96, 165, 250)); SelectObject(memDC, g_hHeroTitleFont);
std::string bTxt = (g_issueBadge == 0) ? "OK" : std::to_string(g_issueBadge);
RECT ir{ midX - 46, midY - 152, midX + 46, midY - 60 }; DrawTextA(memDC, bTxt.c_str(), -1, &ir, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
SetTextColor(memDC, RGB(248, 250, 252));
RECT tr{ sideW + 24, midY - 46, w - 24, midY - 10 }; DrawTextA(memDC, g_scanHeadline.c_str(), -1, &tr, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
SetTextColor(memDC, RGB(148, 163, 184)); SelectObject(memDC, g_hHeroSubFont);
RECT sr{ sideW + 40, midY - 6, w - 40, midY + 38 }; DrawTextA(memDC, g_scanDetail.c_str(), -1, &sr, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
}
RECT br{ sideW, h - 76, w, h }; HBRUSH bbr = CreateSolidBrush(RGB(27, 32, 44)); FillRect(memDC, &br, bbr); DeleteObject(bbr);
SetTextColor(memDC, RGB(226, 232, 240)); SelectObject(memDC, g_hBoldFont);
RECT bt{ sideW + 24, h - 62, w - 175, h - 42 }; DrawTextA(memDC, "Latest Audit Status", -1, &bt, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
SetTextColor(memDC, RGB(148, 163, 184)); SelectObject(memDC, g_hUiFont);
RECT bs{ sideW + 24, h - 40, w - 175, h - 16 }; DrawTextA(memDC, g_lastHealthSummary.c_str(), -1, &bs, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}
BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY); SelectObject(memDC, oldBmp); DeleteObject(memBmp); DeleteDC(memDC); EndPaint(hWnd, &ps); return 0;
}
case WM_DRAWITEM: DrawModernControl(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam)); return TRUE;
case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORSTATIC: { HDC hdc = (HDC)wParam; SetTextColor(hdc, RGB(230, 237, 243)); SetBkColor(hdc, RGB(25, 29, 40)); return (LRESULT)g_hEditBrush; }
case WM_TIMER:
if (wParam == 1 && g_navPage == 2) SetWindowTextA(g_hLive, ReadOpenMWSharedState().c_str());
if (wParam == 2 && g_scanState == 1) { LARGE_INTEGER now{}; QueryPerformanceCounter(&now); float dt = (g_qpcFreq.QuadPart > 0) ? (float)(now.QuadPart - g_qpcLast.QuadPart) / (float)g_qpcFreq.QuadPart : 0.00416f; if (dt > 0.05f) dt = 0.05f; g_qpcLast = now; g_scanAngle = std::fmod(g_scanAngle + dt * 420.0f, 360.0f); if (g_scanPct < 97.0f) g_scanPct += (97.0f - g_scanPct) * (1.0f - std::exp(-dt * 4.5f)); InvalidateRect(hWnd, nullptr, FALSE); }
return 0;
case WM_APP + 1: {
KillTimer(hWnd, 2); std::string raw; { std::lock_guard<std::mutex> lk(g_scanMtx); raw = g_scanResultRaw; }
ParseScanSummaryForUser(raw, wParam != 0); g_scanState = 2; RECT cr{}; GetClientRect(hWnd, &cr); LayoutControls(cr.right, cr.bottom); SyncHealthButtonsVisibility();
if (g_hNavHealth) { InvalidateRect(g_hNavHealth, nullptr, TRUE); } InvalidateRect(hWnd, nullptr, TRUE); return 0;
}
case WM_SIZE: LayoutControls(LOWORD(lParam), HIWORD(lParam)); InvalidateRect(hWnd, nullptr, TRUE); return 0;
case WM_COMMAND: {
int id = LOWORD(wParam), code = HIWORD(wParam);
if (id == IDC_CODE_EDIT && code == EN_CHANGE) { HighlightChitSyntax(); return 0; }
if (id == 3009) { g_modToolsOpen = !g_modToolsOpen; SetWindowTextA(g_hNavFolder, g_modToolsOpen ? "Modding Tools  v" : "Modding Tools  >"); for (HWND sb : { g_hNavEditor, g_hNavLive, g_hNavCfg, g_hNavLog }) if (sb) ShowWindow(sb, g_modToolsOpen ? SW_SHOW : SW_HIDE); InvalidateRect(g_hNavFolder, nullptr, TRUE); return 0; } if (id == 3020) { ShowWindow(hWnd, SW_MINIMIZE); return 0; } if (id == 3021) { ShowWindow(hWnd, IsZoomed(hWnd) ? SW_RESTORE : SW_MAXIMIZE); return 0; } if (id == 3022) { PostMessageA(hWnd, WM_CLOSE, 0, 0); return 0; } if (id >= 3001 && id <= 3005) { if (id >= 3002 && !g_modToolsOpen) { g_modToolsOpen = true; SetWindowTextA(g_hNavFolder, "Modding Tools  v"); for (HWND sb : { g_hNavEditor, g_hNavLive, g_hNavCfg, g_hNavLog }) if (sb) ShowWindow(sb, SW_SHOW); } SwitchNavPage(hWnd, id - 3001); return 0; }
if (id == 3010) { StartAnimatedScan(hWnd, ""); return 0; }
if (id == 3011) { StartAnimatedScan(hWnd, " --fix"); return 0; }
if (id == 3013) { StartAnimatedScan(hWnd, " --full"); return 0; }
if (id == 3015) { g_scanState = 0; RECT cr{}; GetClientRect(hWnd, &cr); LayoutControls(cr.right, cr.bottom); SyncHealthButtonsVisibility(); InvalidateRect(hWnd, nullptr, TRUE); return 0; }
if (id == 3014) { fs::path rep = ResolveChitExe().parent_path() / "CHITSCRIPT_DOCTOR_REPORT.md"; if (fs::exists(rep)) ShellExecuteA(nullptr, "open", rep.string().c_str(), nullptr, nullptr, SW_SHOWNORMAL); else StartAnimatedScan(hWnd, ""); return 0; }
if (id == 3012) {
if (g_detectedProfiles.size() > 1 && !g_hasCustomSel) { g_activeProfileIdx = (g_activeProfileIdx + 1) % g_detectedProfiles.size(); SyncActiveProfileSelection(); InvalidateRect(hWnd, nullptr, TRUE); }
else { char fb[MAX_PATH]{}; OPENFILENAMEA ofn{}; ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = hWnd; ofn.lpstrFilter = "openmw.cfg\0openmw.cfg\0All\0*.\0"; ofn.lpstrFile = fb; ofn.nMaxFile = MAX_PATH; ofn.Flags = OFN_FILEMUSTEXIST; if (GetOpenFileNameA(&ofn)) { g_selCfgPath = fs::path(fb); fs::path m = g_selCfgPath.parent_path().parent_path().parent_path() / "mods"; g_selModsDir = fs::exists(m) ? m : g_selCfgPath.parent_path(); g_hasCustomSel = true; InvalidateRect(hWnd, nullptr, TRUE); } }
return 0;
}
if (id == IDC_BTN_SAVE) SaveEditorToFile();
else if (id == IDC_BTN_FMT) RunChitCommand("fmt", true);
else if (id == IDC_BTN_LINT) RunChitCommand("lint");
else if (id == IDC_BTN_AUDIT) RunChitCommand("audit");
else if (id == IDC_BTN_EMIT) RunChitCommand("emit");
else if (id == IDC_BTN_PACK) RunChitCommand("pack");
else if (id == IDC_BTN_AUTOFIX) RunChitCommand("autofix");
else if (id == IDC_BTN_RELOAD) { SendOpenMWPluginCmd("reload_all", "now"); RefreshCssePluginList(); }
else if (id == IDC_BTN_TOGGLE) ToggleSelectedCssePlugin();
else if (id == IDC_BTN_PING) { SendOpenMWPluginCmd("custom_ping", "studio_ping"); SetWindowTextA(g_hLive, ReadOpenMWSharedState().c_str()); }
else if (id == IDC_BTN_CONSOLE) { std::string cmdLine = GetWinText(g_hConIn); if (!cmdLine.empty()) { SendOpenMWPluginCmd("csse_console", cmdLine); Sleep(60); SetWindowTextA(g_hLive, ReadOpenMWSharedState().c_str()); } }
else if (id == IDC_BTN_INJECT) { std::string snip = GetWinText(g_hLuaInj); if (!snip.empty()) { SendOpenMWPluginCmd("EvalLua", snip); SetWindowTextA(g_hLive, ReadOpenMWSharedState().c_str()); } }
else if (id == IDC_BTN_BUILD) RunChitCommand("build");
else if (id == IDC_BTN_DEV) RunChitCommand("dev");
else if (id == IDC_BTN_OPEN || id == IDC_BTN_NEW) {
char fileBuf[MAX_PATH]{}; OPENFILENAMEA ofn{}; ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = hWnd; ofn.lpstrFilter = "ChitLang Script (.chit)\0*.chit\0All Files (.)\0*.*\0"; ofn.lpstrFile = fileBuf; ofn.nMaxFile = MAX_PATH; ofn.lpstrDefExt = "chit";
if (id == IDC_BTN_OPEN) { ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST; if (GetOpenFileNameA(&ofn)) LoadChitFileToEditor(fileBuf); }
else { ofn.Flags = OFN_OVERWRITEPROMPT; if (GetSaveFileNameA(&ofn)) { fs::path np(fileBuf); std::string modN = np.stem().string(); std::ofstream f(np, std::ios::binary); f << "mod \"" + modN + "\" version \"1.0.0\"\nimport math, entity, combat, world, native, ui\n\non key(\"G\"):\n    say \"" + modN + " active!\"\n"; } }
}
return 0;
}
case WM_DESTROY:
KillTimer(hWnd, 1); KillTimer(hWnd, 2);
for (HGDIOBJ obj : { (HGDIOBJ)g_hBgBrush, (HGDIOBJ)g_hEditBrush, (HGDIOBJ)g_hUiFont, (HGDIOBJ)g_hBoldFont, (HGDIOBJ)g_hBadgeFont, (HGDIOBJ)g_hHeroTitleFont, (HGDIOBJ)g_hHeroSubFont, (HGDIOBJ)g_hCodeFont }) if (obj) DeleteObject(obj);
PostQuitMessage(0); return 0;
}
return DefWindowProcA(hWnd, msg, wParam, lParam);
}int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    LoadLibraryA("msftedit.dll");
    INITCOMMONCONTROLSEX icex{ sizeof(icex), ICC_TAB_CLASSES };
    InitCommonControlsEx(&icex); ULONG_PTR gdiTok = 0; Gdiplus::GdiplusStartupInput gdiIn; Gdiplus::GdiplusStartup(&gdiTok, &gdiIn, nullptr);

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(1));
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(35, 40, 54));
    wc.lpszClassName = "ChitScriptNativeGuiClass";
    RegisterClassExA(&wc);

    g_hWnd = CreateWindowExA(0, wc.lpszClassName, "Chit Studio v8.3.1 (SDK v20) Ã¢â‚¬â€ OpenMW Modlist Health & ChitScript IDE",
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1040, 740, nullptr, nullptr, hInst, nullptr);
    ShowWindow(g_hWnd, nCmdShow);
    UpdateWindow(g_hWnd);

    MSG msg{};
    while (GetMessageA(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (msg.wParam == 'S') { SaveEditorToFile(); continue; }
            if (msg.wParam == 'L') { RunChitCommand("lint"); continue; }
            if (msg.wParam == 'F') { OpenFindDialog(); continue; }
        } else if (msg.message == WM_KEYDOWN && msg.wParam == VK_F5) {
            RunChitCommand("dev");
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}






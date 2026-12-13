// ============================================================
//  Windows XP 桌面模拟器 —— 安装向导 (setup)
//  单文件 Win32 程序：所有安装内容以 RCDATA 资源内嵌，
//  运行后解包到目标目录，可选创建桌面/开始菜单快捷方式。
//  不写注册表、不联网、不需要管理员权限（装在用户目录时）。
// ============================================================
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <objbase.h>
#include <string>
#include <vector>
#include <cstdlib>
#include <cwchar>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' \
version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// ---------------- 资源 ID ----------------
#define IDI_APP          1
#define IDI_BANNER       2
#define IDR_MANIFEST     9000

// ---------------- 控件 ID ----------------
#define IDC_NEXT        100
#define IDC_BACK        101
#define IDC_CANCEL      102
#define IDC_DIR         103
#define IDC_BROWSE      104
#define IDC_CHK_DESK    105
#define IDC_CHK_START   106
#define IDC_CHK_RUN     107
#define IDC_PROGRESS    108
#define IDC_STATUS      109
#define IDC_T1          120
#define IDC_B1          121
#define IDC_S1          122
#define IDC_T2          123
#define IDC_S2          124
#define IDC_T3          125
#define IDC_S3          126
#define IDC_T4          127
#define IDC_S4          128
#define IDC_T5          129
#define IDC_B5          130
#define IDC_S5          131
#define IDC_S6          132
#define IDC_WARN        133

// ---------------- 版本文案 ----------------
static const wchar_t* APP_NAME = L"Windows XP 桌面模拟器";
static const wchar_t* APP_VER  = L"版本 1.3";

// ---------------- 全局状态 ----------------
static HINSTANCE g_inst;
static HWND g_hwnd;
static HWND g_hNext, g_hBack, g_hCancel;
static HWND g_hDir, g_hBrowse, g_hChkDesk, g_hChkStart, g_hChkRun;
static HWND g_hProg, g_hStatus, g_hWarn;
static HWND g_hPage[5][4];          // 每页的静态控件
static int  g_page = 0;
static int  g_dpi = 96;
static bool g_installing = false;
static bool g_done = false;
static bool g_failed = false;
static std::wstring g_dir;          // 安装目录（不带尾部反斜杠）
static std::wstring g_err;
static int  g_arch = 1;             // 0 = x86，1 = x64，2 = ARM64（按当前机器自动判定）

struct Entry { int id; std::wstring rel; unsigned long size; };
static std::vector<Entry> g_entries;

static HFONT g_fTitle, g_fBody, g_fSmall, g_fBold, g_fBannerBig, g_fBannerSub, g_fEdit;
static HBRUSH g_brWhite;

// ---------------- 工具 ----------------
static int S(int v) { return MulDiv(v, g_dpi, 96); }

static void Pump() {
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) { PostQuitMessage(0); return; }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static bool FileExists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// 逐级创建 full 路径中除最后一段（文件名）以外的所有目录
static bool EnsureParentDir(const std::wstring& full) {
    std::wstring path = full;
    size_t pos = path.find_last_of(L'\\');
    if (pos == std::wstring::npos) return true;
    path.resize(pos);
    for (size_t i = 3; i <= path.size(); ++i) {          // 跳过 "C:\"
        if (i == path.size() || path[i] == L'\\') {
            std::wstring sub = path.substr(0, i);
            if (!sub.empty()) {
                CreateDirectoryW(sub.c_str(), nullptr);
            }
        }
    }
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static void MakeDefaultDir() {
    wchar_t buf[MAX_PATH] = { 0 };
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, buf)) && buf[0]) {
        g_dir = std::wstring(buf) + L"\\XPDesktop";
    } else {
        g_dir = L"C:\\XPDesktop";
    }
}

// ---------------- 架构检测 ----------------
// 0 = 32 位 x86，1 = 64 位 x64，2 = ARM64
static int DetectArch() {
    typedef BOOL (WINAPI* PFN_IsWow64Process2)(HANDLE, USHORT*, USHORT*);
    HMODULE k = GetModuleHandleW(L"kernel32.dll");
    if (k) {
        auto f = (PFN_IsWow64Process2)GetProcAddress(k, "IsWow64Process2");
        if (f) {
            USHORT procArch = 0, nativeArch = 0;
            if (f(GetCurrentProcess(), &procArch, &nativeArch)) {
                if (nativeArch == IMAGE_FILE_MACHINE_ARM64) return 2;
                if (nativeArch == IMAGE_FILE_MACHINE_AMD64) return 1;
                if (nativeArch == IMAGE_FILE_MACHINE_I386)  return 0;
            }
        }
    }
    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64) return 2;
    if (si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64) return 1;
    return 0;
}

static const wchar_t* ArchName(int a) {
    if (a == 2) return L"ARM64（ARM 原生）";
    if (a == 1) return L"64 位（x64）";
    return L"32 位（x86）";
}

// 当前架构对应的主程序在安装包里的名字
static const wchar_t* ArchExeName(int a) {
    if (a == 2) return L"XPDesktop.arm64.exe";
    if (a == 1) return L"XPDesktop.x64.exe";
    return L"XPDesktop.x86.exe";
}

// 安装完成后写一份版本信息，帮助用户确认自己装的是哪个架构
static void WriteVersionFile(const std::wstring& dir) {
    std::wstring p = dir + L"\\版本信息.txt";
    wchar_t buf[512];
    swprintf_s(buf, L"Windows XP 桌面模拟器 v1.3\r\n"
                    L"安装的架构：%ls\r\n"
                    L"可执行文件：XPDesktop.exe\r\n"
                    L"卸载方法：直接删除本目录，以及桌面 / 开始菜单里的 \u201CXP 桌面模拟器\u201D 快捷方式。\r\n",
               ArchName(g_arch));
    int need = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
    std::string s(need > 0 ? need - 1 : 0, 0);
    if (need > 1) WideCharToMultiByte(CP_UTF8, 0, buf, -1, &s[0], need, nullptr, nullptr);
    std::string out = "\xEF\xBB\xBF" + s;
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    WriteFile(h, out.data(), (DWORD)out.size(), &wr, nullptr);
    CloseHandle(h);
}

// ---------------- 清单 ----------------
static bool LoadManifest() {
    HRSRC hr = FindResourceW(g_inst, MAKEINTRESOURCEW(IDR_MANIFEST), RT_RCDATA);
    if (!hr) return false;
    HGLOBAL hg = LoadResource(g_inst, hr);
    DWORD sz = SizeofResource(g_inst, hr);
    const char* p = (const char*)LockResource(hg);
    if (!p || !sz) return false;

    std::string txt(p, sz);
    size_t i = 0;
    while (i < txt.size()) {
        size_t e = txt.find('\n', i);
        if (e == std::string::npos) e = txt.size();
        std::string line = txt.substr(i, e - i);
        i = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        Entry en;
        en.id  = _wtoi(Utf8ToWide(line.substr(0, t1)).c_str());
        en.rel = Utf8ToWide(line.substr(t1 + 1, t2 - t1 - 1));
        en.size = _wtol(Utf8ToWide(line.substr(t2 + 1)).c_str());
        if (en.id > 0) g_entries.push_back(en);
    }
    return !g_entries.empty();
}

// ---------------- 快捷方式 ----------------
static bool CreateShortcut(const std::wstring& lnk, const std::wstring& target,
                           const std::wstring& workDir, const std::wstring& desc,
                           const std::wstring& icon) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW, (void**)&sl)))
        return false;
    sl->SetPath(target.c_str());
    sl->SetWorkingDirectory(workDir.c_str());
    sl->SetDescription(desc.c_str());
    if (!icon.empty()) sl->SetIconLocation(icon.c_str(), 0);

    IPersistFile* pf = nullptr;
    bool ok = false;
    if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf))) {
        ok = SUCCEEDED(pf->Save(lnk.c_str(), TRUE));
        pf->Release();
    }
    sl->Release();
    return ok;
}

static std::wstring KnownFolder(int csidl) {
    wchar_t buf[MAX_PATH] = { 0 };
    if (SUCCEEDED(SHGetFolderPathW(nullptr, csidl | CSIDL_FLAG_CREATE, nullptr, 0, buf)))
        return buf;
    return L"";
}

// ---------------- 安装主流程 ----------------
static bool DoInstall() {
    std::wstring dir = g_dir;
    if (dir.empty()) { g_err = L"安装目录为空。"; return false; }
    if (dir.back() == L'\\') dir.pop_back();

    // 目标目录本身（逐级创建）
    EnsureParentDir(dir + L"\\x");
    if (!FileExists(dir)) {
        g_err = L"无法创建安装目录：\r\n" + dir + L"\r\n\r\n请换一个目录，或右键以管理员身份运行。";
        return false;
    }

    const int total = (int)g_entries.size();
    const std::wstring keepExe = ArchExeName(g_arch);
    for (int i = 0; i < total; ++i) {
        const Entry& e = g_entries[i];
        std::wstring rel = e.rel;
        for (auto& c : rel) if (c == L'/') c = L'\\';

        // 安装包里同时内嵌了 x86 / x64 / ARM64 三份主程序，
        // 只释放与当前机器匹配的那一份，并统一改名成 XPDesktop.exe
        if (rel == L"XPDesktop.x86.exe" || rel == L"XPDesktop.x64.exe" ||
            rel == L"XPDesktop.arm64.exe") {
            if (rel != keepExe) {
                if (g_hProg) SendMessageW(g_hProg, PBM_SETPOS, (WPARAM)((i + 1) * 100 / total), 0);
                continue;
            }
            rel = L"XPDesktop.exe";
        }
        std::wstring full = dir + L"\\" + rel;

        if (!EnsureParentDir(full)) {
            g_err = L"无法创建子目录：\r\n" + full;
            return false;
        }
        HRSRC hr = FindResourceW(g_inst, MAKEINTRESOURCEW(e.id), RT_RCDATA);
        if (!hr) {
            g_err = L"安装包数据不完整（缺少资源块），请重新下载。";
            return false;
        }
        DWORD sz = SizeofResource(g_inst, hr);
        const void* src = LockResource(LoadResource(g_inst, hr));
        if (!src) { g_err = L"读取安装包数据失败。"; return false; }

        HANDLE h = CreateFileW(full.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            g_err = L"无法写入文件：\r\n" + full +
                    L"\r\n\r\n如果安装到 C:\\Program Files，请改到用户目录，或右键以管理员身份运行。";
            return false;
        }
        DWORD wr = 0;
        BOOL ok = WriteFile(h, src, sz, &wr, nullptr);
        CloseHandle(h);
        if (!ok || wr != sz) { g_err = L"写入文件失败：\r\n" + full; return false; }

        if (g_hProg) SendMessageW(g_hProg, PBM_SETPOS, (WPARAM)((i + 1) * 100 / total), 0);
        if (g_hStatus) SetWindowTextW(g_hStatus, rel.c_str());
        if ((i & 3) == 0) Pump();
    }

    std::wstring exe = dir + L"\\XPDesktop.exe";
    std::wstring ico = dir + L"\\xp.ico";
    WriteVersionFile(dir);

    if (SendMessageW(g_hChkDesk, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        std::wstring d = KnownFolder(CSIDL_DESKTOPDIRECTORY);
        if (!d.empty())
            CreateShortcut(d + L"\\XP 桌面模拟器.lnk", exe, dir, APP_NAME, ico);
    }
    if (SendMessageW(g_hChkStart, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        std::wstring d = KnownFolder(CSIDL_PROGRAMS);
        if (!d.empty())
            CreateShortcut(d + L"\\XP 桌面模拟器.lnk", exe, dir, APP_NAME, ico);
    }
    return true;
}

// ---------------- 界面 ----------------
static HWND MakeStatic(HWND parent, int x, int y, int w, int h, const wchar_t* text,
                       int id, HFONT f) {
    HWND s = CreateWindowExW(0, L"STATIC", text,
                             WS_CHILD | SS_LEFT | SS_NOPREFIX,
                             S(x), S(y), S(w), S(h), parent, (HMENU)(INT_PTR)id, g_inst, nullptr);
    if (f) SendMessageW(s, WM_SETFONT, (WPARAM)f, TRUE);
    return s;
}

static void CreateUi() {
    g_hPage[0][0] = MakeStatic(g_hwnd, 26, 106, 470, 26,
        L"欢迎使用 XP 桌面模拟器安装向导", IDC_T1, g_fTitle);
    wchar_t welcome[1024];
    swprintf_s(welcome,
        L"这个向导会把《Windows XP 桌面模拟器》安装到你的电脑上。\r\n\r\n"
        L"已检测到你的系统是 %ls，会自动安装对应版本。\r\n\r\n"
        L"安装过程只做一件事：把程序文件释放到指定目录。不写注册表、不联网、"
        L"不装服务、不修改系统设置，卸载时删掉目录即可。\r\n\r\n"
        L"总大小约 9 MB，建议预留 12 MB 空间。", ArchName(g_arch));
    g_hPage[0][1] = MakeStatic(g_hwnd, 26, 144, 472, 120, welcome, IDC_B1, g_fBody);
    g_hPage[0][2] = MakeStatic(g_hwnd, 26, 282, 472, 22,
        L"个人学习作品，仅供学习与怀旧交流，禁止商业使用。", IDC_S1, g_fSmall);

    g_hPage[1][0] = MakeStatic(g_hwnd, 26, 102, 470, 26, L"选择安装位置", IDC_T2, g_fTitle);
    g_hPage[1][1] = MakeStatic(g_hwnd, 26, 140, 180, 20, L"将程序安装到：", IDC_S2, g_fBody);
    g_hPage[1][2] = MakeStatic(g_hwnd, 26, 210, 472, 70,
        L"需要约 8 MB 磁盘空间。\r\n"
        L"默认装在当前用户目录，不需要管理员权限；如果改成 C:\\Program Files，"
        L"需要以管理员身份运行本安装程序。", IDC_S3, g_fSmall);

    g_hDir = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
        S(26), S(162), S(372), S(24), g_hwnd, (HMENU)IDC_DIR, g_inst, nullptr);
    SendMessageW(g_hDir, WM_SETFONT, (WPARAM)g_fEdit, TRUE);
    SetWindowTextW(g_hDir, g_dir.c_str());
    g_hBrowse = CreateWindowExW(0, L"BUTTON", L"浏览...",
        WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
        S(406), S(161), S(94), S(26), g_hwnd, (HMENU)IDC_BROWSE, g_inst, nullptr);
    SendMessageW(g_hBrowse, WM_SETFONT, (WPARAM)g_fBody, TRUE);
    g_hWarn = MakeStatic(g_hwnd, 26, 268, 472, 22, L"", IDC_WARN, g_fSmall);

    g_hPage[2][0] = MakeStatic(g_hwnd, 26, 102, 470, 26, L"选择附加任务", IDC_T3, g_fTitle);
    g_hChkDesk = CreateWindowExW(0, L"BUTTON", L"在桌面创建快捷方式",
        WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
        S(30), S(146), S(300), S(24), g_hwnd, (HMENU)IDC_CHK_DESK, g_inst, nullptr);
    SendMessageW(g_hChkDesk, WM_SETFONT, (WPARAM)g_fBody, TRUE);
    SendMessageW(g_hChkDesk, BM_SETCHECK, BST_CHECKED, 0);
    g_hChkStart = CreateWindowExW(0, L"BUTTON", L"在开始菜单创建快捷方式",
        WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
        S(30), S(178), S(320), S(24), g_hwnd, (HMENU)IDC_CHK_START, g_inst, nullptr);
    SendMessageW(g_hChkStart, WM_SETFONT, (WPARAM)g_fBody, TRUE);
    SendMessageW(g_hChkStart, BM_SETCHECK, BST_CHECKED, 0);
    g_hPage[2][1] = MakeStatic(g_hwnd, 26, 220, 472, 56,
        L"安装完成后可以从桌面或开始菜单启动模拟器。\r\n"
        L"如果不需要这些快捷方式，把上面的勾去掉就行。", IDC_S4, g_fSmall);

    g_hPage[3][0] = MakeStatic(g_hwnd, 26, 102, 470, 26, L"正在安装", IDC_T4, g_fTitle);
    g_hPage[3][1] = MakeStatic(g_hwnd, 26, 148, 472, 20, L"正在准备...", IDC_STATUS, g_fSmall);
    g_hProg = CreateWindowExW(0, PROGRESS_CLASSW, nullptr, WS_CHILD,
        S(26), S(174), S(472), S(16), g_hwnd, (HMENU)IDC_PROGRESS, g_inst, nullptr);
    SendMessageW(g_hProg, PBM_SETRANGE32, 0, 100);
    SendMessageW(g_hProg, PBM_SETPOS, 0, 0);
    g_hPage[3][2] = MakeStatic(g_hwnd, 26, 208, 472, 40,
        L"安装程序正在把程序文件释放到磁盘，请稍候……", IDC_S5, g_fSmall);

    g_hPage[4][0] = MakeStatic(g_hwnd, 26, 102, 470, 26, L"安装完成", IDC_T5, g_fTitle);
    g_hPage[4][1] = MakeStatic(g_hwnd, 26, 142, 472, 84, L"", IDC_B5, g_fBody);
    g_hChkRun = CreateWindowExW(0, L"BUTTON", L"立即运行 XP 桌面模拟器",
        WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
        S(30), S(238), S(320), S(24), g_hwnd, (HMENU)IDC_CHK_RUN, g_inst, nullptr);
    SendMessageW(g_hChkRun, WM_SETFONT, (WPARAM)g_fBody, TRUE);
    SendMessageW(g_hChkRun, BM_SETCHECK, BST_CHECKED, 0);
    g_hPage[4][2] = MakeStatic(g_hwnd, 26, 274, 472, 22,
        L"启动后按 Esc 可随时退出，退出键会显示在桌面上。", IDC_S6, g_fSmall);

    g_hBack = CreateWindowExW(0, L"BUTTON", L"< 上一步",
        WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
        S(224), S(330), S(84), S(28), g_hwnd, (HMENU)IDC_BACK, g_inst, nullptr);
    g_hNext = CreateWindowExW(0, L"BUTTON", L"下一步 >",
        WS_CHILD | WS_TABSTOP | BS_DEFPUSHBUTTON,
        S(316), S(330), S(96), S(28), g_hwnd, (HMENU)IDC_NEXT, g_inst, nullptr);
    g_hCancel = CreateWindowExW(0, L"BUTTON", L"取消",
        WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
        S(420), S(330), S(80), S(28), g_hwnd, (HMENU)IDC_CANCEL, g_inst, nullptr);
    for (HWND b : { g_hBack, g_hNext, g_hCancel })
        SendMessageW(b, WM_SETFONT, (WPARAM)g_fBody, TRUE);
}

static void LayoutPage() {
    // 先全部隐藏
    for (int p = 0; p < 5; ++p)
        for (int i = 0; i < 4; ++i)
            if (g_hPage[p][i]) ShowWindow(g_hPage[p][i], SW_HIDE);
    if (g_hDir)     ShowWindow(g_hDir, SW_HIDE);
    if (g_hBrowse)  ShowWindow(g_hBrowse, SW_HIDE);
    if (g_hWarn)    ShowWindow(g_hWarn, SW_HIDE);
    if (g_hChkDesk) ShowWindow(g_hChkDesk, SW_HIDE);
    if (g_hChkStart)ShowWindow(g_hChkStart, SW_HIDE);
    if (g_hProg)    ShowWindow(g_hProg, SW_HIDE);
    if (g_hChkRun)  ShowWindow(g_hChkRun, SW_HIDE);

    for (int i = 0; i < 4; ++i)
        if (g_hPage[g_page][i]) ShowWindow(g_hPage[g_page][i], SW_SHOW);

    if (g_page == 1) {
        ShowWindow(g_hDir, SW_SHOW);
        ShowWindow(g_hBrowse, SW_SHOW);
        if (FileExists(g_dir + L"\\XPDesktop.exe")) {
            SetWindowTextW(g_hWarn, L"注意：该目录下已经有旧版本，安装会覆盖同名文件。");
            ShowWindow(g_hWarn, SW_SHOW);
        }
    }
    if (g_page == 2) { ShowWindow(g_hChkDesk, SW_SHOW); ShowWindow(g_hChkStart, SW_SHOW); }
    if (g_page == 3) { ShowWindow(g_hProg, SW_SHOW); }
    if (g_page == 4) { ShowWindow(g_hChkRun, SW_SHOW); }

    // 按钮
    ShowWindow(g_hBack, (g_page > 0 && g_page < 3) ? SW_SHOW : SW_HIDE);
    if (g_page < 3) {
        ShowWindow(g_hNext, SW_SHOW);
        ShowWindow(g_hCancel, SW_SHOW);
        SetWindowTextW(g_hNext, g_page == 2 ? L"安装" : L"下一步 >");
        EnableWindow(g_hNext, TRUE);
        EnableWindow(g_hCancel, TRUE);
    } else if (g_page == 3) {
        ShowWindow(g_hNext, SW_HIDE);
        ShowWindow(g_hCancel, SW_HIDE);
        ShowWindow(g_hBack, SW_HIDE);
    } else {
        ShowWindow(g_hNext, SW_SHOW);
        ShowWindow(g_hCancel, SW_HIDE);
        SetWindowTextW(g_hNext, L"完成");
        EnableWindow(g_hNext, TRUE);
    }
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

static void StartInstall() {
    g_installing = true;
    SendMessageW(g_hProg, PBM_SETPOS, 0, 0);
    EnableWindow(g_hBack, FALSE);
    EnableWindow(g_hNext, FALSE);
    EnableWindow(g_hCancel, FALSE);
    UpdateWindow(g_hwnd);

    wchar_t cur[MAX_PATH] = { 0 };
    GetWindowTextW(g_hDir, cur, MAX_PATH);
    g_dir = cur;
    while (!g_dir.empty() && g_dir.back() == L' ') g_dir.pop_back();
    while (g_dir.size() > 3 && g_dir.back() == L'\\') g_dir.pop_back();

    bool ok = !g_dir.empty() && DoInstall();
    g_installing = false;

    if (!ok) {
        g_failed = true;
        MessageBoxW(g_hwnd, g_err.c_str(), L"安装未完成", MB_ICONERROR | MB_OK);
        g_page = 4;
        std::wstring t = L"安装没有完成。\r\n\r\n可以先关掉安装程序，检查磁盘空间或换个安装目录后重试。";
        SetWindowTextW(g_hPage[4][1], t.c_str());
        ShowWindow(g_hChkRun, SW_HIDE);
        g_done = true;
    } else {
        g_page = 4;
        std::wstring t = L"XP 桌面模拟器已安装到：\r\n" + g_dir +
                         L"\r\n\r\n已安装 " + ArchName(g_arch) +
                         L" 版本。双击目录中的 XPDesktop.exe 即可启动。";
        SetWindowTextW(g_hPage[4][1], t.c_str());
        g_done = true;
    }
    LayoutPage();
    SetFocus(g_hNext);
}

static void DoCancel() {
    if (g_installing) return;
    if (IDYES != MessageBoxW(g_hwnd, L"确定要退出安装吗？", L"XP 桌面模拟器 安装程序",
                             MB_ICONQUESTION | MB_YESNO)) return;
    DestroyWindow(g_hwnd);
}

static void OnNext() {
    if (g_page == 0) { g_page = 1; LayoutPage(); SetFocus(g_hDir); return; }
    if (g_page == 1) {
        wchar_t cur[MAX_PATH] = { 0 };
        GetWindowTextW(g_hDir, cur, MAX_PATH);
        std::wstring d = cur;
        while (!d.empty() && d.back() == L' ') d.pop_back();
        if (d.empty()) {
            MessageBoxW(g_hwnd, L"请先指定安装目录。", L"提示", MB_ICONINFORMATION | MB_OK);
            return;
        }
        g_dir = d;
        g_page = 2; LayoutPage(); SetFocus(g_hNext); return;
    }
    if (g_page == 2) { g_page = 3; LayoutPage(); StartInstall(); return; }
    if (g_page == 4) {
        if (!g_failed && SendMessageW(g_hChkRun, BM_GETCHECK, 0, 0) == BST_CHECKED) {
            std::wstring exe = g_dir + L"\\XPDesktop.exe";
            ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, g_dir.c_str(), SW_SHOWNORMAL);
        }
        DestroyWindow(g_hwnd);
        return;
    }
}

static void OnBrowse() {
    BROWSEINFOW bi{};
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = L"选择安装目录";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST idl = SHBrowseForFolderW(&bi);
    if (!idl) return;
    wchar_t path[MAX_PATH] = { 0 };
    if (SHGetPathFromIDListW(idl, path)) {
        SetWindowTextW(g_hDir, path);
        LayoutPage();
    }
    CoTaskMemFree(idl);
}

// ---------------- 绘制 ----------------
static void PaintBanner(HWND hwnd) {
    RECT rc; GetClientRect(hwnd, &rc);
    HDC dc = GetDC(hwnd);
    int bh = S(84);

    HBRUSH wb = CreateSolidBrush(RGB(255, 255, 255));
    RECT below{ 0, bh, rc.right, rc.bottom };
    FillRect(dc, &below, wb);
    DeleteObject(wb);

    for (int y = 0; y < bh; ++y) {
        float t = (float)y / (float)(bh > 1 ? bh - 1 : 1);
        int r = (int)(44 + (14 - 44) * t);
        int g = (int)(104 + (66 - 104) * t);
        int b = (int)(208 + (150 - 208) * t);
        RECT line{ 0, y, rc.right, y + 1 };
        HBRUSH br = CreateSolidBrush(RGB(r, g, b));
        FillRect(dc, &line, br);
        DeleteObject(br);
    }

    HICON ic = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(IDI_BANNER), IMAGE_ICON,
                                 S(48), S(48), LR_DEFAULTCOLOR);
    if (ic) {
        DrawIconEx(dc, S(24), S(18), ic, S(48), S(48), 0, nullptr, DI_NORMAL);
        DestroyIcon(ic);
    }

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    HFONT old = (HFONT)SelectObject(dc, g_fBannerBig);
    RECT tr{ S(86), S(16), rc.right - S(16), S(48) };
    DrawTextW(dc, APP_NAME, -1, &tr, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, g_fBannerSub);
    RECT tr2{ S(88), S(48), rc.right - S(16), S(70) };
    DrawTextW(dc, L"安装向导", -1, &tr2, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, old);

    HPEN pen = CreatePen(PS_SOLID, 1, RGB(200, 200, 200));
    HPEN op = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, 0, S(316), nullptr);
    LineTo(dc, rc.right, S(316));
    SelectObject(dc, op);
    DeleteObject(pen);

    ReleaseDC(hwnd, dc);
}

// ---------------- 窗口过程 ----------------
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        CreateUi();
        LayoutPage();
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        PaintBanner(hwnd);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        HWND c = (HWND)lp;
        if (c == g_hWarn) SetTextColor(dc, RGB(176, 38, 22));
        else SetTextColor(dc, RGB(34, 34, 34));
        return (LRESULT)g_brWhite;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetBkColor(dc, RGB(255, 255, 255));
        SetTextColor(dc, RGB(20, 20, 20));
        return (LRESULT)g_brWhite;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDC_NEXT) { OnNext(); return 0; }
        if (id == IDC_BACK) {
            if (g_page > 0 && g_page < 3) { --g_page; LayoutPage(); }
            return 0;
        }
        if (id == IDC_CANCEL) { DoCancel(); return 0; }
        if (id == IDC_BROWSE) { OnBrowse(); return 0; }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_RETURN) { OnNext(); return 0; }
        if (wp == VK_ESCAPE) { DoCancel(); return 0; }
        return 0;
    case WM_CLOSE:
        DoCancel();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------- 入口 ----------------
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    g_inst = hInst;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    // ---------------- 静默安装 ----------------
    // setup.exe /S            装到默认目录，不建快捷方式
    // setup.exe /S /D=D:\XP   装到指定目录（/D= 后面的内容按原样当作路径）
    {
        const wchar_t* cmd = GetCommandLineW();
        if (wcsstr(cmd, L"/S") || wcsstr(cmd, L"/silent")) {
            g_arch = DetectArch();
            if (!LoadManifest()) { CoUninitialize(); return 3; }
            MakeDefaultDir();
            const wchar_t* d = wcsstr(cmd, L"/D=");
            if (d) {
                std::wstring s = d + 3;
                while (!s.empty() && s.front() == L'"') s.erase(0, 1);
                while (!s.empty() && s.back() == L'"') s.pop_back();
                if (!s.empty()) g_dir = s;
            }
            bool ok = DoInstall();
            CoUninitialize();
            return ok ? 0 : 2;
        }
    }

    // DPI
    typedef BOOL (WINAPI* SetCtxFn)(void*);
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        auto fn = (SetCtxFn)GetProcAddress(u32, "SetProcessDpiAwarenessContext");
        if (fn) fn((void*)-4);          // PER_MONITOR_AWARE_V2
        else SetProcessDPIAware();
    }

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    HDC sdc = GetDC(nullptr);
    g_dpi = GetDeviceCaps(sdc, LOGPIXELSX);
    ReleaseDC(nullptr, sdc);
    if (g_dpi < 96) g_dpi = 96;

    g_fTitle     = CreateFontW(-MulDiv(13, g_dpi, 72), 0, 0, 0, FW_BOLD, 0, 0, 0,
                               DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    g_fBody      = CreateFontW(-MulDiv(9,  g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                               DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    g_fSmall     = CreateFontW(-MulDiv(9,  g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                               DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    g_fEdit      = CreateFontW(-MulDiv(9,  g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                               DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    g_fBannerBig = CreateFontW(-MulDiv(17, g_dpi, 72), 0, 0, 0, FW_BOLD, 0, 0, 0,
                               DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    g_fBannerSub = CreateFontW(-MulDiv(9,  g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                               DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
    g_brWhite = CreateSolidBrush(RGB(255, 255, 255));

    if (!LoadManifest()) {
        MessageBoxW(nullptr, L"安装包数据缺失或损坏，无法继续。", L"XP 桌面模拟器 安装程序", MB_ICONERROR);
        return 1;
    }
    g_arch = DetectArch();
    MakeDefaultDir();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = wc.hIcon;
    wc.hbrBackground = g_brWhite;
    wc.lpszClassName = L"XPSetupWnd";
    if (!RegisterClassExW(&wc)) return 1;

    RECT rc{ 0, 0, S(524), S(376) };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"XP 桌面模拟器 —— 安装向导",
                                style, CW_USEDEFAULT, CW_USEDEFAULT, w, h,
                                nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 1;
    (void)APP_VER;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && m.hwnd == hwnd) {
            // 交给窗口过程处理
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }

    CoUninitialize();
    return 0;
}

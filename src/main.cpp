// ============================================================
//  Windows XP 桌面 (C++ / Win32 / GDI+)
//  纯手绘 Luna 主题：桌面、任务栏、开始菜单、可拖动窗口、记事本、我的电脑、扫雷
//  编译：见 build.bat
// ============================================================
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#define _WIN32_WINNT 0x0601

#include <windows.h>
#include <windowsx.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <imm.h>
#include <vector>
#include <string>
#include <functional>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <cwctype>
#include <mmsystem.h>
#include <utility>
#include <memory>
#include <map>
#include <set>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "winmm.lib")

using namespace Gdiplus;

// ---------------- 基础全局 ----------------
static HINSTANCE      g_hInst = nullptr;
static HWND           g_hwnd = nullptr;
static HDC            g_memDC = nullptr;
static HBITMAP        g_memBmp = nullptr;
static HBITMAP        g_oldBmp = nullptr;
static int            g_W = 1600, g_H = 900;
static float          S = 1.0f;                    // UI 缩放
static ULONG_PTR      g_gdipToken = 0;
static Image*         g_wall = nullptr;
static Bitmap*        g_wallCache = nullptr;      // 预缩放到屏幕尺寸的壁纸，避免每帧重采样
static int            g_wallCacheW = 0, g_wallCacheH = 0;
static wchar_t        g_exeDir[MAX_PATH] = {};
static std::wstring   g_exePath;

// 字体
static Font* fUI = nullptr;      // 9pt 常规
static Font* fUIB = nullptr;     // 9pt 粗体
static Font* fSmall = nullptr;   // 8pt
static Font* fTitle = nullptr;   // 标题栏
static Font* fStart = nullptr;   // start 按钮
static Font* fBig = nullptr;     // 大标题
static Font* fMono = nullptr;    // 记事本等宽
static Font* fBootLogo = nullptr;// 启动画面 “Windows”
static Font* fBootXP = nullptr;  // 启动画面 “xp”
static Font* fBootSub = nullptr; // 启动画面 “Professional”
static Font* fBootMicro = nullptr;// 启动画面 “Microsoft®”
static Font* fIEHero = nullptr;   // IE7 欢迎页 “we heard you”
static Font* fIEIntro = nullptr;  // IE7 欢迎页小标题
static Font* fIEPill = nullptr;   // IE7 欢迎页按钮
static Font* fTip = nullptr;      // 退出提示条

// 鼠标 / 时钟
static int    g_mx = -1, g_my = -1;
static bool   g_lbutton = false;
static bool   g_caretOn = true;
static DWORD  g_lastCaret = 0;
static int    g_imeX = -1, g_imeY = -1;   // 最近一次文字光标的像素位置：给输入法组合窗/候选窗定位
static inline void ImeCaretAt(int x, int y) { g_imeX = x; g_imeY = y; }
static SYSTEMTIME g_st{};
static std::wstring g_clockStr = L"10:00";
static std::wstring g_dateStr = L"";
static std::wstring g_longDateStr = L"";

// ---------------- 颜色 / 尺寸工具 ----------------
static inline int P(float v) { return (int)lroundf(v * S); }
static inline float PF(float v) { return v * S; }
static inline int ClampI(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static inline float ClampF(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline Color C(BYTE r, BYTE g, BYTE b, BYTE a = 255) { return Color(a, r, g, b); }
static inline RectF R(float x, float y, float w, float h) { return RectF(x, y, w, h); }
static inline bool InRect(int x, int y, const RECT& r) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
static inline bool InRectF(int x, int y, const RectF& r) {
    return x >= r.X && x < r.X + r.Width && y >= r.Y && y < r.Y + r.Height;
}
static inline RECT MkRect(int x, int y, int w, int h) { RECT r{ x, y, x + w, y + h }; return r; }

// Luna 主题调色板
static const Color COL_TB_TOP     = C(74, 137, 246);
static const Color COL_TB_MID     = C(38, 96, 220);
static const Color COL_TB_BOT     = C(22, 62, 160);
static const Color COL_TITLE_A    = C(8, 82, 226);
static const Color COL_TITLE_B    = C(60, 140, 245);
static const Color COL_TITLE_C    = C(40, 115, 236);
static const Color COL_TITLE_D    = C(8, 68, 190);
static const Color COL_BORDER     = C(8, 47, 160);
static const Color COL_CLIENT     = C(255, 255, 255);
static const Color COL_DESK_BEIGE = C(236, 233, 216);
static const Color COL_TEXT       = C(0, 0, 0);
static const Color COL_LINK       = C(0, 51, 204);
static const Color COL_GREEN_A    = C(96, 190, 72);
static const Color COL_GREEN_B    = C(48, 128, 36);

// ---------------- 绘图基础 ----------------
struct Stop { float p; Color c; };

// 音效（XP 风格，wav 放在 assets\sounds）
static void Snd(const wchar_t* name) {
    static std::wstring dir;
    if (dir.empty()) dir = g_exePath + L"\\assets\\sounds\\";
    std::wstring p = dir + name;
    PlaySoundW(p.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

// 调试日志（设 XPDBG=1 时写 xpdbg.txt）
static void Dbg(const std::string& s) {
    static int on = -1;
    if (on < 0) on = (GetEnvironmentVariableW(L"XPDBG", nullptr, 0) > 0) ? 1 : 0;
    if (!on) return;
    std::wstring p = g_exePath + L"\\xpdbg.txt";
    HANDLE f = CreateFileW(p.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    WriteFile(f, s.data(), (DWORD)s.size(), &wr, nullptr);
    WriteFile(f, "\r\n", 2, &wr, nullptr);
    CloseHandle(f);
}

static void FillRect(Graphics& g, const RectF& r, const Color& c) {    if (r.Width <= 0 || r.Height <= 0) return;
    SolidBrush b(c); g.FillRectangle(&b, r);
}
static void FillRound(Graphics& g, const RectF& r, float rad, const Color& c) {
    if (r.Width <= 0 || r.Height <= 0) return;
    GraphicsPath p; float d = rad * 2;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
    SolidBrush b(c); g.FillPath(&b, &p);
}
static void StrokeRound(Graphics& g, const RectF& r, float rad, const Color& c, float w) {
    GraphicsPath p; float d = rad * 2;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
    Pen pen(c, w); g.DrawPath(&pen, &p);
}
static void GradV(Graphics& g, const RectF& r, const std::vector<Stop>& sts) {
    if (r.Width <= 0 || r.Height <= 0) return;
    for (size_t i = 0; i + 1 < sts.size(); ++i) {
        float y0 = r.Y + r.Height * sts[i].p;
        float y1 = r.Y + r.Height * sts[i + 1].p;
        if (y1 <= y0) y1 = y0 + 1;
        RectF seg(r.X, y0, r.Width, y1 - y0);
        LinearGradientBrush b(seg, sts[i].c, sts[i + 1].c, LinearGradientModeVertical);
        g.FillRectangle(&b, seg);
    }
}
static void GradH(Graphics& g, const RectF& r, const std::vector<Stop>& sts) {
    if (r.Width <= 0 || r.Height <= 0) return;
    for (size_t i = 0; i + 1 < sts.size(); ++i) {
        float x0 = r.X + r.Width * sts[i].p;
        float x1 = r.X + r.Width * sts[i + 1].p;
        if (x1 <= x0) x1 = x0 + 1;
        RectF seg(x0, r.Y, x1 - x0, r.Height);
        LinearGradientBrush b(seg, sts[i].c, sts[i + 1].c, LinearGradientModeHorizontal);
        g.FillRectangle(&b, seg);
    }
}
static void Txt(Graphics& g, const std::wstring& s, Font* f, const Color& c, const RectF& r,
                int ha = 0, int va = 0, bool ellipsis = false, bool wrap = false) {
    if (s.empty() || r.Width <= 0) return;
    SolidBrush br(c);
    StringFormat sf;
    sf.SetAlignment((StringAlignment)ha);
    sf.SetLineAlignment((StringAlignment)va);
    if (!wrap) sf.SetFormatFlags(StringFormatFlagsNoWrap);
    if (ellipsis) sf.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(s.c_str(), (INT)s.size(), f, r, &sf, &br);
}
static void TxtShadow(Graphics& g, const std::wstring& s, Font* f, const Color& c,
                      const RectF& r, int ha = 0, int va = 0, bool wrap = false) {
    Txt(g, s, f, C(0, 0, 0, 130), RectF(r.X + PF(1), r.Y + PF(1), r.Width, r.Height), ha, va, false, wrap);
    Txt(g, s, f, c, r, ha, va, false, wrap);
}
static void ShadowRect(Graphics& g, const RECT& rc, int off) {
    // 窗口淡淡的投影
    SolidBrush b(C(0, 0, 0, 55));
    g.FillRectangle(&b, RectF((REAL)(rc.right + 1), (REAL)(rc.top + off), (REAL)PF(5), (REAL)(rc.bottom - rc.top - off)));
    g.FillRectangle(&b, RectF((REAL)(rc.left + off), (REAL)(rc.bottom + 1), (REAL)(rc.right - rc.left - off), (REAL)PF(5)));
}
static std::wstring NowTimeStr() {
    wchar_t buf[64];
    int h = g_st.wHour; int m = g_st.wMinute;
    swprintf_s(buf, L"%d:%02d", h, m);
    return buf;
}
static std::wstring DateStr() {
    wchar_t buf[80];
    swprintf_s(buf, L"%d年%d月%d日", (int)g_st.wYear, (int)g_st.wMonth, (int)g_st.wDay);
    return buf;
}

// ---------------- 菜单模型 ----------------
struct MItem {
    std::wstring label;
    int icon = 0;
    bool sep = false;
    bool disabled = false;
    bool checked = false;
    bool bold = false;
    bool arrow = false;
    std::vector<MItem> sub;
    std::function<void()> act;
};
// 给菜单项自动加上 Windows XP 风格的快捷键字母，例如 “打开(O)...” “复制(C)”
static std::wstring AccelText(const wchar_t* s) {
    std::wstring t(s ? s : L"");
    if (t.empty()) return t;
    struct A { const wchar_t* n; wchar_t k; };
    static const A T[] = {
        { L"新建", L'N' }, { L"打开...", L'O' }, { L"保存", L'S' }, { L"另存为...", L'A' },
        { L"页面设置...", L'U' }, { L"打印...", L'P' }, { L"退出", L'X' },
        { L"撤销", L'U' }, { L"剪切", L'T' }, { L"复制", L'C' }, { L"粘贴", L'P' },
        { L"删除", L'L' }, { L"全选", L'A' }, { L"时间/日期", L'D' },
        { L"自动换行", L'W' }, { L"字体...", L'F' }, { L"状态栏", L'S' },
        { L"帮助主题", L'H' }, { L"关于记事本", L'A' }, { L"关于", L'A' },
        { L"创建快捷方式", L'S' }, { L"重命名", L'M' }, { L"属性", L'R' }, { L"关闭", L'C' },
        { L"全部选定", L'A' }, { L"反向选择", L'I' }, { L"工具栏", L'T' },
        { L"大图标", L'G' }, { L"小图标", L'M' }, { L"列表", L'L' }, { L"详细信息", L'D' },
        { L"刷新", L'E' }, { L"排列图标", L'I' }, { L"对齐图标", L'G' },
        { L"开始", L'S' }, { L"搜索", L'F' }, { L"同步", L'N' }, { L"浏览器", L'W' },
        { L"打开", L'O' }, { L"编辑", L'E' }, { L"游戏", L'G' }, { L"帮助", L'H' },
        { L"初级", L'B' }, { L"中级", L'I' }, { L"高级", L'X' }, { L"自定义...", L'C' },
        { L"标记", L'M' }, { L"颜色", L'C' }, { L"声音", L'S' }, { L"最佳时间", L'B' },
        { L"扫雷英雄榜...", L'L' }, { L"关于扫雷", L'A' },
        { L"标准按钮", L'B' }, { L"地址栏", L'D' }, { L"链接", L'L' },
        { L"文件夹选项...", L'O' }, { L"映射网络驱动器...", L'N' }, { L"断开网络驱动器...", L'D' },
        { L"共享和安全...", L'S' }, { L"网上邻居", L'N' }, { L"整理收藏夹...", L'I' },
        { L"添加到收藏夹...", L'D' },
        { L"还原", L'R' }, { L"移动", L'M' }, { L"大小", L'S' },
        { L"最小化", L'N' }, { L"最大化", L'X' },
        { L"名称", L'N' }, { L"大小", L'S' }, { L"类型", L'T' }, { L"修改时间", L'M' },
        { L"自动排列", L'A' }, { L"对齐到网格", L'G' }, { L"显示桌面图标", L'D' },
        { L"粘贴快捷方式", L'S' }, { L"文本文档", L'T' }, { L"文件夹", L'F' }, { L"快捷方式", L'S' },
    };
    wchar_t key = 0;
    for (const A& a : T) {
        if (t == a.n) { key = a.k; break; }
    }
    if (key == 0) return t;
    std::wstring dots;
    if (t.size() >= 3 && t.compare(t.size() - 3, 3, L"...") == 0) {
        dots = L"...";
        t = t.substr(0, t.size() - 3);
    }
    return t + L"(" + std::wstring(1, key) + L")" + dots;
}
static MItem MI(const wchar_t* s) { MItem m; m.label = AccelText(s); return m; }
// 指定加速键的版本：同一个词在不同菜单里字母不一样（记事本「新建(N)」/ 桌面「新建(W)」）
static MItem MIk(const wchar_t* s, wchar_t k) {
    MItem m; m.label = std::wstring(s ? s : L"") + L"(" + std::wstring(1, k) + L")"; return m;
}
static MItem MISep() { MItem m; m.sep = true; return m; }

// ---------------- 窗口模型 ----------------
enum AppKind {
    APP_NOTEPAD = 0,
    APP_EXPLORER,
    APP_MINES,
    APP_ABOUT,
    APP_RUN,
    APP_SHUTDOWN,
    APP_CONSOLE,
    APP_POWERSHELL,
    APP_QQ,
    APP_QQCHAT,
    APP_QQLOGIN,
    APP_IE,
    APP_STORE,
    APP_DIALUP,     // 宽带连接（PPPoE 拨号）
    APP_PRODUCT     // 应用商店里装出来的程序（QQ飞车、千千静听…）
};

struct XpWindow {
    int id = 0;
    AppKind app = APP_NOTEPAD;
    std::wstring title;
    std::wstring path;        // 资源管理器当前位置
    int icon = 0;
    RECT rc{};
    RECT rcNormal{};
    int state = 0;            // 0 普通 1 最小化 2 最大化
    int z = 0;
    int menuHover = -1;
    // 记事本选区 / 撤销
    int selStart = -1;
    int selEnd = -1;
    std::wstring undoText;
    int undoCaret = 0;
    // 记事本 / 运行
    std::wstring text;
    int caret = 0;
    int scroll = 0;
    bool wrap = true;
    // 扫雷
    bool isMine[16][30]{};
    int num[16][30]{};
    int cst[16][30]{};        // 0 未翻开 1 已翻开 2 旗 3 问号
    int cols = 9, rows = 9, nMines = 10, flags = 0;
    bool started = false, dead = false, won = false;
    int t0 = 0, elapsed = 0;
    int msHover = -1;
    bool faceDown = false;
    // 控制台（命令提示符 / Windows PowerShell）
    std::vector<std::wstring> conLines;
    std::wstring conInput;
    std::vector<std::wstring> conHist;
    int conHistPos = 0;
    // QQ
    std::wstring qqName;
    int qqAva = 0;
    std::vector<std::wstring> chatLines;
    std::wstring chatInput;
    int chatSel = 0;          // 输入框光标位置
    // QQ 登录窗
    std::wstring qqNum = L"80000805";
    std::wstring qqPass;
    int qqField = 0;          // 0 号码 1 密码
    int qqTab = 0;            // 0 QQ号码 1 手机号码 2 电子邮箱
    int qqNumCaret = 8;
    int qqPassCaret = 0;
    std::wstring qqErr;
    // 运行对话框
    std::wstring input;
    int inputCaret = 0;
    // 对话框
    int btnHover = -1;
    // 应用商店
    int storeSel = 0;         // 选中的卡片
    int storeCat = 0;         // 分类 0 全部 1 游戏 2 音乐影视 3 工具
    int storeProg = -1;       // -1 未下载，0..100 进度
    int storeApp = 0;         // 正在下载的应用索引
    std::wstring storeMsg;
    // 宽带连接
    std::wstring bbUser = L"ADSL80000805";
    std::wstring bbPass = L"123456";
    int bbField = 0;                  // 0 用户名 1 密码，-1 都不聚焦
    int bbUserCaret = 12;
    int bbPassCaret = 6;
    int bbState = 0;                  // 0 待连接 1 正在拨号 2 已连接
    int bbTick = 0;
    std::wstring bbErr;
    // Internet Explorer
    std::wstring ieUrl = L"http://www.hao123.com";
    std::wstring ieStatus = L"就绪";
    bool ieUrlFocus = false;
    int  ieCaret = 22;
    std::wstring iePage = L"home";   // home / opened
    int ieSite = -1;                 // 站内页面索引，-1 = 起始页
    int ieKind = 0;                   // 0 起始页 1 列表 2 百度结果 3 邮件 4 文章 5 打不开
    std::wstring ieQuery;
    std::wstring ieArticle;
    std::wstring ieHost;      // 随便输的网址：只显示一个像样的老网页
    std::wstring ieBody;               // IE7 欢迎页里点开的小专题正文
    int ieTabSel = 0;                  // 0 当前页 1 好123 标签
    std::wstring ieUser = L"doubao2004";
    std::wstring iePass;
    int ieField = 0;                  // 0 地址栏 1 邮箱账号 2 邮箱密码
    int ieUserCaret = 11;
    int iePassCaret = 0;
    bool ieInbox = false;
    bool ieFlash = false;              // 是否显示 Flash 插件提示
    std::vector<int> ieVisited;        // 点过的链接（site*10+i）
    // QQ 聊天：好友的回复排着队到（可以连着发两三条）
    std::wstring qqPending;
    int qqReplyAt = 0;
    std::vector<std::wstring> qqOut;     // 待送达的内容
    std::vector<int> qqOutAt;            // 各自的送达时刻
    std::wstring qqLastReply;            // 上一句回过的内容，避免复读
    std::wstring qqLastKw;               // 上一轮命中的关键词
    // 应用商店装出来的程序
    int prod = -1;                    // STORE_APPS 索引
    int ps0 = 0, ps1 = 0, ps2 = 0;    // 通用状态（分数/生命/关卡/进度）
    int psx = 0, psy = 0;             // 角色/光标位置
    DWORD ptick = 0;                  // 上次心跳
    std::vector<int> pmap;            // 网格/列表状态
    std::wstring pmsg;                // 状态文字
    // —— QQ 飞车 ——
    float rcSpd = 0;                  // 当前速度 km/h
    float rcLat = 0;                  // 车辆横向位置 -1..1
    float rcNitro = 0;                // 氮气集气 0..100
    int rcDist = 0;                   // 已跑距离（米）
    int rcLap = 1;                    // 第几圈
    int rcCd = 3000;                  // 起步倒计时（毫秒）
    int rcTime = 0;                   // 本局用时（毫秒）
    int rcBoost = 0;                  // 氮气喷射剩余（毫秒）
    int rcRank = 1;                   // 名次
    int rcFinish = 0;                 // 0 未完赛 / 1 完赛
    int rcDrift = 0;                  // 是否正在漂移
    // —— CS 1.6 ——
    int csState = 0;                  // 0 冻结（可买枪） 1 进行 2 回合结束
    int csTimer = 115;                // 回合计时（秒）
    int csFreeze = 3;                 // 冻结秒
    int csCT = 0, csT = 0;            // 比分
    int csKills = 0;                  // 本回合已击杀
    int csNeed = 5;                   // 本回合目标数
    int csAmmo = 30, csMag = 90;      // 弹匣 / 备弹
    int csHp = 100, csArmor = 0;
    int csWeapon = 1;                 // 0 手枪 1 步枪 2 刀
    int csMoney = 800;
    int csEnemyHp = 100;
    std::wstring csFeed;              // 击杀提示
    int csFlash = 0;                  // 枪口火焰剩余（毫秒）
    int csMs = 0;                     // 毫秒累加器
    // 对话框
    // (btnHover 保留在上方)
};

// ---------------- 全局界面状态 ----------------
static std::vector<XpWindow> g_wins;
static int g_nextID = 1;
static int g_active = 0;
static int g_zTop = 0;

struct Hover { int kind = 0; int a = -1; int b = -1; };
static Hover g_hover, g_hoverOld;

static bool   g_startOpen = false;
static HHOOK  g_kbHook = nullptr;     // 低级键盘钩子（只在本程序前台时生效）
static bool   g_winUsed = false;      // 本次按 Win 键是否触发了组合键
static int    g_smHover = -1;        // 开始菜单项 id
static int    g_smSub = -1;          // 所有程序子项 id
static int    g_smSubOpen = 0;       // 是否展开“所有程序”
static RECT   g_smRect{};

static bool   g_menuOpen = false;    // 弹出菜单
static std::vector<int> g_deskApps;  // 从应用商店装到桌面的应用索引
static std::vector<std::wstring> g_deskPaths; // 对应的安装包路径
static std::vector<MItem> g_menuItems;
static int    g_menuX = 0, g_menuY = 0, g_menuW = 0;
static int    g_menuHover = -1;
static int    g_menuSub = -1;        // 打开的子菜单索引
static int    g_menuSubHover = -1;   // 子菜单内高亮
static RECT   g_menuAnchor{};
static int    g_menuOwner = 0;       // 打开菜单的窗口
static int    g_menuLevel = 0;       // 1 = 一级子菜单

static int    g_dragWin = 0;
static POINT  g_dragOff{};
// ---------------- 桌面图标：选中 / 框选 / 拖动 ----------------
// 真机上桌面图标是可以框选的，选中之后还能拖到别的位置，这里把状态补上
static std::set<int> g_deskSel;                    // 选中的图标（0..DESK_ICON_COUNT-1，商店装的从 DESK_ICON_COUNT 起）
static std::map<int, POINT> g_deskPos;             // 被拖动过的图标位置（没有就用默认栅格）
static bool   g_deskIconsHidden = false;           // 右键菜单“显示桌面图标”关掉时用
static bool   g_deskMarquee = false;               // 正在拉橡皮筋框选
static POINT  g_marqA{}, g_marqB{};
static bool   g_deskDragArmed = false;             // 按在图标上，还没移动够距离
static bool   g_deskDrag = false;                  // 已经在拖
static POINT  g_deskDragStart{};
static std::map<int, POINT> g_deskDragOrig;        // 拖动开始时各选中图标的原始位置
static bool   g_alignGrid = true;                  // 对齐到网格
static bool   g_autoArrange = true;                // 自动排列
static int    g_resizeEdge = 0;
static RECT   g_resizeStartRc{};
static POINT  g_resizeStartPt{};
static int    g_welcome = 1;         // 1 = 登录/注销界面
static int    g_boot = 1;            // 1 = 开机启动画面（黑底 + 蓝色进度条）
static DWORD  g_bootTick = 0;
static DWORD  g_tipTick = 0;         // “按 Esc 退出”提示的起始时刻，0 = 当前不显示
static bool   g_shutting = false;
static bool   g_online = false;       // 宽带是否已经拨号连上
static DWORD  g_onlineTick = 0;       // 连上的时刻（算“持续时间”）
static DWORD  g_balloonTick = 0;      // 托盘气泡出现的时间（0 = 不显示）
static std::wstring g_balloonTitle;
static std::wstring g_balloonText;
static DWORD  g_shutTick = 0;

// 任务栏布局缓存
static RECT   g_rcStart{};
static RECT   g_rcTray{};
static RECT   g_rcClock{};
static std::vector<std::pair<int, RECT>> g_taskBtns;

// 函数声明
static void InvalidateAll();
static void OpenApp(AppKind kind, const std::wstring& path = L"");
static void ActivateWin(int id);
static void CloseWin(int id);
static XpWindow* FindWin(int id);
static XpWindow* ActiveWin();
static int  TaskbarH();
static RECT TaskbarRect();
static void DrawAll(Graphics& g);
static void DrawWindow(Graphics& g, XpWindow& w, bool active);
static void DrawWindowContent(Graphics& g, XpWindow& w);
static void DrawTaskbar(Graphics& g);
static void DrawStartMenu(Graphics& g);
static void DrawDesktop(Graphics& g);
static void DrawPopupMenu(Graphics& g);
static void DrawWelcome(Graphics& g);
static void DrawBoot(Graphics& g);
static void DrawShutdown(Graphics& g);
static void LayoutTaskbar();
static void StartMines(XpWindow& w);
static void MinesClick(XpWindow& w, int r, int c, bool right);
static void DoMenuCommand(const std::function<void()>& fn);
static void OpenMenu(std::vector<MItem> items, int x, int y, int owner);
static void CloseMenu();
static void ShowAboutDialog();
static void NotepadCopy(XpWindow& w, bool cut);
static void NotepadPaste(XpWindow& w);
static void NotepadSelectAll(XpWindow& w);
static void NotepadUndoPush(XpWindow& w);
static void NotepadDeleteSel(XpWindow& w);
static void NotepadInsert(XpWindow& w, const std::wstring& s);
static void NotepadClampCaret(XpWindow& w);
static void NotepadEnsureVisible(XpWindow& w);
static bool NpHasSel(const XpWindow& w);
static int NpSelLo(const XpWindow& w);
static int NpSelHi(const XpWindow& w);
static void NpClearSel(XpWindow& w);
static std::wstring PasteFromClipboard();
static void CopyToClipboard(const std::wstring& s);
static void DrawConsole(Graphics& g, XpWindow& w);
static std::wstring ConsolePrompt(const XpWindow& w);
static void ConPrint(XpWindow& w, const std::wstring& s);
static void ConsoleExec(XpWindow& w);
static void ConsoleKey(XpWindow& w, WPARAM vk);
static void ConsoleChar(XpWindow& w, wchar_t ch);
static void DrawDial(Graphics& g, XpWindow& w);
static void DrawProduct(Graphics& g, XpWindow& w);
static void ProductKey(XpWindow& w, WPARAM vk);
static void ProductTick(XpWindow& w);
static void ProductClick(XpWindow& w, int area, int idx);
static void OpenProduct(int app);
static void BBButton(XpWindow& w, int i);
static void Balloon(const std::wstring& title, const std::wstring& text);
static std::wstring ConTrim(const std::wstring& s);

// ================= 图标系统（全部矢量手绘） =================
enum {
    IC_NONE = 0, IC_MYCOMP, IC_FOLDER, IC_DOCS, IC_RECYCLE, IC_IE, IC_NOTEPAD,
    IC_MINE, IC_DRIVE, IC_CD, IC_FLOPPY, IC_CONTROL, IC_HELP, IC_SEARCH, IC_RUN,
    IC_LOGOFF, IC_POWER, IC_MEDIA, IC_MAIL, IC_MSG, IC_NET, IC_PRINTER, IC_SHARED,
    IC_ALLPROG, IC_PICTURES, IC_MUSIC, IC_FAV, IC_SHOWDESK, IC_VOLUME, IC_TRAYNET,
    IC_FLAG, IC_TEXT, IC_INFO, IC_CONSOLE, IC_QQ, IC_STORE, IC_EDGE, IC_BB
};

// ---------- 真·XP 图标（PNG 位图，来自 Windows XP 图标资源库） ----------
static std::vector<std::pair<int, Image*>> g_iconImgs;
static const wchar_t* IconFile(int kind) {
    switch (kind) {
    case IC_MYCOMP:   return L"my-computer";
    case IC_FOLDER:   return L"folder";
    case IC_DOCS:     return L"docs";
    case IC_RECYCLE:  return L"recycle";
    case IC_IE:       return L"ie";
    case IC_NOTEPAD:  return L"notepad";
    case IC_MINE:     return L"mine";
    case IC_DRIVE:    return L"drive";
    case IC_CD:       return L"cd";
    case IC_FLOPPY:   return L"floppy";
    case IC_CONTROL:  return L"control";
    case IC_HELP:     return L"help";
    case IC_SEARCH:   return L"search";
    case IC_RUN:      return L"run";
    case IC_LOGOFF:   return L"logoff";
    case IC_POWER:    return L"power";
    case IC_MEDIA:    return L"media";
    case IC_MAIL:     return L"mail";
    case IC_MSG:      return L"msg";
    case IC_NET:      return L"net";
    case IC_PRINTER:  return L"printer";
    case IC_SHARED:   return L"shared";
    case IC_ALLPROG:  return L"allprog";
    case IC_PICTURES: return L"pictures";
    case IC_MUSIC:    return L"music";
    case IC_FAV:      return L"fav";
    case IC_SHOWDESK: return L"showdesk";
    case IC_VOLUME:   return L"volume";
    case IC_TRAYNET:  return L"traynet";
    case IC_FLAG:     return L"flag";
    case IC_TEXT:     return L"text";
    case IC_INFO:     return L"info";
    case IC_CONSOLE:  return L"console";
    case IC_QQ:       return L"qq";
    case IC_STORE:    return L"store";
    case IC_EDGE:     return L"edge";
    case IC_BB:       return L"bb";
    }
    return nullptr;
}
static Image* GetIconImg(int kind) {
    for (auto& p : g_iconImgs) if (p.first == kind) return p.second;
    const wchar_t* n = IconFile(kind);
    if (!n) return nullptr;
    std::wstring path = g_exePath + L"\\assets\\icons\\" + n + L".png";
    Image* img = Image::FromFile(path.c_str());
    if (!img || img->GetLastStatus() != Ok) { delete img; g_iconImgs.push_back(std::make_pair(kind, (Image*)nullptr)); return nullptr; }
    g_iconImgs.push_back(std::make_pair(kind, img));
    return img;
}

static std::vector<std::pair<std::wstring, Image*>> g_miscImgs;
static Image* GetMiscImg(const std::wstring& name) {
    for (auto& p : g_miscImgs) if (p.first == name) return p.second;
    std::wstring path = g_exePath + L"\\assets\\icons\\" + name + L".png";
    Image* img = Image::FromFile(path.c_str());
    if (!img || img->GetLastStatus() != Ok) { delete img; g_miscImgs.push_back(std::make_pair(name, (Image*)nullptr)); return nullptr; }
    g_miscImgs.push_back(std::make_pair(name, img));
    return img;
}
static void DrawPng(Graphics& g, const std::wstring& name, const RectF& r) {
    Image* im = GetMiscImg(name);
    if (!im) return;
    GraphicsState s0 = g.Save();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.DrawImage(im, r);
    g.Restore(s0);
}

static void DrawFlag(Graphics& g, const RectF& r, bool whiteEdge = false) {
    // 优先使用真 XP 旗帜位图；失败才退回矢量近似
    Image* imf = GetIconImg(IC_FLAG);
    if (imf) {
        GraphicsState s0 = g.Save();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        // 原版旗帜是接近正方形的画布，按短边等比居中，别压扁
        float s = (std::min)(r.Width, r.Height);
        RectF d(r.X + (r.Width - s) / 2.0f, r.Y + (r.Height - s) / 2.0f, s, s);
        g.DrawImage(imf, d);
        g.Restore(s0);
        return;
    }    // 四色飘动的 Windows 旗帜
    float w = r.Width, h = r.Height;
    float tileW = w * 0.46f, tileH = h * 0.44f;
    float gap = w * 0.04f;
    struct Quad { float x, y; Color c; };
    Quad q[4] = {
        { 0,            0,            C(230, 60, 45) },
        { tileW + gap,  0,            C(126, 190, 30) },
        { 0,            tileH + gap,   C(20, 140, 230) },
        { tileW + gap,  tileH + gap,   C(250, 185, 10) }
    };
    for (int i = 0; i < 4; ++i) {
        float x = r.X + q[i].x, y = r.Y + q[i].y;
        float skew = h * 0.10f;                       // 旗面波浪
        PointF pts[4] = {
            PointF(x, y),
            PointF(x + tileW, y - skew),
            PointF(x + tileW, y + tileH - skew),
            PointF(x, y + tileH)
        };
        GraphicsPath p; p.AddPolygon(pts, 4);
        SolidBrush b(q[i].c); g.FillPath(&b, &p);
        if (whiteEdge) { Pen pen(C(255, 255, 255, 200), 0.9f); g.DrawPath(&pen, &p); }
    }
}

static void DrawIcon(Graphics& g, int kind, const RectF& r) {
    if (kind == IC_NONE || r.Width <= 0 || r.Height <= 0) return;
    // 优先使用真 XP 图标位图
    Image* im = GetIconImg(kind);
    if (im) {
        float s = (std::min)(r.Width, r.Height);
        RectF dst(r.X + (r.Width - s) / 2.0f, r.Y + (r.Height - s) / 2.0f, s, s);
        GraphicsState st0 = g.Save();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.DrawImage(im, dst);
        g.Restore(st0);
        return;
    }
    GraphicsState st = g.Save();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    float k = (std::min)(r.Width, r.Height) / 32.0f;
    g.TranslateTransform(r.X + (r.Width - 32.0f * k) / 2.0f, r.Y + (r.Height - 32.0f * k) / 2.0f);
    g.ScaleTransform(k, k);

    switch (kind) {
    case IC_FLAG:
        DrawFlag(g, RectF(1, 7, 30, 20));
        break;

    case IC_MYCOMP:
    case IC_SHOWDESK: {
        RectF bez(2.5f, 4, 27, 18);
        GradV(g, bez, { {0,C(238,239,242)},{1,C(198,201,206)} });
        StrokeRound(g, bez, 2, C(105,110,120), 1);
        RectF scr(4.5f, 6, 23, 13.5f);
        GradV(g, scr, { {0,C(45,105,180)},{0.6f,C(20,60,120)},{1,C(8,32,66)} });
        SolidBrush shine(C(255, 255, 255, 45));
        g.FillRectangle(&shine, RectF(5.5f, 7, 9, 10));
        RectF stand(12.5f, 21.5f, 7, 3.2f);
        FillRect(g, stand, C(175, 179, 186));
        RectF base(8, 24.5f, 16, 3.4f);
        FillRound(g, base, 1.6f, C(205, 208, 213));
        StrokeRound(g, base, 1.6f, C(140, 144, 150), 0.8f);
        if (kind == IC_SHOWDESK) {
            RectF d(14, 9, 10, 7);
            SolidBrush b(C(255, 255, 255, 200)); g.FillRectangle(&b, d);
        }
        break;
    }
    case IC_FOLDER:
    case IC_DOCS:
    case IC_PICTURES:
    case IC_MUSIC:
    case IC_FAV:
    case IC_SHARED:
    case IC_ALLPROG: {
        bool green = (kind == IC_ALLPROG);
        Color c1 = green ? C(150, 208, 110) : C(253, 226, 150);
        Color c2 = green ? C(62, 145, 52) : C(232, 176, 52);
        Color edge = green ? C(45, 110, 40) : C(176, 124, 22);
        FillRect(g, RectF(3.5f, 7, 9.5f, 4), c2);
        RectF body(2.5f, 9.5f, 27, 17.5f);
        GradV(g, body, { {0,c1},{1,c2} });
        StrokeRound(g, body, 2, edge, 1);
        Pen hl(C(255, 255, 255, 90), 0.9f);
        g.DrawLine(&hl, PointF(5, 11.5f), PointF(26, 11.5f));
        if (kind == IC_DOCS) {
            RectF pg(13.5f, 4, 13, 16);
            FillRect(g, pg, C(255, 255, 255));
            Pen pe(C(120, 125, 135), 0.8f); g.DrawRectangle(&pe, pg);
            for (int i = 0; i < 4; ++i) {
                Pen pl(C(120, 160, 200), 0.8f);
                g.DrawLine(&pl, PointF(15.5f, 7.5f + i * 2.6f), PointF(24, 7.5f + i * 2.6f));
            }
        }
        else if (kind == IC_PICTURES) {
            RectF pg(13, 4.5f, 15.5f, 13);
            FillRect(g, pg, C(255, 255, 255));
            RectF sky(14, 5.5f, 13.5f, 7);
            GradV(g, sky, { {0,C(110,180,240)},{1,C(200,230,250)} });
            PointF hp[3] = { PointF(14,16), PointF(20,9.5f), PointF(27.5f,16) };
            GraphicsPath hill;
            hill.AddPolygon(hp, 3);
            SolidBrush hb(C(90, 165, 70)); g.FillPath(&hb, &hill);
            Pen pe(C(120, 120, 130), 0.7f); g.DrawRectangle(&pe, pg);
        }
        else if (kind == IC_MUSIC) {
            SolidBrush note(C(30, 60, 130));
            g.FillEllipse(&note, RectF(13, 12, 6, 4.5f));
            Pen stem(C(30, 60, 130), 1.6f);
            g.DrawLine(&stem, PointF(18.6f, 13.5f), PointF(18.6f, 5));
            g.DrawLine(&stem, PointF(18.6f, 5), PointF(24, 6.5f));
        }
        else if (kind == IC_FAV) {
            PointF star[10];
            for (int i = 0; i < 10; ++i) {
                float ang = -1.5707963f + i * 3.14159265f / 5.0f;
                float rr = (i % 2 == 0) ? 5.4f : 2.4f;
                star[i] = PointF(19.5f + cosf(ang) * rr, 14.5f + sinf(ang) * rr);
            }
            GraphicsPath sp; sp.AddPolygon(star, 10);
            SolidBrush sb(C(250, 205, 30)); g.FillPath(&sb, &sp);
            Pen se(C(170, 130, 10), 0.7f); g.DrawPath(&se, &sp);
        }
        else if (kind == IC_SHARED) {
            SolidBrush per(C(245, 245, 250));
            g.FillEllipse(&per, RectF(15, 10, 4.2f, 4.2f));
            g.FillEllipse(&per, RectF(21, 11, 4.2f, 4.2f));
            g.FillEllipse(&per, RectF(15.5f, 15, 8.5f, 5.5f));
        }
        else if (kind == IC_ALLPROG) {
            Pen arrow(C(255, 255, 255), 2.2f);
            g.DrawLine(&arrow, PointF(16, 18), PointF(16, 26));
            g.DrawLine(&arrow, PointF(16, 18), PointF(16, 26));
            GraphicsPath ah;
            ah.AddPolygon(new PointF[3]{ PointF(12.5f, 21), PointF(19.5f, 21), PointF(16, 26.5f) }, 3);
            SolidBrush ab(C(255, 255, 255)); g.FillPath(&ab, &ah);
        }
        break;
    }
    case IC_RECYCLE: {
        RectF rim(6, 6.5f, 20, 5.5f);
        GradV(g, rim, { {0,C(232,244,252)},{1,C(150,186,216)} });
        StrokeRound(g, rim, 2.4f, C(90, 125, 160), 0.9f);
        PointF bodyPts[4] = { PointF(7.5f,11.5f), PointF(24.5f,11.5f), PointF(22.5f,27.5f), PointF(9.5f,27.5f) };
        GraphicsPath bp; bp.AddPolygon(bodyPts, 4);
        LinearGradientBrush lb(RectF(8, 11, 16, 17), C(214, 234, 248, 220), C(118, 158, 196, 220), LinearGradientModeVertical);
        g.FillPath(&lb, &bp);
        Pen be(C(88, 122, 158, 230), 0.9f); g.DrawPath(&be, &bp);
        GraphicsPath gl; gl.AddPolygon(new PointF[3]{ PointF(12,17), PointF(20,17), PointF(16,21.5f) }, 3);
        SolidBrush gb(C(60, 150, 70)); g.FillPath(&gb, &gl);
        Pen glp(C(255, 255, 255, 200), 0.7f); g.DrawPath(&glp, &gl);
        break;
    }
    case IC_IE: {
        GradV(g, RectF(3, 3, 26, 26), { {0,C(120,195,248)},{0.45f,C(35,115,215)},{1,C(12,60,150)} });
        Pen ring(C(10, 60, 140), 0.9f);
        g.DrawEllipse(&ring, RectF(3, 3, 26, 26));
        Pen white(C(255, 255, 255), 2.6f);
        g.DrawArc(&white, RectF(7.5f, 7.5f, 18, 16), 20, 300);
        g.DrawLine(&white, PointF(6.5f, 16.5f), PointF(23, 14.5f));
        g.DrawArc(&white, RectF(11, 12, 12, 8), 190, 170);
        break;
    }
    case IC_NOTEPAD:
    case IC_TEXT: {
        RectF pg(5, 3.5f, 21, 25);
        FillRect(g, pg, C(255, 255, 255));
        Pen pe(C(120, 125, 135), 0.9f); g.DrawRectangle(&pe, pg);
        FillRect(g, RectF(5, 3.5f, 21, 4.2f), C(42, 92, 180));
        for (int i = 0; i < 7; ++i) {
            Pen pl(C(150, 155, 165), 0.7f);
            g.DrawLine(&pl, PointF(8, 11.5f + i * 2.5f), PointF(25, 11.5f + i * 2.5f));
        }
        break;
    }
    case IC_MINE: {
        RectF bd(3, 3, 27, 27);
        FillRect(g, bd, C(196, 199, 204));
        Pen be(C(90, 92, 98), 0.9f); g.DrawRectangle(&be, bd);
        Pen grid(C(150, 153, 158), 0.7f);
        for (int i = 1; i < 3; ++i) {
            g.DrawLine(&grid, PointF(3 + i * 9, 3), PointF(3 + i * 9, 30));
            g.DrawLine(&grid, PointF(3, 3 + i * 9), PointF(30, 3 + i * 9));
        }
        SolidBrush bomb(C(20, 20, 20));
        g.FillEllipse(&bomb, RectF(9, 12, 12, 12));
        Pen spike(C(20, 20, 20), 1.5f);
        g.DrawLine(&spike, PointF(15, 10), PointF(15, 15));
        g.DrawLine(&spike, PointF(15, 20), PointF(15, 25));
        g.DrawLine(&spike, PointF(9, 18), PointF(13, 18));
        g.DrawLine(&spike, PointF(17, 18), PointF(21, 18));
        SolidBrush hl(C(255, 255, 255, 180)); g.FillEllipse(&hl, RectF(12, 14, 3, 3));
        Pen pole(C(80, 40, 30), 1.2f); g.DrawLine(&pole, PointF(22, 5), PointF(22, 11));
        GraphicsPath fl; fl.AddPolygon(new PointF[3]{ PointF(22,5), PointF(27,7), PointF(22,9) }, 3);
        SolidBrush fb(C(210, 40, 30)); g.FillPath(&fb, &fl);
        break;
    }
    case IC_DRIVE: {
        RectF bd(3, 10, 26, 13);
        GradV(g, bd, { {0,C(242,243,246)},{0.5f,C(214,217,222)},{1,C(178,182,188)} });
        StrokeRound(g, bd, 1.6f, C(110, 114, 120), 0.9f);
        Pen slot(C(90, 94, 100), 1.4f);
        g.DrawLine(&slot, PointF(6, 14.5f), PointF(19, 14.5f));
        Pen hl(C(255, 255, 255, 120), 0.9f); g.DrawLine(&hl, PointF(4.5f, 11.5f), PointF(26, 11.5f));
        SolidBrush led(C(60, 200, 80));
        g.FillEllipse(&led, RectF(23, 18.5f, 2.6f, 2.6f));
        break;
    }
    case IC_CD: {
        RectF d(3, 3, 26, 26);
        LinearGradientBrush lb(d, C(230, 236, 245), C(140, 160, 190), LinearGradientModeForwardDiagonal);
        g.FillEllipse(&lb, d);
        Pen be(C(110, 120, 140), 0.8f); g.DrawEllipse(&be, d);
        RectF hole(12, 12, 8, 8);
        SolidBrush hb(C(245, 248, 252)); g.FillEllipse(&hb, hole);
        Pen he(C(120, 130, 150), 0.8f); g.DrawEllipse(&he, hole);
        Pen shine(C(255, 255, 255, 170), 1.4f);
        g.DrawArc(&shine, RectF(6, 6, 20, 20), 200, 80);
        break;
    }
    case IC_FLOPPY: {
        RectF bd(4, 4, 24, 24);
        FillRect(g, bd, C(64, 66, 72));
        Pen be(C(35, 36, 40), 0.8f); g.DrawRectangle(&be, bd);
        RectF label(8, 6.5f, 13, 8.5f);
        FillRect(g, label, C(248, 248, 250));
        Pen le(C(150, 150, 155), 0.7f); g.DrawRectangle(&le, label);
        RectF shutter(20, 6.5f, 5.5f, 8);
        FillRect(g, shutter, C(208, 210, 214));
        Pen se(C(120, 122, 128), 0.7f); g.DrawRectangle(&se, shutter);
        break;
    }
    case IC_CONTROL: {
        RectF bd(4, 4, 24, 24);
        FillRect(g, bd, C(236, 233, 216));
        Pen be(C(120, 118, 110), 0.9f); g.DrawRectangle(&be, bd);
        FillRect(g, RectF(4, 4, 24, 4), C(60, 110, 190));
        Color tiles[4] = { C(60,130,215), C(90,175,70), C(245,190,40), C(215,80,60) };
        for (int i = 0; i < 4; ++i)
            FillRound(g, RectF(8 + (i % 2) * 9, 11 + (i / 2) * 9, 7, 7), 1.2f, tiles[i]);
        break;
    }
    case IC_HELP: {
        RectF bk(6, 3, 20, 26);
        GradV(g, bk, { {0,C(120,175,240)},{1,C(30,95,190)} });
        StrokeRound(g, bk, 1.5f, C(15, 65, 150), 0.9f);
        FillRect(g, RectF(9, 3, 2.5f, 26), C(230, 240, 255, 120));
        Pen qm(C(255, 255, 255), 2.4f);
        g.DrawArc(&qm, RectF(14.5f, 8, 9, 9), 200, 220);
        g.DrawLine(&qm, PointF(18.5f, 16), PointF(18.5f, 18.5f));
        SolidBrush dot(C(255, 255, 255)); g.FillEllipse(&dot, RectF(17.2f, 21, 2.6f, 2.6f));
        break;
    }
    case IC_SEARCH: {
        Pen ring(C(60, 70, 90), 2.6f);
        g.DrawEllipse(&ring, RectF(5, 4, 18, 18));
        SolidBrush glass(C(160, 200, 240, 70));
        g.FillEllipse(&glass, RectF(6.5f, 5.5f, 15, 15));
        Pen handle(C(90, 70, 40), 3.2f);
        g.DrawLine(&handle, PointF(21, 21), PointF(28, 28));
        break;
    }
    case IC_RUN: {
        RectF bd(3, 6, 26, 22);
        FillRect(g, bd, C(236, 233, 216));
        Pen be(C(30, 30, 30), 0.9f); g.DrawRectangle(&be, bd);
        FillRect(g, RectF(3, 6, 26, 4), C(40, 90, 180));
        RectF scr(6, 12, 20, 12);
        FillRect(g, scr, C(255, 255, 255));
        Pen pe(C(120, 120, 120), 0.7f); g.DrawRectangle(&pe, scr);
        Pen gt(C(60, 60, 60), 1.5f);
        g.DrawLine(&gt, PointF(9, 15), PointF(12.5f, 18));
        g.DrawLine(&gt, PointF(12.5f, 18), PointF(9, 21));
        break;
    }
    case IC_LOGOFF: {
        Pen gold(C(200, 160, 30), 3.2f);
        g.DrawEllipse(&gold, RectF(5, 5, 11, 11));
        Pen shaft(C(200, 160, 30), 3.0f);
        g.DrawLine(&shaft, PointF(14, 14), PointF(27, 27));
        g.DrawLine(&shaft, PointF(23, 23), PointF(26, 26));
        g.DrawLine(&shaft, PointF(20, 27), PointF(23, 24));
        break;
    }
    case IC_POWER: {
        LinearGradientBrush lb(RectF(4, 4, 24, 24), C(240, 120, 100), C(190, 30, 20), LinearGradientModeVertical);
        g.FillEllipse(&lb, RectF(5, 5, 22, 22));
        Pen ring(C(150, 20, 15), 0.9f); g.DrawEllipse(&ring, RectF(5, 5, 22, 22));
        Pen sym(C(255, 255, 255), 2.8f);
        g.DrawArc(&sym, RectF(11, 10, 10, 11), 130, 290);
        g.DrawLine(&sym, PointF(16, 8), PointF(16, 16));
        break;
    }
    case IC_MEDIA: {
        LinearGradientBrush lb(RectF(3, 3, 26, 26), C(130, 170, 240), C(50, 60, 150), LinearGradientModeVertical);
        g.FillEllipse(&lb, RectF(3, 3, 26, 26));
        Pen ring(C(30, 40, 110), 0.9f); g.DrawEllipse(&ring, RectF(3, 3, 26, 26));
        GraphicsPath tr; tr.AddPolygon(new PointF[3]{ PointF(13, 10), PointF(23, 16), PointF(13, 22) }, 3);
        SolidBrush tb(C(255, 255, 255)); g.FillPath(&tb, &tr);
        break;
    }
    case IC_MAIL: {
        RectF env(3, 8, 26, 17);
        FillRect(g, env, C(252, 252, 255));
        Pen be(C(120, 130, 150), 0.9f); g.DrawRectangle(&be, env);
        Pen flap(C(150, 170, 200), 1.0f);
        g.DrawLine(&flap, PointF(3, 8), PointF(16, 18));
        g.DrawLine(&flap, PointF(29, 8), PointF(16, 18));
        break;
    }
    case IC_MSG: {
        FillRound(g, RectF(3, 4, 18, 13), 3.5f, C(90, 170, 240));
        GraphicsPath tail;
        tail.AddPolygon(new PointF[3]{ PointF(6, 16), PointF(12, 16), PointF(6, 22) }, 3);
        SolidBrush tb(C(90, 170, 240)); g.FillPath(&tb, &tail);
        FillRound(g, RectF(11, 15, 18, 12), 3.5f, C(140, 205, 110));
        GraphicsPath tail2;
        tail2.AddPolygon(new PointF[3]{ PointF(25, 26), PointF(19, 26), PointF(25, 30) }, 3);
        SolidBrush tb2(C(140, 205, 110)); g.FillPath(&tb2, &tail2);
        break;
    }
    case IC_NET:
    case IC_TRAYNET: {
        RectF m1(2, 8, 15, 12), m2(15, 14, 15, 12);
        GradV(g, m1, { {0,C(210,225,245)},{1,C(150,175,210)} });
        Pen e1(C(80, 95, 120), 0.9f); g.DrawRectangle(&e1, m1);
        GradV(g, m2, { {0,C(210,225,245)},{1,C(150,175,210)} });
        Pen e2(C(80, 95, 120), 0.9f); g.DrawRectangle(&e2, m2);
        FillRect(g, RectF(6, 20, 6, 2), C(120, 130, 150));
        FillRect(g, RectF(19, 26, 6, 2), C(120, 130, 150));
        Pen link(C(60, 140, 60), 1.6f);
        g.DrawLine(&link, PointF(10, 11), PointF(23, 18));
        break;
    }
    case IC_PRINTER: {
        RectF paper(9, 3, 14, 11);
        FillRect(g, paper, C(255, 255, 255));
        Pen pe(C(140, 140, 145), 0.8f); g.DrawRectangle(&pe, paper);
        RectF body(3, 11, 26, 13);
        GradV(g, body, { {0,C(226,228,232)},{1,C(160,164,172)} });
        StrokeRound(g, body, 1.8f, C(100, 105, 115), 0.9f);
        RectF out(9, 18, 14, 7);
        FillRect(g, out, C(245, 245, 248));
        Pen oe(C(130, 130, 135), 0.7f); g.DrawRectangle(&oe, out);
        SolidBrush led(C(60, 190, 80)); g.FillEllipse(&led, RectF(24, 13.5f, 2.4f, 2.4f));
        break;
    }
    case IC_INFO: {
        LinearGradientBrush lb(RectF(4, 4, 24, 24), C(120, 180, 245), C(30, 90, 190), LinearGradientModeVertical);
        g.FillEllipse(&lb, RectF(4, 4, 24, 24));
        Pen ring(C(20, 70, 160), 0.9f); g.DrawEllipse(&ring, RectF(4, 4, 24, 24));
        Pen bar(C(255, 255, 255), 2.6f);
        g.DrawLine(&bar, PointF(16, 14.5f), PointF(16, 23));
        SolidBrush dot(C(255, 255, 255)); g.FillEllipse(&dot, RectF(14.6f, 9, 3, 3));
        break;
    }
    case IC_CONSOLE: {
        // 黑色命令行窗口图标：灰边框 + 黑屏 + 白字 C:\>_
        SolidBrush sh(C(0, 0, 0, 60)); g.FillRectangle(&sh, RectF(2, 6.5f, 28, 21));
        LinearGradientBrush frame(RectF(1, 4, 30, 22), C(120, 150, 200), C(40, 70, 130), LinearGradientModeVertical);
        g.FillRectangle(&frame, RectF(1, 4, 30, 22));
        Pen edge(C(20, 40, 90), 0.8f); g.DrawRectangle(&edge, RectF(1, 4, 30, 22));
        SolidBrush screen(C(8, 8, 8)); g.FillRectangle(&screen, RectF(3, 7, 26, 17));
        Pen txt(C(225, 225, 225), 1.4f);
        g.DrawLine(&txt, PointF(7, 12.5f), PointF(12, 12.5f));
        g.DrawLine(&txt, PointF(9.5f, 10), PointF(9.5f, 15));
        g.DrawLine(&txt, PointF(15, 12.5f), PointF(19, 12.5f));
        g.DrawLine(&txt, PointF(15, 15.5f), PointF(21, 15.5f));
        g.DrawLine(&txt, PointF(22, 10.5f), PointF(22, 14.5f));
        break;
    }
    default: break;
    }
    g.Restore(st);
}

// ================= 初始化 =================
static Font* NewFont(const wchar_t* name, float pt, FontStyle st) {
    FontFamily probe(name);
    const wchar_t* fam = (probe.GetLastStatus() == Ok && probe.IsAvailable()) ? name : L"Tahoma";
    return new Font(fam, pt * S, st, UnitPoint);
}

static void InitFonts() {
    // XP 的界面字体就是 Tahoma
    fUI    = NewFont(L"Tahoma", 9.0f,  FontStyleRegular);
    fUIB   = NewFont(L"Tahoma", 9.0f,  FontStyleBold);
    fSmall = NewFont(L"Tahoma", 8.0f,  FontStyleRegular);
    fTitle = NewFont(L"Tahoma", 9.5f,  FontStyleBold);
    fStart = NewFont(L"Tahoma", 10.0f, FontStyleBoldItalic);
    fBig   = NewFont(L"Tahoma", 15.0f, FontStyleBold);
    fMono  = NewFont(L"Lucida Console", 9.5f, FontStyleRegular);
    // 启动画面：Windows XP 标志
    fBootLogo  = NewFont(L"Tahoma", 40.0f, FontStyleBold);
    fBootXP    = NewFont(L"Tahoma", 29.0f, FontStyleBold);
    fBootSub   = NewFont(L"Tahoma", 22.0f, FontStyleRegular);
    fBootMicro = NewFont(L"Tahoma", 10.0f, FontStyleRegular);
    // IE7 欢迎页
    fIEHero    = NewFont(L"Tahoma", 27.0f, FontStyleRegular);
    fIEIntro   = NewFont(L"Tahoma", 13.0f, FontStyleRegular);
    fIEPill    = NewFont(L"Tahoma", 9.0f,  FontStyleRegular);
    // 退出提示条
    fTip       = NewFont(L"Tahoma", 10.5f, FontStyleRegular);
}

static void LoadAssets() {
    std::wstring p = g_exePath + L"\\assets\\bliss.png";
    Image* img = Image::FromFile(p.c_str());
    if (img && img->GetLastStatus() == Ok) g_wall = img;
    else delete img;
}

static int MeasureW(const std::wstring& s, Font* f) {
    HDC hdc = GetDC(nullptr);
    Graphics g(hdc);
    RectF b(0, 0, 0, 0);
    g.MeasureString(s.c_str(), (INT)s.size(), f, PointF(0, 0), &b);
    ReleaseDC(nullptr, hdc);
    return (int)ceilf(b.Width) + 1;
}

// ================= 几何 =================
static int TaskbarH() { return P(30); }
static RECT TaskbarRect() { RECT r{ 0, g_H - TaskbarH(), g_W, g_H }; return r; }
static int TitleH() { return P(30); }static int BorderW() { return P(3); }
static int MenuBarH() { return P(21); }

static bool HasMenuBar(AppKind a) {
    return a == APP_NOTEPAD || a == APP_EXPLORER || a == APP_MINES;
}

static RECT WindowInnerRc(const XpWindow& w) {
    int b = (w.state == 2) ? 0 : BorderW();
    RECT r{ w.rc.left + b, w.rc.top + b, w.rc.right - b, w.rc.bottom - b };
    return r;
}

// 标题栏下方，包含菜单栏
static RECT ClientAreaRc(const XpWindow& w) {
    RECT i = WindowInnerRc(w);
    RECT r{ i.left, i.top + TitleH(), i.right, i.bottom };
    return r;
}

// 去掉菜单栏后的实际客户区
static RECT ContentRect(const XpWindow& w) {
    RECT c = ClientAreaRc(w);
    if (HasMenuBar(w.app)) c.top += MenuBarH();
    return c;
}

static std::vector<std::wstring> MenuLabels(AppKind a) {
    if (a == APP_NOTEPAD)  return { L"文件(F)", L"编辑(E)", L"格式(O)", L"查看(V)", L"帮助(H)" };
    if (a == APP_EXPLORER) return { L"文件(F)", L"编辑(E)", L"查看(V)", L"收藏(A)", L"工具(T)", L"帮助(H)" };
    if (a == APP_MINES)    return { L"游戏(G)", L"帮助(H)" };
    return {};
}

static std::vector<int> MenuWidths(const XpWindow& w) {
    std::vector<std::wstring> labs = MenuLabels(w.app);
    std::vector<int> out;
    for (auto& s : labs) out.push_back(MeasureW(s, fUI) + P(18));
    return out;
}

static int MenuBarIndexAt(const XpWindow& w, int x, int y) {
    RECT c = ClientAreaRc(w);
    if (!HasMenuBar(w.app)) return -1;
    if (y < c.top || y >= c.top + MenuBarH()) return -1;
    std::vector<int> widths = MenuWidths(w);
    int cx = c.left + P(2);
    for (size_t i = 0; i < widths.size(); ++i) {
        if (x >= cx && x < cx + widths[i]) return (int)i;
        cx += widths[i];
    }
    return -1;
}

// ================= 窗口管理 =================
static XpWindow* FindWin(int id) {
    for (auto& w : g_wins) if (w.id == id) return &w;
    return nullptr;
}
static XpWindow* ActiveWin() { return FindWin(g_active); }

static void ActivateWin(int id) {
    XpWindow* w = FindWin(id);
    if (!w) return;
    g_active = id;
    w->z = ++g_zTop;
}

static void CloseWin(int id) {
    for (size_t i = 0; i < g_wins.size(); ++i) {
        if (g_wins[i].id == id) {
            g_wins.erase(g_wins.begin() + i);
            break;
        }
    }
    if (g_active == id) {
        g_active = 0;
        int bestZ = -1;
        for (auto& w : g_wins) {
            if (w.state != 1 && w.z > bestZ) { bestZ = w.z; g_active = w.id; }
        }
    }
}

static void CascadeRect(RECT& rc, int w, int h) {
    static int n = 0;
    int bx = P(100) + (n % 6) * P(26);
    int by = P(50) + (n % 6) * P(24);
    rc = MkRect(bx, by, w, h);
    if (rc.right > g_W - P(10)) rc.left = g_W - P(10) - w;
    if (rc.bottom > g_H - TaskbarH() - P(10)) rc.top = g_H - TaskbarH() - P(10) - h;
    if (rc.left < 0) rc.left = 0;
    if (rc.top < 0) rc.top = 0;
    ++n;
}

static void StartMines(XpWindow& w);

static void CreateWindowOf(AppKind kind, const std::wstring& path) {
    XpWindow w;
    w.id = g_nextID++;
    w.app = kind;
    w.z = ++g_zTop;
    int cw = P(560), ch = P(430);
    switch (kind) {
    case APP_NOTEPAD:
        w.title = L"无标题 - 记事本"; w.icon = IC_NOTEPAD;
        w.text = L""; w.caret = 0;
        cw = P(600); ch = P(440);
        break;
    case APP_EXPLORER: {
        w.path = path.empty() ? L"我的电脑" : path;
        w.title = w.path; w.icon = IC_MYCOMP;
        cw = P(720); ch = P(500);
        break;
    }
    case APP_MINES: {
        w.title = L"扫雷"; w.icon = IC_MINE;
        int cell = P(20);
        cw = 9 * cell + P(24);
        ch = P(56) + 9 * cell + P(30);
        StartMines(w);
        break;
    }
    case APP_ABOUT:
        w.title = L"关于 Windows"; w.icon = IC_FLAG;
        cw = P(430); ch = P(270);
        break;
    case APP_RUN:
        w.title = L"运行"; w.icon = IC_RUN;
        cw = P(402); ch = P(200);
        break;
    case APP_SHUTDOWN:
        w.title = L"关闭 Windows"; w.icon = IC_POWER;
        cw = P(430); ch = P(330);
        break;
    case APP_CONSOLE:
        w.title = L"命令提示符"; w.icon = IC_CONSOLE;
        w.path = L"C:\\Documents and Settings\\Administrator";
        cw = P(640); ch = P(400);
        ConPrint(w, L"Microsoft Windows XP [版本 5.1.2600]");
        ConPrint(w, L"(C) 版权所有 1985-2001 Microsoft Corp.");
        ConPrint(w, L"");
        break;
    case APP_POWERSHELL:
        w.title = L"Windows PowerShell"; w.icon = IC_CONSOLE;
        w.path = L"C:\\Documents and Settings\\Administrator";
        cw = P(660); ch = P(400);
        ConPrint(w, L"Windows PowerShell 1.0");
        ConPrint(w, L"版权所有 (C) 2006 Microsoft Corporation。保留所有权利。");
        ConPrint(w, L"键入 \"help\" 可以查看可用命令。");
        ConPrint(w, L"");
        break;
    case APP_QQ:
        w.title = L"QQ2004"; w.icon = IC_QQ;
        cw = P(250); ch = P(550);
        break;
    case APP_QQCHAT:
        w.title = L"与 好友 聊天中"; w.icon = IC_QQ;
        cw = P(650); ch = P(480);
        w.chatLines.push_back(L"系统消息：欢迎使用 QQ2004");
        break;
    case APP_QQLOGIN:
        w.title = L"qq用户登录"; w.icon = IC_QQ;
        cw = P(430); ch = P(330);
        break;
    case APP_IE:
        w.title = L"Internet Explorer 7: Home - Windows Internet Explorer"; w.icon = IC_IE;
        w.ieUrl = L"http://www.microsoft.com/windows/ie/default.mspx";
        w.ieKind = 0; w.ieSite = -1; w.ieStatus = L"完成";
        cw = P(980); ch = P(640);
        break;
    case APP_STORE:
        w.title = L"Windows 应用商店"; w.icon = IC_STORE;
        cw = P(860); ch = P(580);
        break;
    case APP_DIALUP:
        w.title = g_online ? L"宽带连接 状态" : L"连接 宽带连接";
        w.icon = IC_BB;
        cw = P(396); ch = P(300);
        w.bbState = g_online ? 2 : 0;
        if (g_online) w.bbTick = (int)g_onlineTick;
        w.bbField = 0;
        break;
    case APP_PRODUCT:
        w.title = L"程序"; w.icon = IC_INFO;
        cw = P(760); ch = P(540);
        break;
    }
    // 外框尺寸 = 客户区 + 边框 + 标题栏 + 菜单栏
    int extraW = BorderW() * 2;
    int extraH = BorderW() * 2 + TitleH() + (HasMenuBar(kind) ? MenuBarH() : 0);
    CascadeRect(w.rc, cw + extraW, ch + extraH);
    w.rcNormal = w.rc;
    g_wins.push_back(w);
    g_active = w.id;
    Snd(L"open.wav");
}

static void OpenApp(AppKind kind, const std::wstring& path) {
    Dbg("OpenApp " + std::to_string((int)kind));
    CreateWindowOf(kind, path);
    InvalidateAll();
}

static void WindowPath(GraphicsPath& p, const RECT& rc, float rad) {
    float x = (float)rc.left, y = (float)rc.top;
    float w = (float)(rc.right - rc.left), h = (float)(rc.bottom - rc.top);
    float d = rad * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddLine(PointF(x + w, y + h), PointF(x, y + h));
    p.AddLine(PointF(x, y + h), PointF(x, y + d));
    p.CloseFigure();
}

static void TitleButtonRects(const XpWindow& w, RECT out[3]) {
    RECT in = WindowInnerRc(w);
    int bs = P(21);
    int y = in.top + P(4);
    int xClose = in.right - P(3) - bs;
    int xMax = xClose - bs - P(2);
    int xMin = xMax - bs - P(2);
    out[2] = MkRect(xClose, y, bs, bs);
    out[1] = MkRect(xMax, y, bs, bs);
    out[0] = MkRect(xMin, y, bs, bs);
}

static void DrawTitleButton(Graphics& g, const RECT& r, int type, bool hover, bool pressed, bool active) {
    RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    Color c1, c2;
    if (type == 2) {                        // 关闭键：XP 里一直是红橙色，只有悬停才变亮
        if (pressed)      { c1 = C(198, 68, 42);  c2 = C(146, 28, 14); }
        else if (hover)   { c1 = C(255, 178, 148); c2 = C(208, 58, 34); }
        else              { c1 = C(238, 142, 112); c2 = C(176, 38, 22); }
    }
    else if (pressed)       { c1 = C(48, 96, 192);   c2 = C(26, 62, 148); }
    else if (hover)         { c1 = C(170, 212, 255); c2 = C(54, 110, 214); }
    else                    { c1 = C(134, 186, 250); c2 = C(46, 100, 206); }
    if (!active && !hover && type != 2) { c1 = C(152, 168, 202); c2 = C(112, 130, 176); }
    GradV(g, rr, { {0,c1},{1,c2} });
    StrokeRound(g, rr, P(3), C(255, 255, 255, 150), 0.6f);
    Pen glyph(C(255, 255, 255), P(1.5f));
    float cx = rr.X + rr.Width / 2, cy = rr.Y + rr.Height / 2;
    float a = PF(4.5f);
    if (type == 0) {
        g.DrawLine(&glyph, PointF(cx - a, cy + PF(2)), PointF(cx + a, cy + PF(2)));
    } else if (type == 1) {
        Pen p(C(255, 255, 255), P(1.4f));
        g.DrawRectangle(&p, RectF(cx - a, cy - a + PF(1), a * 2, a * 2));
        g.DrawLine(&p, PointF(cx - a, cy - a + PF(1)), PointF(cx - a + PF(2), cy - a + PF(1)));
    } else {
        g.DrawLine(&glyph, PointF(cx - a, cy - a), PointF(cx + a, cy + a));
        g.DrawLine(&glyph, PointF(cx + a, cy - a), PointF(cx - a, cy + a));
    }
}

static void DrawMenuBar(Graphics& g, XpWindow& w) {
    RECT c = ClientAreaRc(w);
    RectF r((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)MenuBarH());
    GradV(g, r, { {0,C(250,249,246)},{1,C(235,232,221)} });
    Pen bottom(C(188, 184, 170), 1);
    g.DrawLine(&bottom, PointF(r.X, r.Y + r.Height - 1), PointF(r.X + r.Width, r.Y + r.Height - 1));

    std::vector<std::wstring> labs = MenuLabels(w.app);
    std::vector<int> widths = MenuWidths(w);
    int x = c.left + P(2);
    for (size_t i = 0; i < labs.size(); ++i) {
        RectF ir((REAL)x, (REAL)(c.top + P(1)), (REAL)widths[i], (REAL)(MenuBarH() - P(3)));
        bool hov = (g_hover.kind == 7 && g_hover.a == w.id && g_hover.b == (int)i);
        if (hov || (g_menuOpen && g_menuOwner == w.id && w.menuHover == (int)i)) {
            FillRound(g, ir, P(2), C(49, 106, 197));
            Txt(g, labs[i], fUI, C(255, 255, 255), ir, 1, 1);
        } else {
            Txt(g, labs[i], fUI, C(20, 20, 20), ir, 1, 1);
        }
        x += widths[i];
    }
}

static void DrawWindow(Graphics& g, XpWindow& w, bool active) {
    if (w.state == 1) return;
    bool maxed = (w.state == 2);
    if (!maxed) ShadowRect(g, w.rc, P(3));

    if (maxed) {
        FillRect(g, RectF((REAL)w.rc.left, (REAL)w.rc.top,
            (REAL)(w.rc.right - w.rc.left), (REAL)(w.rc.bottom - w.rc.top)), C(236, 233, 216));
    } else {
        GraphicsPath p;
        WindowPath(p, w.rc, PF(8));
        // Luna 外框：上亮下暗，越到底部越深（原来整块只有一段渐变，看起来是“一块蓝塑料”）
        LinearGradientBrush lb(RectF((REAL)w.rc.left, (REAL)w.rc.top, (REAL)(w.rc.right - w.rc.left),
            (REAL)(w.rc.bottom - w.rc.top)), C(86, 152, 255), C(4, 30, 116), LinearGradientModeVertical);
        g.FillPath(&lb, &p);
        // 外轮廓 1px 深蓝，圆角才有边
        Pen edge(active ? C(6, 48, 196) : C(118, 136, 172), 1.0f);
        g.DrawPath(&edge, &p);
        // 整圈内高光：XP 的边框靠这道亮边才有“玻璃”感，少了它就是一块蓝色塑料
        {
            GraphicsPath p2;
            RECT r2 = w.rc;
            InflateRect(&r2, -1, -1);
            WindowPath(p2, r2, PF(7));
            Pen spec(active ? C(214, 234, 255, 95) : C(230, 238, 250, 55), 1.0f);
            g.DrawPath(&spec, &p2);
        }
        // 顶部圆角上的高光
        Pen hi(C(255, 255, 255, active ? 130 : 70), 1.0f);
        g.DrawLine(&hi, PointF((REAL)w.rc.left + PF(11), (REAL)w.rc.top + 1.0f),
            PointF((REAL)w.rc.right - PF(11), (REAL)w.rc.top + 1.0f));
    }

    RECT in = WindowInnerRc(w);
    FillRect(g, RectF((REAL)in.left, (REAL)in.top, (REAL)(in.right - in.left),
        (REAL)(in.bottom - in.top)), C(236, 233, 216));

    // 客户区内侧一条 1px 亮线（XP 的边框和内容之间那道亮缝）
    if (!maxed) {
        Pen inner(active ? C(255, 255, 255, 105) : C(255, 255, 255, 55), 1.0f);
        g.DrawLine(&inner, PointF((REAL)in.left - 0.5f, (REAL)in.top), PointF((REAL)in.left - 0.5f, (REAL)in.bottom));
        g.DrawLine(&inner, PointF((REAL)in.right + 0.5f, (REAL)in.top), PointF((REAL)in.right + 0.5f, (REAL)in.bottom));
        g.DrawLine(&inner, PointF((REAL)in.left, (REAL)in.bottom + 0.5f), PointF((REAL)in.right, (REAL)in.bottom + 0.5f));
    }

    // 标题栏
    RectF tr((REAL)in.left, (REAL)in.top, (REAL)(in.right - in.left), (REAL)TitleH());
    if (active) {
        // 按 XP Luna 实际的取样点走：顶部 6% 有一道亮带，往下压到很深的蓝
        GradV(g, tr, { {0.00f,C(0,88,238)},{0.03f,C(53,147,255)},{0.06f,C(40,142,255)},
                       {0.08f,C(18,125,255)},{0.10f,C(3,111,252)},{0.14f,C(2,98,238)},
                       {0.20f,C(0,87,229)},{0.24f,C(0,84,227)},{0.56f,C(0,85,235)},
                       {0.81f,C(0,91,245)},{0.94f,C(0,77,228)},{1.00f,C(0,59,186)} });
        Pen top(C(255, 255, 255, 90), 1);
        g.DrawLine(&top, PointF(tr.X + PF(10), tr.Y + 0.5f), PointF(tr.X + tr.Width - PF(10), tr.Y + 0.5f));
    } else {
        GradV(g, tr, { {0,C(116,142,188)},{0.28f,C(150,174,210)},{0.62f,C(146,170,206)},{1,C(110,130,174)} });
    }

    // 标题栏图标 + 文字
    int iconSize = P(18);
    DrawIcon(g, w.icon, RectF((REAL)in.left + P(6), (REAL)(in.top + (TitleH() - iconSize) / 2), (REAL)iconSize, (REAL)iconSize));
    int tx = in.left + P(28);
    int tw = in.right - in.left - P(80);
    if (w.app == APP_MINES) { /* 保持简洁 */ }
    Txt(g, w.title, fTitle, C(0, 10, 40, 120),
        RectF((REAL)tx + 1, (REAL)in.top + 1, (REAL)tw, (REAL)TitleH()), 0, 1, true);
    Txt(g, w.title, fTitle, C(255, 255, 255),
        RectF((REAL)tx, (REAL)in.top, (REAL)tw, (REAL)TitleH()), 0, 1, true);

    // 标题栏按钮
    RECT br[3]; TitleButtonRects(w, br);
    for (int i = 0; i < 3; ++i) {
        bool hov = (g_hover.kind == 6 && g_hover.a == w.id && g_hover.b == i);
        bool down = g_lbutton && hov;
        int type = (i == 1 && maxed) ? 1 : i;
        DrawTitleButton(g, br[i], type, hov, down, active);
    }

    if (HasMenuBar(w.app)) DrawMenuBar(g, w);
    DrawWindowContent(g, w);
    (void)tw;
}

// ================= 记事本 =================
static int MonoCharW() {
    static int c = 0;
    if (c <= 0) c = (std::max)(1, MeasureW(L"MMMMMMMMMM", fMono) / 10);
    return c;
}
static int MonoLineH() {
    static int c = 0;
    if (c <= 0) {
        HDC hdc = GetDC(nullptr);
        { Graphics g(hdc); REAL hh = fMono->GetHeight(&g); c = (int)ceilf(hh) + P(2); }
        ReleaseDC(nullptr, hdc);
    }
    return c;
}

static RECT NotepadEditRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(2), c.top + P(2), c.right - c.left - P(4), c.bottom - c.top - P(4));
}
static int NotepadCols(const XpWindow& w) {
    RECT e = NotepadEditRect(w);
    int avail = e.right - e.left - P(16);
    return (std::max)(1, avail / MonoCharW());
}
static std::vector<std::pair<int, int>> NotepadVisualLines(const XpWindow& w) {
    std::vector<std::pair<int, int>> out;
    int cols = NotepadCols(w);
    int start = 0, col = 0;
    if (w.text.empty()) { out.push_back({ 0,0 }); return out; }
    for (int i = 0; i < (int)w.text.size(); ++i) {
        wchar_t ch = w.text[i];
        if (ch == L'\n') { out.push_back({ start,i }); start = i + 1; col = 0; continue; }
        if (w.wrap && col >= cols) { out.push_back({ start,i }); start = i; col = 0; }
        ++col;
    }
    out.push_back({ start,(int)w.text.size() });
    return out;
}
static RECT NotepadScrollRc(const XpWindow& w) {
    RECT e = NotepadEditRect(w);
    return MkRect(e.right - P(16), e.top, P(16), e.bottom - e.top);
}
static void DrawScrollbar(Graphics& g, const RECT& r, float pos, float page, bool hover) {
    GradV(g, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top)),
        { {0,C(238,242,250)},{1,C(214,222,238)} });
    Pen edge(C(170, 178, 195), 1);
    g.DrawLine(&edge, PointF((REAL)r.left + 0.5f, (REAL)r.top), PointF((REAL)r.left + 0.5f, (REAL)r.bottom));
    int uh = r.bottom - r.top;
    int th = (std::max)(P(18), (int)(uh * page));
    int ty = r.top + (int)((uh - th) * pos);
    RectF tr((REAL)r.left + 1, (REAL)ty, (REAL)(r.right - r.left - 2), (REAL)th);
    GradV(g, tr, { {0,C(250,252,255)},{0.5f,C(226,232,246)},{1,C(196,206,228)} });
    StrokeRound(g, tr, P(2), hover ? C(90, 130, 200) : C(150, 160, 180), 1);
    for (int i = -1; i <= 1; ++i) {
        Pen dot(C(110, 120, 140), 1);
        g.DrawLine(&dot, PointF(tr.X + PF(3), tr.Y + tr.Height / 2 + i * PF(2)),
                   PointF(tr.X + tr.Width - PF(3), tr.Y + tr.Height / 2 + i * PF(2)));
    }
}
static void DrawNotepad(Graphics& g, XpWindow& w) {
    RECT e = NotepadEditRect(w);
    FillRect(g, RectF((REAL)e.left, (REAL)e.top, (REAL)(e.right - e.left), (REAL)(e.bottom - e.top)), C(255, 255, 255));
    {
        // 记事本编辑区的凹陷边框
        Pen edge(C(122, 128, 138), 1);
        g.DrawRectangle(&edge, RectF((REAL)e.left + 0.5f, (REAL)e.top + 0.5f,
            (REAL)(e.right - e.left - 1), (REAL)(e.bottom - e.top - 1)));
    }
    std::vector<std::pair<int, int>> lines = NotepadVisualLines(w);
    int lh = MonoLineH(), cw = MonoCharW();
    int visible = (std::max)(1, (int)((e.bottom - e.top - P(2)) / lh));
    w.scroll = ClampI(w.scroll, 0, (std::max)(0, (int)lines.size() - visible));
    for (int i = 0; i < visible; ++i) {
        int li = i + w.scroll;
        if (li >= (int)lines.size()) break;
        int s = lines[li].first, en = lines[li].second;
        float ly = (REAL)(e.top + P(1) + i * lh);
        float lx = (REAL)(e.left + P(2));
        // 选中区域先铺深蓝底
        int sl = NpHasSel(w) ? NpSelLo(w) : -1;
        int sh = NpHasSel(w) ? NpSelHi(w) : -1;
        if (sh > s && sl < en) {
            int a = (std::max)(s, sl), b = (std::min)(en, sh);
            float x1 = lx + (float)(a - s) * cw;
            float x2 = lx + (float)(b - s) * cw;
            if (x2 < x1 + P(2)) x2 = x1 + P(2);
            FillRect(g, RectF(x1, ly, x2 - x1, (REAL)lh), C(49, 106, 197));
            // 选区外两段正常色，选区内白色
            if (a > s) Txt(g, w.text.substr(s, a - s), fMono, C(20, 20, 20), RectF(lx, ly, (REAL)(e.right - e.left - P(4)), (REAL)lh), 0, 0, false, false);
            Txt(g, w.text.substr(a, b - a), fMono, C(255, 255, 255), RectF(x1, ly, (REAL)(e.right - e.left - P(4)), (REAL)lh), 0, 0, false, false);
            if (en > b) Txt(g, w.text.substr(b, en - b), fMono, C(20, 20, 20), RectF(lx + (float)(b - s) * cw, ly, (REAL)(e.right - e.left - P(4)), (REAL)lh), 0, 0, false, false);
        } else {
            Txt(g, w.text.substr(s, en - s), fMono, C(20, 20, 20),
                RectF(lx, ly, (REAL)(e.right - e.left - P(4)), (REAL)lh), 0, 0, false, false);
        }
    }
    if ((int)lines.size() > visible) {
        float pos = (float)w.scroll / (float)((std::max)(1, (int)lines.size() - visible));
        DrawScrollbar(g, NotepadScrollRc(w), pos, (float)visible / lines.size(), g_hover.kind == 12 && g_hover.a == w.id);
    }
    if (g_active == w.id && g_caretOn) {
        int line = 0, col = 0;
        for (int i = 0; i < (int)lines.size(); ++i) {
            if (w.caret >= lines[i].first && w.caret <= lines[i].second) { line = i; col = w.caret - lines[i].first; break; }
        }
        int cx = e.left + P(2) + col * cw;
        int cy = e.top + P(1) + (line - w.scroll) * lh;
        if (cy >= e.top - lh && cy <= e.bottom) {
            Pen caretPen(C(10, 10, 10), P(1.2f));
            g.DrawLine(&caretPen, PointF((REAL)cx, (REAL)cy), PointF((REAL)cx, (REAL)(cy + lh - 2)));
            ImeCaretAt(cx + 1, cy + lh);
        }
    }
}

// ================= 我的电脑 / 资源管理器 =================
struct ExItem { std::wstring name; std::wstring info; int icon; RECT rc; std::wstring target; };
struct ExGroup { std::wstring title; std::vector<ExItem> items; };
struct ExLayout { RECT toolbar, addr, body, pane, status, back, fwd, search, folders; };

static ExLayout ExplorerLayout(const XpWindow& w) {
    ExLayout L{};
    RECT c = ContentRect(w);
    L.toolbar = MkRect(c.left, c.top, c.right - c.left, P(30));
    L.addr = MkRect(c.left, c.top + P(30), c.right - c.left, P(26));
    L.status = MkRect(c.left, c.bottom - P(22), c.right - c.left, P(22));
    L.body = MkRect(c.left, c.top + P(56), c.right - c.left, L.status.top - (c.top + P(56)));
    L.pane = MkRect(L.body.left, L.body.top, P(188), L.body.bottom - L.body.top);
    int x = c.left + P(6), y = c.top + P(3);
    L.back = MkRect(x, y + P(2), P(28), P(24));
    L.fwd = MkRect(x + P(30), y + P(2), P(28), P(24));
    L.search = MkRect(x + P(64), y + P(2), P(74), P(24));
    L.folders = MkRect(x + P(140), y + P(2), P(74), P(24));
    return L;
}

static std::vector<ExGroup> ExplorerGroups(XpWindow& w) {
    std::vector<ExGroup> gs;
    RECT body = ExplorerLayout(w).body;
    int x0 = body.left + P(188) + P(16);
    int y = body.top + P(10);
    int iw = P(176), ih = P(56);
    auto addGroup = [&](const wchar_t* title) {
        ExGroup grp; grp.title = title;
        gs.push_back(grp);
        y += P(26);
    };
    auto addItem = [&](const wchar_t* name, const wchar_t* info, int icon, const wchar_t* target, int col) {
        ExItem it;
        it.name = name; it.info = info; it.icon = icon; it.target = target;
        it.rc = MkRect(x0 + col * iw, y, iw, ih);
        if (!gs.empty()) gs.back().items.push_back(it);
    };
    if (w.path == L"我的电脑") {
        addGroup(L"在这台计算机上存储的文件");
        addItem(L"共享文档", L"", IC_SHARED, L"共享文档", 0);
        addItem(L"Administrator 的文档", L"", IC_DOCS, L"我的文档", 1);
        y += ih + P(12);
        addGroup(L"硬盘");
        addItem(L"本地磁盘 (C:)", L"", IC_DRIVE, L"C:", 0);
        y += ih + P(12);
        addGroup(L"有可移动存储的设备");
        addItem(L"3.5 英寸软盘 (A:)", L"", IC_FLOPPY, L"A:", 0);
        addItem(L"CD 驱动器 (D:)", L"", IC_CD, L"D:", 1);
    } else if (w.path == L"我的文档") {
        addGroup(L"我的文档");
        addItem(L"我的图片", L"", IC_PICTURES, L"我的图片", 0);
        addItem(L"我的音乐", L"", IC_MUSIC, L"我的音乐", 1);
        addItem(L"我的视频", L"", IC_FOLDER, L"我的视频", 2);
    } else if (w.path == L"控制面板") {
        addGroup(L"控制面板");
        addItem(L"外观和主题", L"", IC_CONTROL, L"外观和主题", 0);
        addItem(L"声音、语音和音频设备", L"", IC_VOLUME, L"声音", 1);
        addItem(L"打印机和其他硬件", L"", IC_PRINTER, L"打印机", 2);
        addItem(L"网络和 Internet 连接", L"", IC_NET, L"网络", 3);
    }
    return gs;
}

static void DrawExButton(Graphics& g, const RECT& r, const std::wstring& label, int icon, bool enabled, bool hover) {
    RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    if (hover && enabled) { FillRound(g, rr, P(3), C(214, 230, 250)); StrokeRound(g, rr, P(3), C(120, 160, 220), 1); }
    Color tc = enabled ? C(20, 20, 20) : C(140, 140, 140);
    if (icon > 0) DrawIcon(g, icon, RectF((REAL)r.left + P(2), (REAL)r.top + P(2), (REAL)P(20), (REAL)P(20)));
    if (!label.empty()) Txt(g, label, fUI, tc, RectF((REAL)r.left + P(24), (REAL)r.top, (REAL)(r.right - r.left - P(24)), (REAL)(r.bottom - r.top)), 0, 1);
}
static void DrawBackArrow(Graphics& g, const RECT& r, bool enabled, bool forward) {
    RectF c((REAL)(r.left + r.right) / 2 - P(9), (REAL)(r.top + r.bottom) / 2 - P(9), (REAL)P(18), (REAL)P(18));
    LinearGradientBrush lb(c, enabled ? C(120, 200, 110) : C(190, 190, 190), enabled ? C(40, 130, 40) : C(150, 150, 150), LinearGradientModeVertical);
    g.FillEllipse(&lb, c);
    Pen ring(enabled ? C(25, 95, 25) : C(120, 120, 120), 0.8f); g.DrawEllipse(&ring, c);
    Pen arw(C(255, 255, 255), P(2.0f));
    float cy = c.Y + c.Height / 2;
    if (!forward) {
        g.DrawLine(&arw, PointF(c.X + PF(10), cy), PointF(c.X + PF(6), cy));
        g.DrawLine(&arw, PointF(c.X + PF(6), cy), PointF(c.X + PF(9), cy - PF(3.5f)));
        g.DrawLine(&arw, PointF(c.X + PF(6), cy), PointF(c.X + PF(9), cy + PF(3.5f)));
    } else {
        g.DrawLine(&arw, PointF(c.X + PF(8), cy), PointF(c.X + PF(12), cy));
        g.DrawLine(&arw, PointF(c.X + PF(12), cy), PointF(c.X + PF(9), cy - PF(3.5f)));
        g.DrawLine(&arw, PointF(c.X + PF(12), cy), PointF(c.X + PF(9), cy + PF(3.5f)));
    }
}

static void DrawExplorer(Graphics& g, XpWindow& w) {
    ExLayout L = ExplorerLayout(w);
    // 工具栏
    GradV(g, RectF((REAL)L.toolbar.left, (REAL)L.toolbar.top, (REAL)(L.toolbar.right - L.toolbar.left), (REAL)(L.toolbar.bottom - L.toolbar.top)),
        { {0,C(250,250,247)},{1,C(232,229,218)} });
    DrawBackArrow(g, L.back, true, false);
    DrawBackArrow(g, L.fwd, false, true);
    DrawExButton(g, L.search, L"搜索", IC_SEARCH, true, g_hover.kind == 13 && g_hover.a == w.id && g_hover.b == 0);
    DrawExButton(g, L.folders, L"文件夹", IC_FOLDER, true, g_hover.kind == 13 && g_hover.a == w.id && g_hover.b == 1);
    Pen sep(C(190, 186, 172), 1);
    g.DrawLine(&sep, PointF((REAL)L.toolbar.left + P(2), (REAL)L.toolbar.bottom - 1),
               PointF((REAL)L.toolbar.right - P(2), (REAL)L.toolbar.bottom - 1));

    // 地址栏
    RectF ar((REAL)L.addr.left, (REAL)L.addr.top, (REAL)(L.addr.right - L.addr.left), (REAL)(L.addr.bottom - L.addr.top));
    GradV(g, ar, { {0,C(250,250,247)},{1,C(232,229,218)} });
    Txt(g, L"地址", fUI, C(20, 20, 20), RectF(ar.X + PF(6), ar.Y, PF(40), ar.Height), 0, 1);
    RectF combo(ar.X + PF(44), ar.Y + PF(3), ar.Width - PF(56), ar.Height - PF(6));
    FillRect(g, combo, C(255, 255, 255));
    StrokeRound(g, combo, P(2), C(120, 140, 180), 1);
    DrawIcon(g, w.path == L"控制面板" ? IC_CONTROL : (w.path == L"我的文档" ? IC_DOCS : IC_MYCOMP),
             RectF(combo.X + PF(3), combo.Y + PF(2), PF(16), PF(16)));
    Txt(g, w.path, fUI, C(20, 20, 20), RectF(combo.X + PF(22), combo.Y, combo.Width - PF(40), combo.Height), 0, 1);
    // 下拉箭头
    RectF dd(combo.X + combo.Width - PF(18), combo.Y, PF(18), combo.Height);
    FillRect(g, dd, C(240, 244, 252));
    Pen ddp(C(90, 100, 120), 1);
    g.DrawLine(&ddp, PointF(dd.X + PF(6), dd.Y + dd.Height / 2 - PF(2)), PointF(dd.X + PF(11), dd.Y + dd.Height / 2 + PF(3)));
    g.DrawLine(&ddp, PointF(dd.X + PF(16), dd.Y + dd.Height / 2 - PF(2)), PointF(dd.X + PF(11), dd.Y + dd.Height / 2 + PF(3)));
    Pen bottomLine(C(190, 186, 172), 1);
    g.DrawLine(&bottomLine, PointF(ar.X, ar.Y + ar.Height - 1), PointF(ar.X + ar.Width, ar.Y + ar.Height - 1));

    // 左侧任务面板
    RectF pane((REAL)L.pane.left, (REAL)L.pane.top, (REAL)(L.pane.right - L.pane.left), (REAL)(L.pane.bottom - L.pane.top));
    GradV(g, pane, { {0,C(112,155,222)},{0.35f,C(180,205,240)},{1,C(231,239,252)} });

    auto paneBlock = [&](float y, float h, const std::wstring& title, Color titleCol, std::vector<int> links) {
        RectF bl(pane.X + PF(10), pane.Y + y, pane.Width - PF(20), h);
        FillRound(g, bl, P(4), C(255, 255, 255, 235));
        Txt(g, title, fUIB, titleCol, RectF(bl.X + PF(10), bl.Y + PF(4), bl.Width - PF(20), PF(18)), 0, 1);
        int ly = (int)(bl.Y + PF(24));
        for (size_t i = 0; i < links.size(); ++i) {
            std::wstring names[] = { L"查看系统信息", L"添加或删除程序", L"更改一个设置" };
            std::wstring other[] = { L"我的文档", L"我的网络位置", L"控制面板" };
            std::wstring det[]   = { L"我的电脑", L"系统文件夹" };
            const std::wstring* arr = (title == L"系统任务") ? names : ((title == L"其他位置") ? other : det);
            int cnt = (title == L"系统任务") ? 3 : ((title == L"其他位置") ? 3 : 2);
            if ((int)i >= cnt) break;
            DrawIcon(g, IC_FOLDER, RectF(bl.X + PF(10), (REAL)ly - PF(2), PF(14), PF(14)));
            Txt(g, arr[i], fUI, COL_LINK, RectF(bl.X + PF(28), (REAL)ly - PF(4), bl.Width - PF(34), PF(18)), 0, 1);
            ly += P(20);
        }
    };
    paneBlock(PF(10), PF(108), L"系统任务", C(190, 90, 20), { 0,1,2 });
    paneBlock(PF(126), PF(108), L"其他位置", C(70, 110, 30), { 0,1,2 });
    paneBlock(PF(242), PF(84), L"详细信息", C(30, 80, 160), { 0,1 });

    // 右侧内容
    RECT bodyR = L.body;
    FillRect(g, RectF((REAL)bodyR.left + P(188), (REAL)bodyR.top, (REAL)(bodyR.right - bodyR.left - P(188)), (REAL)(bodyR.bottom - bodyR.top)), C(255, 255, 255));

    std::vector<ExGroup> groups = ExplorerGroups(w);
    if (groups.empty()) {
        Txt(g, L"此文件夹为空。", fUI, C(120, 120, 120),
            RectF((REAL)bodyR.left + P(200), (REAL)bodyR.top + P(20), (REAL)(bodyR.right - bodyR.left - P(220)), PF(24)), 0, 0);
        Txt(g, L"（双击窗口标题栏可最大化，拖动标题栏可移动）", fSmall, C(150, 150, 150),
            RectF((REAL)bodyR.left + P(200), (REAL)bodyR.top + P(44), (REAL)(bodyR.right - bodyR.left - P(220)), PF(20)), 0, 0);
    }
    int headerY = bodyR.top + P(10);
    for (auto& grp : groups) {
        Txt(g, grp.title, fUIB, C(10, 60, 150),
            RectF((REAL)bodyR.left + P(200), (REAL)headerY, (REAL)(bodyR.right - bodyR.left - P(220)), (REAL)P(20)), 0, 1);
        Pen hline(C(200, 210, 230), 1);
        g.DrawLine(&hline, PointF((REAL)bodyR.left + P(200), (REAL)headerY + P(20)),
                   PointF((REAL)bodyR.right - P(14), (REAL)headerY + P(20)));
        for (auto& it : grp.items) {
            bool hov = InRect(g_mx, g_my, it.rc) && g_hover.kind == 14 && g_hover.a == w.id;
            if (hov) {
                FillRound(g, RectF((REAL)it.rc.left, (REAL)it.rc.top, (REAL)(it.rc.right - it.rc.left), (REAL)(it.rc.bottom - it.rc.top)), P(3), C(228, 236, 250));
                StrokeRound(g, RectF((REAL)it.rc.left, (REAL)it.rc.top, (REAL)(it.rc.right - it.rc.left), (REAL)(it.rc.bottom - it.rc.top)), P(3), C(150, 180, 225), 1);
            }
            DrawIcon(g, it.icon, RectF((REAL)it.rc.left + P(4), (REAL)(it.rc.top + (it.rc.bottom - it.rc.top - P(34)) / 2), (REAL)P(34), (REAL)P(34)));
            Txt(g, it.name, fUI, C(20, 20, 20),
                RectF((REAL)it.rc.left + P(44), (REAL)it.rc.top, (REAL)(it.rc.right - it.rc.left - P(48)), (REAL)(it.rc.bottom - it.rc.top)), 0, 1, true);
            if (!it.info.empty())
                Txt(g, it.info, fSmall, C(110, 110, 110),
                    RectF((REAL)it.rc.left + P(44), (REAL)(it.rc.top + P(30)), (REAL)(it.rc.right - it.rc.left - P(48)), (REAL)P(18)), 0, 1, true);
        }
        headerY += P(26) + P(56) + P(12);
    }

    // 状态栏
    RectF sb((REAL)L.status.left, (REAL)L.status.top, (REAL)(L.status.right - L.status.left), (REAL)(L.status.bottom - L.status.top));
    GradV(g, sb, { {0,C(232,239,250)},{1,C(200,215,242)} });
    Pen sbt(C(170, 180, 200), 1);
    g.DrawLine(&sbt, PointF(sb.X, sb.Y), PointF(sb.X + sb.Width, sb.Y));
    int objCount = 0;
    for (auto& grp : groups) objCount += (int)grp.items.size();
    Txt(g, std::to_wstring(objCount) + L" 个对象", fSmall, C(30, 50, 90),
        RectF(sb.X + PF(8), sb.Y, PF(120), sb.Height), 0, 1);
}

// ================= 扫雷 =================
static RECT MinesBoardRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    int cell = P(20);
    int bw = w.cols * cell + P(8);
    int bh = w.rows * cell + P(8);
    int x = c.left + (c.right - c.left - bw) / 2;
    int y = c.top + P(42);
    return MkRect(x, y, bw, bh);
}
static RECT MinesCellRc(const XpWindow& w, int r, int c) {
    RECT b = MinesBoardRect(w);
    int cell = P(20);
    return MkRect(b.left + P(4) + c * cell, b.top + P(4) + r * cell, cell, cell);
}
static RECT MinesFaceRc(const XpWindow& w) {
    RECT c = ContentRect(w);
    int sz = P(28);
    return MkRect(c.left + (c.right - c.left) / 2 - sz / 2, c.top + P(9), sz, sz);
}

static void StartMines(XpWindow& w) {
    memset(w.isMine, 0, sizeof(w.isMine));
    memset(w.num, 0, sizeof(w.num));
    memset(w.cst, 0, sizeof(w.cst));
    w.flags = 0; w.started = false; w.dead = false; w.won = false;
    w.t0 = 0; w.elapsed = 0; w.msHover = -1;
}
static void PlaceMines(XpWindow& w, int sr, int sc) {
    int placed = 0, tries = 0;
    while (placed < w.nMines && tries < 20000) {
        ++tries;
        int r = rand() % w.rows, c = rand() % w.cols;
        if ((abs(r - sr) <= 1 && abs(c - sc) <= 1)) continue;
        if (w.isMine[r][c]) continue;
        w.isMine[r][c] = true; ++placed;
    }
    for (int r = 0; r < w.rows; ++r)
        for (int c = 0; c < w.cols; ++c) {
            int n = 0;
            for (int dr = -1; dr <= 1; ++dr) for (int dc = -1; dc <= 1; ++dc) {
                int nr = r + dr, nc = c + dc;
                if (nr < 0 || nc < 0 || nr >= w.rows || nc >= w.cols || (dr == 0 && dc == 0)) continue;
                if (w.isMine[nr][nc]) ++n;
            }
            w.num[r][c] = n;
        }
}
static void RevealCell(XpWindow& w, int r, int c) {
    if (r < 0 || c < 0 || r >= w.rows || c >= w.cols) return;
    if (w.cst[r][c] != 0 && w.cst[r][c] != 3) return;
    w.cst[r][c] = 1;
    if (w.num[r][c] != 0) return;
    for (int dr = -1; dr <= 1; ++dr) for (int dc = -1; dc <= 1; ++dc) {
        if (dr == 0 && dc == 0) continue;
        int nr = r + dr, nc = c + dc;
        if (nr < 0 || nc < 0 || nr >= w.rows || nc >= w.cols) continue;
        if (w.cst[nr][nc] == 0) RevealCell(w, nr, nc);
    }
}
static void CheckMinesWin(XpWindow& w) {
    if (w.dead) return;
    int opened = 0;
    for (int r = 0; r < w.rows; ++r) for (int c = 0; c < w.cols; ++c)
        if (w.cst[r][c] == 1) ++opened;
    if (opened == w.rows * w.cols - w.nMines) {
        w.won = true;
        for (int r = 0; r < w.rows; ++r) for (int c = 0; c < w.cols; ++c)
            if (w.isMine[r][c]) w.cst[r][c] = 2;
        w.flags = w.nMines;
    }
}
static void MinesClick(XpWindow& w, int r, int c, bool right) {
    if (r < 0 || c < 0 || r >= w.rows || c >= w.cols) return;
    if (w.dead || w.won) return;
    if (!w.started) { PlaceMines(w, r, c); w.started = true; w.t0 = (int)GetTickCount(); }
    if (right) {
        if (w.cst[r][c] == 1) return;
        int st = w.cst[r][c];
        w.cst[r][c] = (st == 0) ? 2 : ((st == 2) ? 3 : 0);
        w.flags = 0;
        for (int i = 0; i < w.rows; ++i) for (int j = 0; j < w.cols; ++j) if (w.cst[i][j] == 2) ++w.flags;
        CheckMinesWin(w);
        return;
    }
    if (w.cst[r][c] == 2 || w.cst[r][c] == 3) return;
    if (w.isMine[r][c]) {
        w.dead = true; w.cst[r][c] = 1;
        for (int i = 0; i < w.rows; ++i) for (int j = 0; j < w.cols; ++j)
            if (w.isMine[i][j]) w.cst[i][j] = 1;
        return;
    }
    RevealCell(w, r, c);
    CheckMinesWin(w);
}
static void DrawLedDigit(Graphics& g, const RectF& r, int d) {
    // 七段数码管
    static const int seg[10] = {
        0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F
    };
    int m = seg[d % 10];
    float w = r.Width, h = r.Height, t = (std::max)(1.0f, w * 0.14f);
    SolidBrush on(C(255, 40, 30));
    auto H = [&](float x, float y, float ww) { g.FillRectangle(&on, RectF(x, y, ww, t)); };
    auto V = [&](float x, float y, float hh) { g.FillRectangle(&on, RectF(x, y, t, hh)); };
    if (m & 1) H(r.X + w * 0.12f, r.Y, w * 0.76f);
    if (m & 2) V(r.X + w - t, r.Y + h * 0.06f, h * 0.38f);
    if (m & 4) V(r.X + w - t, r.Y + h * 0.56f, h * 0.38f);
    if (m & 8) H(r.X + w * 0.12f, r.Y + h - t, w * 0.76f);
    if (m & 16) V(r.X, r.Y + h * 0.56f, h * 0.38f);
    if (m & 32) V(r.X, r.Y + h * 0.06f, h * 0.38f);
    if (m & 64) H(r.X + w * 0.12f, r.Y + h * 0.5f - t / 2, w * 0.76f);
}
static void DrawLedNumber(Graphics& g, const RectF& r, int val) {
    FillRect(g, r, C(0, 0, 0));
    Pen edge(C(90, 90, 90), 1); g.DrawRectangle(&edge, r);
    int v = val;
    if (v < 0) v = 0;
    if (v > 999) v = 999;
    float dh = r.Height - PF(6), dw = r.Width / 3 - PF(2);
    for (int i = 0; i < 3; ++i) {
        int d = v % 10; v /= 10;
        DrawLedDigit(g, RectF(r.X + PF(3) + (2 - i) * (r.Width / 3), r.Y + PF(3), dw, dh), d);
    }
}
static void DrawSmiley(Graphics& g, const RectF& r, int state) {
    LinearGradientBrush lb(r, C(255, 245, 150), C(245, 190, 40), LinearGradientModeVertical);
    g.FillEllipse(&lb, r);
    Pen ring(C(190, 140, 20), 0.9f); g.DrawEllipse(&ring, r);
    Pen black(C(30, 30, 30), P(1.6f));
    float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
    if (state == 1) {
        g.DrawLine(&black, PointF(cx - PF(6), cy - PF(6)), PointF(cx - PF(2), cy - PF(2)));
        g.DrawLine(&black, PointF(cx - PF(2), cy - PF(6)), PointF(cx - PF(6), cy - PF(2)));
        g.DrawLine(&black, PointF(cx + PF(2), cy - PF(6)), PointF(cx + PF(6), cy - PF(2)));
        g.DrawLine(&black, PointF(cx + PF(6), cy - PF(6)), PointF(cx + PF(2), cy - PF(2)));
        g.DrawLine(&black, PointF(cx - PF(6), cy + PF(5)), PointF(cx + PF(6), cy + PF(5)));
    } else if (state == 2) {
        SolidBrush sunglasses(C(20, 20, 20));
        g.FillRectangle(&sunglasses, RectF(cx - PF(8), cy - PF(6), PF(16), PF(3)));
        g.FillRectangle(&sunglasses, RectF(cx - PF(7), cy - PF(3), PF(5), PF(4)));
        g.FillRectangle(&sunglasses, RectF(cx + PF(2), cy - PF(3), PF(5), PF(4)));
        g.DrawArc(&black, RectF(cx - PF(7), cy + PF(1), PF(14), PF(6)), 0, 180);
    } else {
        SolidBrush eyes(C(30, 30, 30));
        g.FillEllipse(&eyes, RectF(cx - PF(6), cy - PF(6), PF(3), PF(3)));
        g.FillEllipse(&eyes, RectF(cx + PF(3), cy - PF(6), PF(3), PF(3)));
        g.DrawArc(&black, RectF(cx - PF(7), cy - PF(1), PF(14), PF(9)), 10, 160);
    }
}
static void DrawMines(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    FillRect(g, RectF((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top)), C(236, 233, 216));
    // 顶部信息面板
    RectF top((REAL)c.left + PF(6), (REAL)c.top + PF(6), (REAL)(c.right - c.left) - PF(12), (REAL)PF(32));
    FillRect(g, top, C(192, 192, 192));
    Pen tl(C(128, 128, 128), 1), br(C(255, 255, 255), 1);
    g.DrawLine(&tl, PointF(top.X, top.Y), PointF(top.X + top.Width, top.Y));
    g.DrawLine(&tl, PointF(top.X, top.Y), PointF(top.X, top.Y + top.Height));
    g.DrawLine(&br, PointF(top.X, top.Y + top.Height), PointF(top.X + top.Width, top.Y + top.Height));
    g.DrawLine(&br, PointF(top.X + top.Width, top.Y), PointF(top.X + top.Width, top.Y + top.Height));
    // 数字
    int remain = w.nMines - w.flags;
    RectF led1(top.X + PF(8), top.Y + PF(8), PF(40), PF(20));
    DrawLedNumber(g, led1, remain);
    int secs = w.elapsed;
    if (w.started && !w.dead && !w.won) secs = (int)((GetTickCount() - w.t0) / 1000);
    if (secs > 999) secs = 999;
    RectF led2(top.X + top.Width - PF(48), top.Y + PF(8), PF(40), PF(20));
    DrawLedNumber(g, led2, secs);
    // 笑脸
    RECT fr = MinesFaceRc(w);
    int state = w.dead ? 1 : (w.won ? 2 : 0);
    DrawSmiley(g, RectF((REAL)fr.left, (REAL)fr.top, (REAL)(fr.right - fr.left), (REAL)(fr.bottom - fr.top)), state);

    // 棋盘
    RECT b = MinesBoardRect(w);
    FillRect(g, RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), C(192, 192, 192));
    Pen bl(C(255, 255, 255), P(1.5f)), bd(C(128, 128, 128), P(1.5f));
    g.DrawLine(&bl, PointF((REAL)b.left, (REAL)b.top), PointF((REAL)b.right, (REAL)b.top));
    g.DrawLine(&bl, PointF((REAL)b.left, (REAL)b.top), PointF((REAL)b.left, (REAL)b.bottom));
    g.DrawLine(&bd, PointF((REAL)b.left, (REAL)b.bottom), PointF((REAL)b.right, (REAL)b.bottom));
    g.DrawLine(&bd, PointF((REAL)b.right, (REAL)b.top), PointF((REAL)b.right, (REAL)b.bottom));

    int cell = P(20);
    for (int r = 0; r < w.rows; ++r) {
        for (int cc = 0; cc < w.cols; ++cc) {
            RECT cr = MinesCellRc(w, r, cc);
            RectF rf((REAL)cr.left, (REAL)cr.top, (REAL)(cr.right - cr.left), (REAL)(cr.bottom - cr.top));
            int st = w.cst[r][cc];
            bool open = (st == 1);
            if (!open) {
                FillRect(g, rf, C(192, 192, 192));
                Pen lt(C(255, 255, 255), P(1.6f)), dk(C(128, 128, 128), P(1.6f));
                g.DrawLine(&lt, PointF(rf.X, rf.Y), PointF(rf.X + rf.Width - 1, rf.Y));
                g.DrawLine(&lt, PointF(rf.X, rf.Y), PointF(rf.X, rf.Y + rf.Height - 1));
                g.DrawLine(&dk, PointF(rf.X, rf.Y + rf.Height - 1), PointF(rf.X + rf.Width - 1, rf.Y + rf.Height - 1));
                g.DrawLine(&dk, PointF(rf.X + rf.Width - 1, rf.Y), PointF(rf.X + rf.Width - 1, rf.Y + rf.Height - 1));
            } else {
                FillRect(g, rf, C(192, 192, 192));
                Pen gline(C(160, 160, 160), 1);
                g.DrawRectangle(&gline, rf);
            }
            bool hovered = (g_hover.kind == 15 && g_hover.a == w.id && g_hover.b == r * w.cols + cc);
            if (hovered && !open && !w.dead) {
                Pen hp(C(90, 120, 180), P(1.2f));
                g.DrawRectangle(&hp, RectF(rf.X + 1, rf.Y + 1, rf.Width - 2, rf.Height - 2));
            }
            if (open && w.isMine[r][cc]) {
                if (w.dead && r == 0 && cc == 0) FillRect(g, rf, C(220, 60, 50));
                SolidBrush bomb(C(20, 20, 20));
                g.FillEllipse(&bomb, RectF(rf.X + PF(5), rf.Y + PF(5), rf.Width - PF(10), rf.Height - PF(10)));
                SolidBrush hl(C(255, 255, 255, 180));
                g.FillEllipse(&hl, RectF(rf.X + PF(7), rf.Y + PF(7), PF(3), PF(3)));
            } else if (open && w.num[r][cc] > 0) {
                Color col[] = { C(0,0,0),C(0,0,255),C(0,128,0),C(255,0,0),C(0,0,128),
                                C(128,0,0),C(0,128,128),C(0,0,0),C(100,100,100) };
                Txt(g, std::to_wstring(w.num[r][cc]), fUIB, col[w.num[r][cc]],
                    RectF(rf.X, rf.Y + PF(1), rf.Width, rf.Height), 1, 1);
            } else if (st == 2 || (w.won && w.isMine[r][cc])) {
                Pen pole(C(60, 30, 20), P(1.2f));
                g.DrawLine(&pole, PointF(rf.X + PF(11), rf.Y + PF(4)), PointF(rf.X + PF(11), rf.Y + PF(15)));
                PointF fp[3] = { PointF(rf.X + PF(11), rf.Y + PF(4)), PointF(rf.X + PF(17), rf.Y + PF(7)), PointF(rf.X + PF(11), rf.Y + PF(10)) };
                GraphicsPath path; path.AddPolygon(fp, 3);
                SolidBrush fb(C(220, 30, 30)); g.FillPath(&fb, &path);
                FillRect(g, RectF(rf.X + PF(7), rf.Y + PF(15), PF(9), PF(3)), C(60, 30, 20));
            } else if (st == 3) {
                Txt(g, L"?", fUIB, C(20, 20, 60), RectF(rf.X, rf.Y, rf.Width, rf.Height), 1, 1);
            }
        }
    }
    // 提示
    Txt(g, w.won ? L"你赢了！再点笑脸重来。" : (w.dead ? L"踩雷了，点笑脸重来。" : L"左键翻开 / 右键插旗"),
        fSmall, C(90, 80, 60), RectF((REAL)c.left, (REAL)(b.bottom + P(6)), (REAL)(c.right - c.left), (REAL)P(16)), 1, 0);
}

// ================= 对话框 =================
static RECT AboutOkRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.right - P(88), c.bottom - P(34), P(76), P(24));
}
static RECT RunBtnRect(const XpWindow& w, int idx) {
    RECT c = ContentRect(w);
    return MkRect(c.right - P(252) + idx * (P(80)), c.bottom - P(34), P(74), P(24));
}
static void DrawXpButton(Graphics& g, const RECT& r, const std::wstring& label, bool hover, bool pressed, bool def) {
    RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    if (hover) GradV(g, rr, { {0,C(248,252,255)},{1,C(196,216,244)} });
    else if (pressed) GradV(g, rr, { {0,C(190,205,230)},{1,C(214,226,245)} });
    else GradV(g, rr, { {0,C(252,252,250)},{1,C(226,224,216)} });
    StrokeRound(g, rr, P(3), hover ? C(70, 120, 200) : (def ? C(60, 100, 180) : C(120, 118, 108)), 1);
    if (def) StrokeRound(g, RectF(rr.X + 1, rr.Y + 1, rr.Width - 2, rr.Height - 2), P(2), C(255, 255, 255, 180), 1);
    Txt(g, label, fUI, C(20, 20, 20), rr, 1, 1);
}

static void DrawAbout(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    FillRect(g, RectF((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top)), C(255, 255, 255));
    DrawFlag(g, RectF((REAL)c.left + P(24), (REAL)c.top + P(20), P(64), P(46)));
    Txt(g, L"Microsoft Windows XP", fBig, C(10, 40, 120),
        RectF((REAL)c.left + P(104), (REAL)c.top + P(16), (REAL)(c.right - c.left - P(120)), P(30)), 0, 0);
    Txt(g, L"Professional", fUI, C(60, 60, 60),
        RectF((REAL)c.left + P(108), (REAL)c.top + P(48), P(240), P(18)), 0, 0);
    Txt(g, L"版本 2002  Service Pack 3", fUI, C(80, 80, 80),
        RectF((REAL)c.left + P(108), (REAL)c.top + P(68), P(260), P(18)), 0, 0);
    Pen line(C(180, 180, 180), 1);
    g.DrawLine(&line, PointF((REAL)c.left + P(20), (REAL)c.top + P(100)), PointF((REAL)c.right - P(20), (REAL)c.top + P(100)));
    Txt(g, L"版权所有 (C) 1985-2001 Microsoft Corporation", fUI, C(60, 60, 60),
        RectF((REAL)c.left + P(24), (REAL)c.top + P(110), (REAL)(c.right - c.left - P(48)), P(18)), 0, 0);
    Txt(g, L"本产品已授权给：", fUI, C(60, 60, 60),
        RectF((REAL)c.left + P(24), (REAL)c.top + P(132), (REAL)(c.right - c.left - P(48)), P(18)), 0, 0);
    Txt(g, L"Administrator", fUIB, C(20, 20, 20),
        RectF((REAL)c.left + P(40), (REAL)c.top + P(152), (REAL)(c.right - c.left - P(64)), P(18)), 0, 0);
    Txt(g, L"物理内存：512 MB", fUI, C(90, 90, 90),
        RectF((REAL)c.left + P(24), (REAL)c.top + P(176), (REAL)(c.right - c.left - P(48)), P(18)), 0, 0);
    DrawXpButton(g, AboutOkRect(w), L"确定", g_hover.kind == 16 && g_hover.a == w.id && g_hover.b == 0, false, true);
}

static void DrawRun(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    FillRect(g, RectF((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top)), C(236, 233, 216));
    DrawIcon(g, IC_RUN, RectF((REAL)c.left + P(16), (REAL)c.top + P(14), P(34), P(34)));
    Txt(g, L"请键入程序、文件夹、文档或 Internet 资源的名称，Windows 将为您打开它。", fUI, C(30, 30, 30),
        RectF((REAL)c.left + P(58), (REAL)c.top + P(12), (REAL)(c.right - c.left - P(74)), P(46)), 0, 0, false, true);
    Txt(g, L"打开：", fUI, C(30, 30, 30), RectF((REAL)c.left + P(16), (REAL)c.top + P(64), P(50), P(18)), 0, 1);
    RECT er = MkRect(c.left + P(62), c.top + P(62), c.right - c.left - P(78), P(24));
    FillRect(g, RectF((REAL)er.left, (REAL)er.top, (REAL)(er.right - er.left), (REAL)(er.bottom - er.top)), C(255, 255, 255));
    Pen erEdge(C(120, 130, 150), 1); g.DrawRectangle(&erEdge, RectF((REAL)er.left, (REAL)er.top, (REAL)(er.right - er.left) - 1, (REAL)(er.bottom - er.top) - 1));
    Txt(g, w.input, fUI, C(20, 20, 20), RectF((REAL)er.left + P(4), (REAL)er.top, (REAL)(er.right - er.left - P(8)), (REAL)(er.bottom - er.top)), 0, 1);
    if (g_active == w.id && g_caretOn) {
        int cw = MeasureW(w.input, fUI) + P(1);
        int cx = ClampI(er.left + P(4) + cw, er.left + P(3), er.right - P(4));
        Pen caret(C(10, 10, 10), P(1.1f));
        g.DrawLine(&caret, PointF((REAL)cx, (REAL)er.top + P(3)), PointF((REAL)cx, (REAL)er.bottom - P(3)));
    }
    DrawXpButton(g, RunBtnRect(w, 0), L"确定", g_hover.kind == 17 && g_hover.a == w.id && g_hover.b == 0, false, true);
    DrawXpButton(g, RunBtnRect(w, 1), L"取消", g_hover.kind == 17 && g_hover.a == w.id && g_hover.b == 1, false, false);
    DrawXpButton(g, RunBtnRect(w, 2), L"浏览...", g_hover.kind == 17 && g_hover.a == w.id && g_hover.b == 2, false, false);
}

static RECT ShutdownCircleRect(const XpWindow& w, int idx) {
    RECT c = ContentRect(w);
    int d = P(58);
    int gap = P(34);
    int total = d * 3 + gap * 2;
    int x = c.left + (c.right - c.left - total) / 2;
    int y = c.top + P(66);
    return MkRect(x + idx * (d + gap), y, d, d);
}
static RECT ShutdownCancelRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.right - P(88), c.bottom - P(34), P(74), P(24));
}
static void DrawShutdownDialog(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    RectF cr((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top));
    GradV(g, cr, { {0,C(96,140,225)},{0.5f,C(48,88,180)},{1,C(24,52,130)} });
    Txt(g, L"您希望计算机做什么？", fUI, C(255, 255, 255),
        RectF(cr.X + PF(20), cr.Y + PF(16), cr.Width - PF(40), PF(22)), 0, 1);
    const wchar_t* labels[3] = { L"待机", L"关闭", L"重新启动" };
    Color cols[3] = { C(232,160,40), C(200,60,45), C(80,165,70) };
    for (int i = 0; i < 3; ++i) {
        RECT r = ShutdownCircleRect(w, i);
        RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
        bool hov = g_hover.kind == 18 && g_hover.a == w.id && g_hover.b == i;
        if (hov) {
            SolidBrush gl(C(255, 255, 255, 40));
            g.FillEllipse(&gl, RectF(rr.X - PF(3), rr.Y - PF(3), rr.Width + PF(6), rr.Height + PF(6)));
        }
        LinearGradientBrush lb(rr, C((BYTE)(int)fminf(255, cols[i].GetR() + 40), (BYTE)(int)fminf(255, cols[i].GetG() + 40), (BYTE)(int)fminf(255, cols[i].GetB() + 40)),
            cols[i], LinearGradientModeVertical);
        g.FillEllipse(&lb, rr);
        Pen ring(C(255, 255, 255, 170), P(1.2f)); g.DrawEllipse(&ring, rr);
        if (i == 0) {
            Pen moon(C(255, 255, 255), P(2.0f));
            g.DrawArc(&moon, RectF(rr.X + PF(14), rr.Y + PF(14), PF(26), PF(26)), 80, 230);
        } else if (i == 1) {
            Pen pw(C(255, 255, 255), P(2.4f));
            g.DrawArc(&pw, RectF(rr.X + PF(17), rr.Y + PF(15), PF(22), PF(24)), 130, 290);
            g.DrawLine(&pw, PointF(rr.X + PF(28), rr.Y + PF(12)), PointF(rr.X + PF(28), rr.Y + PF(27)));
        } else {
            Pen rs(C(255, 255, 255), P(2.2f));
            g.DrawArc(&rs, RectF(rr.X + PF(16), rr.Y + PF(16), PF(24), PF(24)), 300, 250);
            g.DrawLine(&rs, PointF(rr.X + PF(34), rr.Y + PF(14)), PointF(rr.X + PF(40), rr.Y + PF(22)));
            g.DrawLine(&rs, PointF(rr.X + PF(32), rr.Y + PF(20)), PointF(rr.X + PF(40), rr.Y + PF(22)));
        }
        Txt(g, labels[i], fUIB, C(255, 255, 255),
            RectF(rr.X - PF(20), rr.Y + rr.Height + PF(6), rr.Width + PF(40), PF(20)), 1, 0);
    }
    Txt(g, L"（关闭后计算机就关机了）", fSmall, C(210, 225, 250),
        RectF(cr.X + PF(10), cr.Y + cr.Height - PF(58), cr.Width - PF(20), PF(18)), 1, 0);
    DrawXpButton(g, ShutdownCancelRect(w), L"取消", g_hover.kind == 18 && g_hover.a == w.id && g_hover.b == 3, false, false);
}

// ================= 命令提示符 / Windows PowerShell =================
static void DrawConsole(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    bool ps = (w.app == APP_POWERSHELL);
    FillRect(g, RectF((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top)),
             ps ? C(12, 16, 40) : C(8, 8, 8));
    int sbw = P(16);
    RECT sb{ c.right - sbw, c.top, c.right, c.bottom };
    FillRect(g, RectF((REAL)sb.left, (REAL)sb.top, (REAL)sbw, (REAL)(sb.bottom - sb.top)), C(212, 208, 200));
    {
        Pen dk(C(128, 128, 128), 1.0f), lt(C(255, 255, 255), 1.0f);
        g.DrawLine(&dk, PointF((REAL)sb.left, (REAL)sb.top), PointF((REAL)sb.left, (REAL)sb.bottom));
        g.DrawLine(&lt, PointF((REAL)sb.left + 1, (REAL)sb.top), PointF((REAL)sb.left + 1, (REAL)sb.bottom));
        PointF upP[3] = { PointF((REAL)(sb.left + 5), (REAL)(sb.top + 6)),
                          PointF((REAL)(sb.right - 5), (REAL)(sb.top + 6)),
                          PointF((REAL)(sb.left + sbw / 2), (REAL)(sb.top + 12)) };
        PointF dnP[3] = { PointF((REAL)(sb.left + 5), (REAL)(sb.bottom - 6)),
                          PointF((REAL)(sb.right - 5), (REAL)(sb.bottom - 6)),
                          PointF((REAL)(sb.left + sbw / 2), (REAL)(sb.bottom - 12)) };
        SolidBrush blk(C(60, 60, 60));
        g.FillPolygon(&blk, upP, 3);
        g.FillPolygon(&blk, dnP, 3);
        int trackTop = sb.top + P(16), trackBottom = sb.bottom - P(16);
        int trackH = trackBottom - trackTop;
        int thumbH = (std::max)(P(20), trackH / 3);
        RECT th{ sb.left + 2, trackTop + P(2), sb.right - 2, trackTop + P(2) + thumbH };
        FillRect(g, RectF((REAL)th.left, (REAL)th.top, (REAL)(th.right - th.left), (REAL)(th.bottom - th.top)), C(212, 208, 200));
        Pen thl(C(255, 255, 255), 1.0f), thd(C(128, 128, 128), 1.0f);
        g.DrawLine(&thl, PointF((REAL)th.left, (REAL)th.top), PointF((REAL)th.right, (REAL)th.top));
        g.DrawLine(&thl, PointF((REAL)th.left, (REAL)th.top), PointF((REAL)th.left, (REAL)th.bottom));
        g.DrawLine(&thd, PointF((REAL)th.left, (REAL)th.bottom), PointF((REAL)th.right, (REAL)th.bottom));
        g.DrawLine(&thd, PointF((REAL)th.right, (REAL)th.top), PointF((REAL)th.right, (REAL)th.bottom));
    }
    int textRight = c.right - sbw;
    int lh = MonoLineH();
    int rowMax = (std::max)(1, (int)((c.bottom - c.top - P(6)) / lh));
    std::vector<std::wstring> disp = w.conLines;
    std::wstring cur = ConsolePrompt(w) + w.conInput;
    disp.push_back(cur);
    int start = (std::max)(0, (int)disp.size() - rowMax);
    for (int i = start; i < (int)disp.size(); ++i) {
        RectF rf((REAL)(c.left + P(6)), (REAL)(c.top + P(4) + (i - start) * lh),
                 (REAL)(textRight - c.left - P(10)), (REAL)lh);
        Txt(g, disp[i], fMono, C(224, 224, 224), rf, 0, 0, false, false);
    }
    if (g_active == w.id && g_caretOn) {
        int x = c.left + P(6) + MeasureW(cur, fMono) + P(1);
        int y = c.top + P(4) + ((int)disp.size() - 1 - start) * lh;
        SolidBrush b(C(224, 224, 224));
        g.FillRectangle(&b, RectF((REAL)x, (REAL)(y + P(1)), PF(2), (REAL)(lh - P(2))));
        ImeCaretAt(x + P(2), y + lh);
    }
}

// ================= QQ2004（复古版） =================
struct QQFriend { const wchar_t* name; const wchar_t* avatar; bool online; };
static const QQFriend QQ_LIST[9] = {
    { L"紫色风铃",   L"qq_a5", true  },
    { L"月下伊人",   L"qq_a1", true  },
    { L"开心果",     L"qq_a2", true  },
    { L"淡淡茶香",   L"qq_a4", false },
    { L"半糖主义",   L"qq_a1", true  },
    { L"孤独的狼",   L"qq_a3", true  },
    { L"风中的承诺", L"qq_a2", false },
    { L"踏雪寻梅",   L"qq_a5", true  },
    { L"路人甲",     L"qq_a3", true  },
};
static const int QQ_FRIEND_COUNT = 8;
static const int QQ_STRANGER_IDX = 8;

static RECT QQHeadRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left, c.top, c.right - c.left, P(78));
}
static RECT QQRowRect(const XpWindow& w, int i) {
    RECT c = ContentRect(w);
    int x = c.left + P(4), wid = c.right - c.left - P(8);
    int y = c.top + P(82);
    int hdr = P(20), rh = P(30);
    if (i == 0) return MkRect(x, y, wid, hdr);
    if (i >= 1 && i <= QQ_FRIEND_COUNT)
        return MkRect(x, y + hdr + (i - 1) * rh, wid, rh);
    int y2 = y + hdr + QQ_FRIEND_COUNT * rh + P(4);
    if (i == QQ_FRIEND_COUNT + 1) return MkRect(x, y2, wid, hdr);
    if (i == QQ_FRIEND_COUNT + 2) return MkRect(x, y2 + hdr, wid, rh);
    return MkRect(x, y2 + hdr + rh + P(4), wid, hdr);
}static RECT QQToolRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(2), c.bottom - P(34), c.right - c.left - P(4), P(32));
}
static void DrawQQ(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    // 蓝色渐变外框
    RectF full((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top));
    GradV(g, full, { {0,C(126,170,232)},{0.25f,C(96,146,220)},{1,C(58,104,186)} });
    // 头部
    RECT hd = QQHeadRect(w);
    RectF hr((REAL)hd.left, (REAL)hd.top, (REAL)(hd.right - hd.left), (REAL)(hd.bottom - hd.top));
    GradV(g, hr, { {0,C(176,206,246)},{1,C(120,164,228)} });
    DrawPng(g, L"qq", RectF((REAL)(hd.left + P(8)), (REAL)(hd.top + P(8)), P(54), P(54)));
    Txt(g, L"80000805", fUI, C(20, 40, 80), RectF((REAL)(hd.left + P(70)), (REAL)(hd.top + P(10)), P(120), P(18)), 0, 0);
    Txt(g, L"Administrator", fSmall, C(40, 60, 100), RectF((REAL)(hd.left + P(70)), (REAL)(hd.top + P(28)), P(120), P(16)), 0, 0);
    Txt(g, L"(在线)", fSmall, C(255, 255, 255), RectF((REAL)(hd.left + P(70)), (REAL)(hd.top + P(46)), P(90), P(16)), 0, 0);
    // 好友列表底
    RECT listTop = QQRowRect(w, 0);
    RECT listBot = QQToolRect(w);
    FillRect(g, RectF((REAL)listTop.left, (REAL)listTop.top, (REAL)(listTop.right - listTop.left),
        (REAL)(listBot.top - listTop.top - P(4))), C(255, 255, 255));
    // 分组 1
    RECT r0 = QQRowRect(w, 0);
    FillRect(g, RectF((REAL)r0.left, (REAL)r0.top, (REAL)(r0.right - r0.left), (REAL)(r0.bottom - r0.top)), C(224, 234, 250));
    Txt(g, L"▼ 我的好友 (8/8)", fSmall, C(20, 40, 90),
        RectF((REAL)(r0.left + P(4)), (REAL)r0.top, (REAL)(r0.right - r0.left - P(8)), (REAL)(r0.bottom - r0.top)), 0, 0);
    for (int i = 1; i <= QQ_FRIEND_COUNT; ++i) {
        RECT rr = QQRowRect(w, i);
        int fi = i - 1;
        if (g_hover.kind == 19 && g_hover.a == w.id && g_hover.b == i)
            FillRect(g, RectF((REAL)rr.left, (REAL)rr.top, (REAL)(rr.right - rr.left), (REAL)(rr.bottom - rr.top)), C(210, 226, 250));
        RECT av = MkRect(rr.left + P(4), rr.top + P(4), P(22), P(22));
        FillRect(g, RectF((REAL)av.left - 1, (REAL)av.top - 1, (REAL)(av.right - av.left + 2), (REAL)(av.bottom - av.top + 2)), C(120, 150, 200));
        DrawPng(g, QQ_LIST[fi].avatar, RectF((REAL)av.left, (REAL)av.top, P(22), P(22)));
        Txt(g, QQ_LIST[fi].name, fSmall, QQ_LIST[fi].online ? C(20, 20, 20) : C(130, 130, 130),
            RectF((REAL)(rr.left + P(32)), (REAL)(rr.top + P(2)), (REAL)(rr.right - rr.left - P(54)), P(16)), 0, 0);
        Txt(g, QQ_LIST[fi].online ? L"在线" : L"离线", fSmall, QQ_LIST[fi].online ? C(60, 140, 60) : C(150, 150, 150),
            RectF((REAL)(rr.left + P(32)), (REAL)(rr.top + P(16)), P(60), P(13)), 0, 0);
    }
    // 分组 2：陌生人
    int hd2 = QQ_FRIEND_COUNT + 1;
    RECT r4 = QQRowRect(w, hd2);
    FillRect(g, RectF((REAL)r4.left, (REAL)r4.top, (REAL)(r4.right - r4.left), (REAL)(r4.bottom - r4.top)), C(232, 240, 252));
    Txt(g, L"▼ 陌生人 (1/1)", fSmall, C(20, 40, 90),
        RectF((REAL)(r4.left + P(4)), (REAL)r4.top, (REAL)(r4.right - r4.left - P(8)), (REAL)(r4.bottom - r4.top)), 0, 0);
    RECT r5 = QQRowRect(w, hd2 + 1);
    if (g_hover.kind == 19 && g_hover.a == w.id && g_hover.b == hd2 + 1)
        FillRect(g, RectF((REAL)r5.left, (REAL)r5.top, (REAL)(r5.right - r5.left), (REAL)(r5.bottom - r5.top)), C(210, 226, 250));
    RECT av2 = MkRect(r5.left + P(4), r5.top + P(4), P(22), P(22));
    FillRect(g, RectF((REAL)av2.left - 1, (REAL)av2.top - 1, (REAL)(av2.right - av2.left + 2), (REAL)(av2.bottom - av2.top + 2)), C(120, 150, 200));
    DrawPng(g, QQ_LIST[QQ_STRANGER_IDX].avatar, RectF((REAL)av2.left, (REAL)av2.top, P(22), P(22)));
    Txt(g, QQ_LIST[QQ_STRANGER_IDX].name, fSmall, C(20, 20, 20),
        RectF((REAL)(r5.left + P(32)), (REAL)(r5.top + P(2)), (REAL)(r5.right - r5.left - P(54)), P(16)), 0, 0);
    Txt(g, L"在线", fSmall, C(60, 140, 60), RectF((REAL)(r5.left + P(32)), (REAL)(r5.top + P(16)), P(60), P(13)), 0, 0);
    // 分组 3：黑名单
    RECT r6 = QQRowRect(w, hd2 + 2);
    FillRect(g, RectF((REAL)r6.left, (REAL)r6.top, (REAL)(r6.right - r6.left), (REAL)(r6.bottom - r6.top)), C(232, 240, 252));
    Txt(g, L"▼ 黑名单 (0/0)", fSmall, C(20, 40, 90),
        RectF((REAL)(r6.left + P(4)), (REAL)r6.top, (REAL)(r6.right - r6.left - P(8)), (REAL)(r6.bottom - r6.top)), 0, 0);
    // 底部工具条
    RECT tb = QQToolRect(w);
    FillRect(g, RectF((REAL)tb.left, (REAL)tb.top, (REAL)(tb.right - tb.left), (REAL)(tb.bottom - tb.top)), C(236, 233, 216));
    const wchar_t* btns[3] = { L"短信", L"菜单", L"查找" };
    for (int i = 0; i < 3; ++i) {
        RECT b = MkRect(tb.left + P(4) + i * P(56), tb.top + P(4), P(52), P(24));
        FillRect(g, RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), C(212, 208, 200));
        Pen p1(C(255, 255, 255), 1), p2(C(128, 128, 128), 1);
        g.DrawLine(&p1, PointF((REAL)b.left, (REAL)b.top), PointF((REAL)b.right - 1, (REAL)b.top));
        g.DrawLine(&p1, PointF((REAL)b.left, (REAL)b.top), PointF((REAL)b.left, (REAL)b.bottom - 1));
        g.DrawLine(&p2, PointF((REAL)b.left, (REAL)b.bottom), PointF((REAL)b.right, (REAL)b.bottom));
        g.DrawLine(&p2, PointF((REAL)b.right, (REAL)b.top), PointF((REAL)b.right, (REAL)b.bottom));
        Txt(g, btns[i], fSmall, C(20, 20, 20), RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), 1, 0);
    }
}
static RECT QQChatLogRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(6), c.top + P(34), P(400), c.bottom - c.top - P(150));
}
static RECT QQChatInputRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(6), c.bottom - P(114), P(400), P(76));
}
static RECT QQChatSendRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(300), c.bottom - P(34), P(76), P(24));
}
static RECT QQChatCloseRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(212), c.bottom - P(34), P(76), P(24));
}
static void DrawQQChat(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    RectF full((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top));
    FillRect(g, full, C(236, 233, 216));
    // 左侧聊天区
    RECT lg = QQChatLogRect(w);
    FillRect(g, RectF((REAL)lg.left, (REAL)lg.top, (REAL)(lg.right - lg.left), (REAL)(lg.bottom - lg.top)), C(255, 255, 255));
    Pen bd(C(122, 128, 138), 1); g.DrawRectangle(&bd, RectF((REAL)lg.left, (REAL)lg.top, (REAL)(lg.right - lg.left), (REAL)(lg.bottom - lg.top)));
    Txt(g, w.qqName + L" 80000805", fSmall, C(60, 60, 60), RectF((REAL)(lg.left + P(4)), (REAL)(lg.top + P(3)), (REAL)(lg.right - lg.left - P(8)), P(18)), 0, 0);
    int lh = P(18);
    int show = (lg.bottom - lg.top - P(28)) / lh;
    int st0 = (std::max)(0, (int)w.chatLines.size() - show);
    for (int i = st0; i < (int)w.chatLines.size(); ++i) {
        Txt(g, w.chatLines[i], fUI, C(20, 20, 20),
            RectF((REAL)(lg.left + P(6)), (REAL)(lg.top + P(22) + (i - st0) * lh), (REAL)(lg.right - lg.left - P(12)), (REAL)lh), 0, 0);
    }
    // 输入框
    RECT in = QQChatInputRect(w);
    FillRect(g, RectF((REAL)in.left, (REAL)in.top, (REAL)(in.right - in.left), (REAL)(in.bottom - in.top)), C(255, 255, 255));
    g.DrawRectangle(&bd, RectF((REAL)in.left, (REAL)in.top, (REAL)(in.right - in.left), (REAL)(in.bottom - in.top)));
    Txt(g, w.chatInput, fUI, C(20, 20, 20),
        RectF((REAL)(in.left + P(6)), (REAL)(in.top + P(4)), (REAL)(in.right - in.left - P(12)), (REAL)P(22)), 0, 0);
    if (w.chatInput.empty()) {
        Txt(g, L"在此输入消息，Enter 发送…", fSmall, C(150, 150, 150),
            RectF((REAL)(in.left + P(6)), (REAL)(in.top + P(4)), (REAL)(in.right - in.left - P(12)), (REAL)P(22)), 0, 0);
    } else if (g_caretOn) {
        int cw = (int)w.chatSel * P(7);
        SolidBrush cb(C(0, 0, 0));
        g.FillRectangle(&cb, RectF((REAL)(in.left + P(6) + cw), (REAL)(in.top + P(5)), 2.0f, (REAL)P(18)));
        ImeCaretAt(in.left + P(6) + cw + 2, in.top + P(24));
    }
    // 底部按钮
    RECT sb = QQChatSendRect(w), cb = QQChatCloseRect(w);
    for (int k = 0; k < 2; ++k) {
        RECT b = k == 0 ? cb : sb;
        const wchar_t* lab = k == 0 ? L"关闭(C)" : L"发送(S)";
        FillRect(g, RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), C(212, 208, 200));
        Pen p1(C(255, 255, 255), 1), p2(C(128, 128, 128), 1);
        g.DrawLine(&p1, PointF((REAL)b.left, (REAL)b.top), PointF((REAL)b.right - 1, (REAL)b.top));
        g.DrawLine(&p1, PointF((REAL)b.left, (REAL)b.top), PointF((REAL)b.left, (REAL)b.bottom - 1));
        g.DrawLine(&p2, PointF((REAL)b.left, (REAL)b.bottom), PointF((REAL)b.right, (REAL)b.bottom));
        g.DrawLine(&p2, PointF((REAL)b.right, (REAL)b.top), PointF((REAL)b.right, (REAL)b.bottom));
        Txt(g, lab, fUI, C(20, 20, 20), RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), 1, 0);
    }
    // 右侧“对方形象”面板
    RECT rp = MkRect(c.right - P(180), c.top + P(6), P(174), c.bottom - c.top - P(46));
    FillRect(g, RectF((REAL)rp.left, (REAL)rp.top, (REAL)(rp.right - rp.left), (REAL)P(22)), C(224, 234, 250));
    Txt(g, L"对方形象", fUI, C(20, 40, 90), RectF((REAL)(rp.left + P(4)), (REAL)rp.top, (REAL)(rp.right - rp.left - P(8)), (REAL)P(22)), 0, 0);
    FillRect(g, RectF((REAL)rp.left, (REAL)(rp.top + P(22)), (REAL)(rp.right - rp.left), (REAL)P(150)), C(220, 236, 252));
    {
        int ai = (w.qqAva >= 0 && w.qqAva < QQ_FRIEND_COUNT + 1) ? w.qqAva : 0;
        DrawPng(g, QQ_LIST[ai].avatar, RectF((REAL)(rp.left + P(38)), (REAL)(rp.top + P(32)), P(96), P(96)));
        Txt(g, QQ_LIST[ai].name, fSmall, C(30, 60, 110),
            RectF((REAL)rp.left, (REAL)(rp.top + P(132)), (REAL)(rp.right - rp.left), (REAL)P(16)), 1, 0);
    }
    FillRect(g, RectF((REAL)rp.left, (REAL)(rp.top + P(178)), (REAL)(rp.right - rp.left), (REAL)P(22)), C(224, 234, 250));
    Txt(g, L"腾讯服务", fUI, C(20, 40, 90), RectF((REAL)(rp.left + P(4)), (REAL)(rp.top + P(178)), (REAL)(rp.right - rp.left - P(8)), (REAL)P(22)), 0, 0);
    const wchar_t* svc[4] = { L"发送手机图铃", L"设置好友炫铃", L"发送QQ贺卡", L"给好友发邮件" };
    for (int i = 0; i < 4; ++i) {
        Txt(g, svc[i], fSmall, C(30, 60, 120),
            RectF((REAL)(rp.left + P(10)), (REAL)(rp.top + P(204) + i * P(22)), (REAL)(rp.right - rp.left - P(16)), (REAL)P(20)), 0, 0);
    }
}

// ================= QQ 登录窗（QQ2004 原版样式） =================
static int QLTabH() { return P(26); }
static int QLHeadH() { return P(92); }
static RECT QLTabRect(const XpWindow& w, int i) {
    RECT c = ContentRect(w);
    int ww = (c.right - c.left - P(16)) / 3;
    return MkRect(c.left + P(8) + i * ww, c.top + QLHeadH(), ww, QLTabH());
}
static RECT QQLoginNumRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(104), c.top + P(146), P(206), P(24));
}
static RECT QQLoginPassRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(104), c.top + P(180), P(206), P(24));
}
static RECT QQLoginModeRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(104), c.top + P(214), P(146), P(22));
}
static RECT QQLoginChkRect(const XpWindow& w, int i) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(104) + i * P(88), c.top + P(246), P(13), P(13));
}
static RECT QQLoginBtnRect(const XpWindow& w, int i) {
    RECT c = ContentRect(w);
    int y = c.bottom - P(38);
    if (i == 0) return MkRect(c.left + P(12), y, P(84), P(26));
    if (i == 1) return MkRect(c.left + P(136), y, P(84), P(26));
    if (i == 2) return MkRect(c.left + P(228), y, P(84), P(26));
    return MkRect(c.left + P(320), y, P(84), P(26));
}
static void QLDrawEdit(Graphics& g, RECT b, const std::wstring& text, bool caret, int caretPos, bool password) {
    FillRect(g, RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), C(255, 255, 255));
    Pen bd(C(122, 150, 190), 1);
    g.DrawRectangle(&bd, RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left - 1), (REAL)(b.bottom - b.top - 1)));
    std::wstring show = text;
    if (password) { show.clear(); for (size_t i = 0; i < text.size(); ++i) show += L"\u25CF"; }
    Txt(g, show, fUI, C(20, 20, 20),
        RectF((REAL)(b.left + P(5)), (REAL)(b.top + 3), (REAL)(b.right - b.left - P(10)), (REAL)(b.bottom - b.top - 6)), 0, 0);
    if (caret && g_caretOn) {
        int cw = caret * P(8);
        SolidBrush cb(C(0, 0, 0));
        g.FillRectangle(&cb, RectF((REAL)(b.left + P(5) + cw), (REAL)(b.top + P(3)), 2.0f, (REAL)(b.bottom - b.top - P(6))));
        ImeCaretAt(b.left + P(5) + cw, b.bottom);
    }
}
static void DrawQQLogin(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    int cw = c.right - c.left;
    // 顶部蓝色渐变头 + 企鹅 + QQ2004 标语
    RectF hr((REAL)c.left, (REAL)c.top, (REAL)cw, (REAL)QLHeadH());
    GradV(g, hr, { {0,C(96,158,232)},{0.45f,C(30,104,206)},{1,C(20,80,180)} });
    DrawPng(g, L"qq", RectF((REAL)(c.left + P(10)), (REAL)(c.top + P(12)), P(64), P(64)));
    Txt(g, L"QQ2004", fTitle, C(255, 255, 255),
        RectF((REAL)(c.left + P(82)), (REAL)(c.top + P(18)), (REAL)P(110), (REAL)P(26)), 0, 0);
    Txt(g, L"引爆时尚 沟通无限", fUI, C(210, 235, 255),
        RectF((REAL)(c.left + P(82)), (REAL)(c.top + P(46)), (REAL)P(200), (REAL)P(20)), 0, 0);
    Txt(g, L"www.qq.com", fSmall, C(190, 220, 255),
        RectF((REAL)(c.left + P(12)), (REAL)(c.top + P(76)), (REAL)P(90), (REAL)P(14)), 0, 0);

    // 三个选项卡
    const wchar_t* tabs[3] = { L"QQ号码", L"手机号码", L"电子邮箱" };
    for (int i = 0; i < 3; ++i) {
        RECT t = QLTabRect(w, i);
        bool on = (w.qqTab == i);
        FillRect(g, RectF((REAL)t.left, (REAL)t.top, (REAL)(t.right - t.left), (REAL)(t.bottom - t.top)),
            on ? C(255, 255, 255) : C(214, 224, 238));
        Pen pe(on ? C(120, 150, 190) : C(150, 170, 195), 1);
        g.DrawRectangle(&pe, RectF((REAL)t.left, (REAL)t.top, (REAL)(t.right - t.left - 1), (REAL)(t.bottom - t.top - 1)));
        Txt(g, tabs[i], fUI, on ? C(10, 40, 100) : C(60, 80, 110),
            RectF((REAL)t.left, (REAL)t.top, (REAL)(t.right - t.left), (REAL)(t.bottom - t.top)), 1, on);
    }
    // 表单主体背景
    FillRect(g, RectF((REAL)c.left, (REAL)(c.top + QLHeadH() + QLTabH()), (REAL)cw,
        (REAL)(c.bottom - c.top - QLHeadH() - QLTabH() - P(48))), C(240, 246, 252));

    // 标签
    const wchar_t* lab[3] = { L"QQ号码：", L"手机号码：", L"电子邮箱：" };
    Txt(g, lab[w.qqTab], fUI, C(16, 40, 80),
        RectF((REAL)(c.left + P(24)), (REAL)(c.top + P(150)), (REAL)P(78), (REAL)P(20)), 2, 0);
    Txt(g, L"QQ密码：", fUI, C(16, 40, 80),
        RectF((REAL)(c.left + P(24)), (REAL)(c.top + P(184)), (REAL)P(78), (REAL)P(20)), 2, 0);
    Txt(g, L"登录模式：", fUI, C(16, 40, 80),
        RectF((REAL)(c.left + P(24)), (REAL)(c.top + P(216)), (REAL)P(78), (REAL)P(20)), 2, 0);

    // 输入框
    RECT num = QQLoginNumRect(w), pw = QQLoginPassRect(w), md = QQLoginModeRect(w);
    QLDrawEdit(g, num, w.qqNum, w.qqField == 0, w.qqNumCaret, false);
    QLDrawEdit(g, pw, w.qqPass, w.qqField == 1, w.qqPassCaret, true);
    // 下拉箭头
    RECT ar = MkRect(md.right - P(18), md.top, P(18), md.bottom - md.top);
    FillRect(g, RectF((REAL)ar.left, (REAL)ar.top, (REAL)(ar.right - ar.left), (REAL)(ar.bottom - ar.top)), C(226, 232, 240));
    Pen ap(C(90, 110, 140), 1);
    g.DrawLine(&ap, PointF((REAL)(ar.left + 4), (REAL)(ar.top + 8)), PointF((REAL)(ar.left + 9), (REAL)(ar.top + 14)));
    g.DrawLine(&ap, PointF((REAL)(ar.left + 9), (REAL)(ar.top + 14)), PointF((REAL)(ar.left + 14), (REAL)(ar.top + 8)));
    Txt(g, L"普通模式", fUI, C(20, 20, 20),
        RectF((REAL)(md.left + P(5)), (REAL)(md.top + 2), (REAL)(md.right - md.left - P(22)), (REAL)(md.bottom - md.top - 4)), 0, 0);

    // 右侧快捷链接
    Txt(g, L"清空记录", fSmall, C(30, 70, 140), RectF((REAL)(num.right + P(8)), (REAL)(num.top + 2), (REAL)P(74), (REAL)P(20)), 0, 0);
    Txt(g, L"软键盘", fSmall, C(30, 70, 140), RectF((REAL)(pw.right + P(8)), (REAL)(pw.top + 2), (REAL)P(60), (REAL)P(20)), 0, 0);
    Txt(g, L"取回密码", fSmall, C(30, 70, 140), RectF((REAL)(md.right + P(26)), (REAL)(md.top + 2), (REAL)P(70), (REAL)P(20)), 0, 0);
    Txt(g, L"申请密码保护", fSmall, C(30, 70, 140), RectF((REAL)(md.right + P(26)), (REAL)(md.top + P(22)), (REAL)P(84), (REAL)P(18)), 0, 0);

    // 记住密码 / 隐身登录
    for (int i = 0; i < 2; ++i) {
        RECT ck = QQLoginChkRect(w, i);
        FillRect(g, RectF((REAL)ck.left, (REAL)ck.top, (REAL)(ck.right - ck.left), (REAL)(ck.bottom - ck.top)), C(255, 255, 255));
        Pen cb2(C(110, 140, 180), 1);
        g.DrawRectangle(&cb2, RectF((REAL)ck.left, (REAL)ck.top, (REAL)(ck.right - ck.left - 1), (REAL)(ck.bottom - ck.top - 1)));
        if (i == 0) {
            g.DrawLine(&cb2, PointF((REAL)(ck.left + 2), (REAL)(ck.top + 6)), PointF((REAL)(ck.left + 5), (REAL)(ck.bottom - 3)));
            g.DrawLine(&cb2, PointF((REAL)(ck.left + 5), (REAL)(ck.bottom - 3)), PointF((REAL)(ck.right - 2), (REAL)(ck.top + 2)));
        }
        Txt(g, i == 0 ? L"记住密码" : L"隐身登录", fSmall, C(30, 60, 100),
            RectF((REAL)(ck.right + P(2)), (REAL)(ck.top - 3), (REAL)P(70), (REAL)P(18)), 0, 0);
    }

    // 提示 / 错误
    if (!w.qqErr.empty()) {
        Txt(g, w.qqErr, fSmall, C(200, 40, 40),
            RectF((REAL)(c.left + P(24)), (REAL)(c.top + P(264)), (REAL)(cw - P(40)), (REAL)P(18)), 0, 0);
    } else {
        Txt(g, L"提示：密码随便输，比如 123456，就能进去。", fSmall, C(90, 110, 140),
            RectF((REAL)(c.left + P(24)), (REAL)(c.top + P(264)), (REAL)(cw - P(40)), (REAL)P(18)), 0, 0);
    }

    // 底部按钮条
    FillRect(g, RectF((REAL)c.left, (REAL)(c.bottom - P(48)), (REAL)cw, (REAL)P(48)), C(228, 236, 246));
    Pen sep(C(180, 200, 220), 1);
    g.DrawLine(&sep, PointF((REAL)c.left, (REAL)(c.bottom - P(48))), PointF((REAL)c.right, (REAL)(c.bottom - P(48))));
    const wchar_t* btns[4] = { L"网络设置", L"登 录", L"取 消", L"申请号码" };
    for (int i = 0; i < 4; ++i) {
        RECT b = QQLoginBtnRect(w, i);
        FillRect(g, RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), C(212, 220, 232));
        Pen p1(C(255, 255, 255), 1), p2(C(120, 140, 165), 1);
        g.DrawLine(&p1, PointF((REAL)b.left, (REAL)b.top), PointF((REAL)b.right - 1, (REAL)b.top));
        g.DrawLine(&p1, PointF((REAL)b.left, (REAL)b.top), PointF((REAL)b.left, (REAL)b.bottom - 1));
        g.DrawLine(&p2, PointF((REAL)b.left, (REAL)b.bottom), PointF((REAL)b.right, (REAL)b.bottom));
        g.DrawLine(&p2, PointF((REAL)b.right, (REAL)b.top), PointF((REAL)b.right, (REAL)b.bottom));
        Txt(g, btns[i], fUI, C(20, 40, 70),
            RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), 1, i == 1);
    }
}
// ================= Internet Explorer 7 =================
//  IE7 的四层结构：命令栏(后退/前进/地址/搜索/刷新/停止) → 标签栏 → 命令栏2(收藏中心/添加/页面/工具) → 页面
static RECT EdgeCmdRect(const XpWindow& w) {
    RECT c = ContentRect(w); return MkRect(c.left, c.top, c.right - c.left, P(40));
}
static RECT EdgeTabRect(const XpWindow& w) {
    RECT c = ContentRect(w); return MkRect(c.left, c.top + P(40), c.right - c.left, P(26));
}
static RECT EdgeToolRect(const XpWindow& w) {
    RECT c = ContentRect(w); return MkRect(c.left, c.top + P(66), c.right - c.left, P(28));
}
static RECT EdgePageRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left, c.top + P(94), c.right - c.left, c.bottom - c.top - P(94) - P(22));
}
static RECT EdgeStatusRect(const XpWindow& w) {
    RECT c = ContentRect(w); return MkRect(c.left, c.bottom - P(22), c.right - c.left, P(22));
}
static RECT EdgeBackRect(const XpWindow& w) {
    RECT t = EdgeCmdRect(w); return MkRect(t.left + P(6), t.top + P(5), P(30), P(30));
}
static RECT EdgeFwdRect(const XpWindow& w) {
    RECT t = EdgeCmdRect(w); return MkRect(t.left + P(36), t.top + P(5), P(30), P(30));
}
static RECT EdgeSearchBoxRect(const XpWindow& w) {
    RECT t = EdgeCmdRect(w); return MkRect(t.right - P(322), t.top + P(7), P(196), P(26));
}
static RECT EdgeRefreshRect(const XpWindow& w) {
    RECT t = EdgeCmdRect(w); return MkRect(t.right - P(100), t.top + P(7), P(26), P(26));
}
static RECT EdgeStopRect(const XpWindow& w) {
    RECT t = EdgeCmdRect(w); return MkRect(t.right - P(68), t.top + P(7), P(26), P(26));
}
static RECT EdgeAddressRect(const XpWindow& w) {
    RECT t = EdgeCmdRect(w);
    int x = EdgeFwdRect(w).right + P(8);
    int wd = EdgeSearchBoxRect(w).left - x - P(12);
    if (wd < P(160)) wd = P(160);
    return MkRect(x, t.top + P(7), wd, P(26));
}
static RECT EdgeGoRect(const XpWindow& w) {
    RECT a = EdgeAddressRect(w);
    return MkRect(a.right - P(22), a.top + P(2), P(19), (a.bottom - a.top) - P(4));
}
// 兼容旧代码：0=后退 1=前进 2=刷新 3=停止
static RECT EdgeBtnRect(const XpWindow& w, int i) {
    if (i == 0) return EdgeBackRect(w);
    if (i == 1) return EdgeFwdRect(w);
    if (i == 2) return EdgeRefreshRect(w);
    return EdgeStopRect(w);
}
// 标签：0 = 当前页，1 之后的宽度按标题量
static RECT EdgeOneTabRect(const XpWindow& w, int i) {
    RECT t = EdgeTabRect(w);
    int x = t.left + P(8);
    if (i > 0) x += P(210);
    return MkRect(x, t.top + P(3), i == 0 ? P(206) : P(196), P(24));
}
static RECT EdgeNewTabRect(const XpWindow& w) {
    RECT t = EdgeTabRect(w);
    return MkRect(t.left + P(8) + P(210) + P(4), t.top + P(3), P(22), P(24));
}
static RECT EdgeCmdBtnRect(const XpWindow& w, int i) {
    RECT t = EdgeToolRect(w);
    int wds[4] = { 96, 118, 78, 70 };
    int x = t.left + P(6);
    for (int k = 0; k < i; ++k) x += P(wds[k]);
    return MkRect(x, t.top + P(2), P(wds[i]), P(24));
}
// IE7 圆形按钮：0 后退 1 前进 2 刷新 3 停止
static void IERoundBtn(Graphics& g, const RECT& r, int kind, bool hot, bool enabled) {
    RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Color top = hot ? C(246, 251, 255) : C(240, 246, 252);
    Color bot = hot ? C(206, 226, 247) : C(214, 231, 248);
    if (kind == 2) { top = hot ? C(232, 250, 232) : C(226, 244, 226); bot = hot ? C(190, 226, 190) : C(198, 230, 198); }
    if (kind == 3) { top = hot ? C(255, 240, 238) : C(252, 236, 234); bot = hot ? C(238, 196, 190) : C(242, 206, 200); }
    LinearGradientBrush lb(rr, top, bot, LinearGradientModeVertical);
    g.FillEllipse(&lb, rr);
    g.DrawEllipse(&Pen(C(122, 150, 182), P(1.0f)), rr);

    float cx = (float)(r.left + r.right) / 2.0f, cy = (float)(r.top + r.bottom) / 2.0f;
    float a = PF(6.2f);
    BYTE al = enabled ? 255 : 110;
    Color col = C(30, 92, 168, al);
    if (kind == 2) col = C(30, 132, 52, al);
    if (kind == 3) col = C(176, 34, 28, al);
    Pen pen(col, P(2.0f));
    pen.SetLineJoin(LineJoinRound);
    if (kind == 0) {
        g.DrawLine(&pen, PointF(cx + a * 0.55f, cy - a * 0.95f), PointF(cx - a * 0.75f, cy));
        g.DrawLine(&pen, PointF(cx - a * 0.75f, cy), PointF(cx + a * 0.55f, cy + a * 0.95f));
    } else if (kind == 1) {
        g.DrawLine(&pen, PointF(cx - a * 0.55f, cy - a * 0.95f), PointF(cx + a * 0.75f, cy));
        g.DrawLine(&pen, PointF(cx + a * 0.75f, cy), PointF(cx - a * 0.55f, cy + a * 0.95f));
    } else if (kind == 2) {
        g.DrawArc(&pen, RectF(cx - a, cy - a, a * 2, a * 2), 40, 280);
        SolidBrush dot(col);
        PointF tri[3] = { PointF(cx + a * 0.62f, cy - a * 1.15f), PointF(cx + a * 1.25f, cy - a * 0.45f), PointF(cx + a * 0.40f, cy - a * 0.10f) };
        g.FillPolygon(&dot, tri, 3);
    } else {
        Pen px(col, P(2.2f));
        g.DrawLine(&px, PointF(cx - a * 0.72f, cy - a * 0.72f), PointF(cx + a * 0.72f, cy + a * 0.72f));
        g.DrawLine(&px, PointF(cx + a * 0.72f, cy - a * 0.72f), PointF(cx - a * 0.72f, cy + a * 0.72f));
    }
}

// ---------- 内置网站表 ----------
struct SiteInfo { const wchar_t* host; const wchar_t* title; const wchar_t* items[6]; int style; };
static const SiteInfo SITES[] = {
    { L"www.onlinedown.net", L"华军软件园", { L"QQ2004 正式版 8.2M", L"迅雷 5.0 官方版 4.6M", L"暴风影音 5.1 3.9M", L"千千静听 4.6 1.8M", L"WinRAR 3.50 1.2M", L"瑞星杀毒 2005 6.8M" }, 0 },
    { L"www.skycn.com",  L"天空软件站", { L"酷狗音乐 4.0 5.2M", L"泡泡堂 客户端 120M", L"CS1.6 硬盘版 640M", L"联众世界 3.0 64M", L"浩方对战平台 36M", L"光影魔术手 1.2 6.1M" }, 0 },
    { L"www.qq.com",     L"腾讯QQ",     { L"QQ2004 下载：引爆时尚 沟通无限", L"QQ飞车：漂移竞速 全新赛道", L"QQ炫舞：跟着节拍一起跳", L"QQ空间：装扮你的小窝", L"QQ游戏大厅：斗地主 保皇 升级", L"QQ宠物：养一只自己的小企鹅" }, 0 },
    { L"www.360.com",    L"360安全中心", { L"360安全卫士 4.0 查杀流氓软件", L"360杀毒 永久免费", L"360安全浏览器 拦截钓鱼网站", L"360软件管家 一键升级", L"360系统急救箱", L"360压缩 小巧解压" }, 0 },
    { L"www.hao123.com", L"好123 网址大全", { L"新闻 · 新浪 网易 搜狐 Tom", L"游戏 · 泡泡堂 传奇 梦幻西游", L"软件 · 华军 天空 8848", L"购物 · 淘宝 易趣 8848", L"论坛 · 猫扑 天涯 西陆", L"邮箱 · 网易 21CN 搜狐" }, 2 },
    { L"www.3721.com",   L"3721 上网助手", { L"拦截弹出广告窗口", L"修复被改的 IE 首页", L"一键清理上网痕迹", L"中文上网：输入中文直达网站", L"免费下载安装上网助手", L"卸载 3721 上网助手" }, 0 },
    { L"www.sina.com.cn", L"新浪", { L"神舟六号返回舱成功着陆 航天员平安", L"超女总决赛收视率再创新高", L"北京奥运场馆建设进入冲刺阶段", L"高校扩招后首届毕业生就业调查", L"国产网游用户规模突破 2000 万", L"《七里香》蝉联唱片销量榜冠军" }, 0 },
    { L"www.163.com",    L"网易", { L"网易免费邮：2G 超大空间", L"《梦幻西游》新资料片上线", L"网易新闻：今日头条", L"《大话西游 II》周年庆典", L"网易泡泡 2004 正式版", L"邮箱防垃圾邮件全攻略" }, 0 },
    { L"www.sohu.com",   L"搜狐", { L"搜狐新闻：第一时间", L"搜狗输入法 1.0 发布", L"搜狐焦点：房产家居", L"搜狐汽车：新车上市", L"搜狐视频：今日热播", L"搜狐邮箱：免费注册" }, 0 },
    { L"www.tom.com",    L"Tom 网", { L"Tom 新闻：国内要闻", L"Tom 娱乐：明星八卦", L"Tom 体育：足球联赛", L"Tom 汽车：试驾评测", L"Tom 论坛：灌水专区", L"Tom 邮箱：注册即用" }, 0 },
    { L"www.tencent.com", L"腾讯官网", { L"腾讯公司简介", L"QQ 客户端下载", L"QQ 游戏大厅", L"腾讯招聘", L"腾讯客服中心", L"投资者关系" }, 0 },
    { L"www.baidu.com",  L"百度", { L"百度搜索：百度一下，你就知道", L"百度贴吧：找到你的同好", L"百度 MP3：找歌听歌", L"百度图片：海量图库", L"百度知道：有问题就有答案", L"百度地图：查公交查路线" }, 0 },
    { L"www.mop.com",    L"猫扑", { L"大杂烩今日热帖：楼主好人一生平安", L"猫扑贴贴：图片也疯狂", L"猫扑游戏：劲舞团 泡泡堂", L"猫扑商城：限量周边", L"猫扑电台：深夜节目", L"猫扑社区：注册新用户" }, 1 },
    { L"www.tianya.cn",  L"天涯社区", { L"天涯杂谈：今日热帖排行榜", L"莲蓬鬼话：深夜别一个人看", L"娱乐八卦：明星八卦集中营", L"煮酒论史：历史爱好者", L"天涯城市：找同城网友", L"天涯博客：写你的日记" }, 1 },
    { L"www.xilu.com",   L"西陆社区", { L"西陆军事：军事爱好者基地", L"西陆文学：原创小说连载", L"西陆社区：情感论坛", L"西陆论坛：灌水专用", L"西陆博客：个人主页", L"西陆下载：软件与素材" }, 1 },
    { L"www.chinaren.com", L"ChinaRen 校友录", { L"校友录登录：找到你的班级", L"找同学：按学校搜索", L"班级留言：给老同学留言", L"校友相册：上传毕业照", L"同学大搜捕：寻人启事", L"注册校友录：建立你的班级" }, 0 },
    { L"www.eachnet.com", L"易趣", { L"首页拍卖：1 元起拍", L"数码相机：全网比价", L"手机频道：换新机", L"游戏点卡：即刻到账", L"我的易趣：登录查看", L"我要卖东西：免费开店" }, 0 },
    { L"www.8848.net",   L"8848 网上商城", { L"网上商城：图书音像", L"数码产品：MP3 优盘", L"购物车：查看已选商品", L"订单查询：物流跟踪", L"会员中心：积分兑换", L"帮助中心：购物指南" }, 0 },
    { L"www.dm5.com",    L"DM5 动画屋", { L"火影忍者 动画在线看", L"海贼王 动画连载", L"死神 BLEACH 全集", L"动画下载排行榜", L"新番更新时间表", L"动漫论坛：同好交流" }, 0 },
    { L"www.shooter.cn", L"射手网", { L"字幕搜索：输入片名", L"最新字幕：今日更新", L"电影字幕：中英双语", L"美剧字幕：每周更新", L"上传字幕：分享你的", L"字幕制作工具下载" }, 0 },
    { L"www.21cn.com",   L"21CN", { L"21CN 新闻：国内国际", L"21CN 邮箱：免费 2G", L"21CN 娱乐：明星访谈", L"21CN 体育：NBA 直播", L"21CN 论坛：网友互动", L"宽带视频：在线影院" }, 0 },
    { L"www.pchome.net", L"PChome 电脑之家", { L"硬件评测：显卡大横评", L"装机配置单推荐", L"数码相机导购", L"笔记本选购指南", L"软件下载中心", L"论坛：DIY 玩家" }, 0 },
    { L"www.verycd.com", L"VeryCD 电驴", { L"电影资源：高清下载", L"音乐专辑：无损音质", L"游戏资源：硬盘版", L"软件资源：绿色版", L"电驴使用教程", L"资源搜索技巧" }, 0 },
    { L"www.17173.com",  L"17173 游戏门户", { L"网游排行榜：本周新游", L"传奇世界：沙巴克攻城", L"梦幻西游：攻略专区", L"劲舞团：舞团招募", L"游戏下载：客户端合集", L"游戏论坛：玩家交流" }, 0 },
    { L"tieba.baidu.com", L"百度贴吧", { L"贴吧首页：找到你的同好", L"火影忍者吧：漫画讨论", L"QQ 飞车吧：技术交流", L"李宇春吧：玉米集合", L"超级女声吧：总决赛讨论", L"创建你的贴吧" }, 0 },
    { L"www.taobao.com", L"淘宝网", { L"淘我喜欢：女装 男装 数码", L"一口价商品：包邮", L"淘宝旺旺：聊一聊再买", L"支付宝：担保交易", L"我的淘宝：已买到的宝贝", L"免费开店：我要卖" }, 0 },
    { L"china.alibaba.com", L"阿里巴巴", { L"找产品：批发采购", L"诚信通会员", L"供应信息：五金 服装", L"求购信息：今日更新", L"商人论坛：生意经", L"阿里旺旺下载" }, 0 },
    { L"www.dangdang.com", L"当当网", { L"图书排行榜：小说 教辅", L"音像：CD DVD 特价", L"满 99 免运费", L"我的当当：订单查询", L"新用户注册", L"购物车" }, 0 },
    { L"www.joyo.com",   L"卓越网", { L"图书 影视 音乐 特价", L"今日抢购：1 元起", L"配送范围与运费", L"我的账户", L"礼品卡", L"帮助中心" }, 0 },
    { L"www.ctrip.com",  L"携程旅行网", { L"机票预订：低至 3 折", L"酒店预订：全国 2 万家", L"度假线路：三亚 丽江", L"火车票查询", L"商旅管理", L"特价机票" }, 0 },
    { L"www.51job.com",  L"前程无忧", { L"职位搜索：IT 销售 财务", L"简历中心：投递简历", L"校园招聘：2006 届", L"职场资讯：面试技巧", L"企业招聘服务", L"我的求职" }, 0 },
    { L"www.pconline.com.cn", L"太平洋电脑网", { L"显卡大横评：66GT vs X700", L"装机配置单：4000 元档", L"数码相机导购", L"笔记本报价", L"软件下载", L"DIY 论坛" }, 0 },
    { L"www.zol.com.cn", L"中关村在线", { L"硬件报价：每日更新", L"显卡频道：新品评测", L"手机频道：新机上市", L"经销商查询", L"论坛：攒机交流", L"下载中心" }, 0 },
    { L"www.yesky.com",  L"天极网", { L"IT 新闻：今日头条", L"硬件评测室", L"软件下载：装机必备", L"数字家庭", L"天极论坛", L"yesky 博客" }, 0 },
    { L"cn.yahoo.com",   L"雅虎中国", { L"雅虎搜索：全球中文搜索", L"雅虎邮箱：1G 免费", L"雅虎助手：拦截广告", L"雅虎通：即时通讯", L"雅虎财经", L"雅虎体育" }, 0 },
    { L"www.tudou.com",  L"土豆网", { L"视频：今日最热", L"搞笑短片：爆笑合集", L"音乐 MV：新歌首发", L"上传视频：分享你的", L"我的土豆：收藏夹", L"土豆小组" }, 0 },
    { L"www.56.com",     L"56 网", { L"视频：最新上传", L"我的相册：免费空间", L"56 秀：个人主页", L"影视剧场：连续剧", L"flash 小游戏", L"注册 56" }, 0 },
    { L"www.6.cn",       L"六间房", { L"视频：热门排行", L"播客：我要当主播", L"音乐频道", L"搞笑频道", L"上传视频", L"注册会员" }, 0 },
    { L"www.douban.com", L"豆瓣", { L"读书：最近在读", L"电影：正在热映", L"音乐：新碟推荐", L"小组：找到同好", L"豆邮：给友邻写信", L"注册豆瓣" }, 0 },
    { L"www.xiaonei.com", L"校内网", { L"登录：用邮箱注册", L"找同学：按学校搜", L"我的好友：同学录", L"上传照片", L"校园论坛", L"校内之星" }, 0 },
    { L"www.xici.net",   L"西祠胡同", { L"胡同口：今日热帖", L"讨论版：按分类找", L"我的西祠：收藏版", L"创建一个讨论版", L"西祠博客", L"西祠帮助" }, 1 },
    { L"www.people.com.cn", L"人民网", { L"时政要闻", L"人民日报电子版", L"观点频道", L"社会观察", L"图片中心", L"人民论坛" }, 0 },
    { L"www.xinhuanet.com", L"新华网", { L"新华头条", L"时政 国际 军事", L"新华图片", L"新华论坛", L"多媒体频道", L"地方频道" }, 0 },
    { L"www.cctv.com",   L"央视国际", { L"新闻联播 视频回放", L"春节联欢晚会 专题", L"足球之夜", L"电视剧频道", L"央视论坛", L"节目表" }, 0 },
    { L"www.phoenixtv.com", L"凤凰网", { L"凤凰卫视：时事直通车", L"锵锵三人行", L"凤凰宽频", L"评论：台海局势", L"凤凰论坛", L"节目表" }, 0 },
    { L"www.china.com",  L"中华网", { L"中华新闻", L"军事频道：兵器知识", L"中华论坛", L"中华军事", L"游戏频道", L"邮箱服务" }, 0 },
    { L"www.qianlong.com", L"千龙网", { L"北京新闻", L"千龙社区：京味茶馆", L"房产 汽车 教育", L"千龙博客", L"图片新闻", L"关于我们" }, 0 },
    { L"www.online.sh.cn", L"上海热线", { L"上海新闻", L"侬好上海：本地生活", L"宽带影院", L"游戏频道", L"上海论坛", L"邮箱" }, 0 },
    { L"www.yinsha.com", L"碧海银沙", { L"碧聊：聊天室入口", L"碧海银沙聊天室", L"情感天地", L"银沙论坛", L"个人主页", L"注册通行证" }, 1 },
    { L"www.the9.com",   L"第九城市", { L"魔兽世界：公测专区", L"奇迹 MU：攻城战", L"游戏点卡", L"九城论坛", L"客户端下载", L"电竞频道" }, 0 },
    { L"www.shanda.com.cn", L"盛大网络", { L"热血传奇：免费区", L"传奇世界：新服", L"泡泡堂：休闲竞技", L"冒险岛 online", L"盛大富翁", L"点卡充值" }, 0 },
    { L"www.flashempire.com", L"闪客帝国", { L"FLASH 动画排行", L"闪客论坛", L"闪客教程：从入门到精通", L"作品上传", L"闪客商店", L"闪客名人堂" }, 0 },
    { L"cn.msn.com",     L"MSN 中国", { L"MSN Messenger 下载", L"Hotmail 邮箱", L"MSN  Spaces 空间", L"MSN 新闻", L"MSN 财经", L"注册 MSN" }, 0 },
    { L"www.hexun.com",  L"和讯网", { L"股票行情：实时大盘", L"基金净值", L"财经新闻", L"和讯博客：财经评论", L"理财工具", L"和讯论坛" }, 0 },
    { L"www.blogchina.com", L"博客中国", { L"专栏：互联网观察", L"博客排行", L"我的博客：写文章", L"博客论坛", L"注册博客", L"方兴东专栏" }, 0 },
    { L"www.cga.com.cn", L"浩方对战平台", { L"CS1.6 房间列表", L"魔兽争霸 3 对战", L"平台下载：最新 3.0", L"战队系统", L"浩方论坛", L"充值中心" }, 0 },
    { L"www.ourgame.com", L"联众世界", { L"斗地主：万人同场", L"升级 保皇 拱猪", L"围棋 象棋 五子棋", L"游戏大厅下载", L"联众论坛", L"会员中心" }, 0 },
    { L"www.google.com", L"Google", { L"搜索：全球网页", L"图片搜索", L"新闻搜索", L"Gmail：2G 免费邮箱", L"Google 工具栏", L"语言工具" }, 0 },
    { L"www.sogou.com",  L"搜狗", { L"搜狗搜索", L"搜狗输入法 1.0", L"搜狗地图", L"音乐搜索", L"说吧：搜狗论坛", L"站长工具" }, 0 },
};
static const int SITE_COUNT = (int)(sizeof(SITES) / sizeof(SITES[0]));

// ---------- 布局 ----------
static RECT EdgeItemRect(const XpWindow& w, int i) {
    RECT p = EdgePageRect(w);
    return MkRect(p.left + P(30), p.top + P(82) + i * P(38), P(800), P(32));
}
static int EdgeQuickCount(const XpWindow& w) {
    RECT p = EdgePageRect(w);
    int rows = (int)((p.bottom - p.top - P(200)) / (P(52) + P(8)));
    if (rows < 1) rows = 1;
    if (rows > 9) rows = 9;
    int n = rows * 4;
    return (n < SITE_COUNT) ? n : SITE_COUNT;
}
static RECT EdgeQuickRect(const XpWindow& w, int i) {
    RECT p = EdgePageRect(w);
    int cw = P(188), chh = P(52), gapx = P(8), gapy = P(8);
    int cols = 4;
    int x0 = p.left + P(16);
    int y0 = p.top + P(104);
    return MkRect(x0 + (i % cols) * (cw + gapx), y0 + (i / cols) * (chh + gapy), cw, chh);
}

static bool IEVisited(XpWindow& w, int id) {
    for (auto& v : w.ieVisited) if (v == id) return true;
    return false;
}
static void IEMarkVisited(XpWindow& w, int id) {
    if (!IEVisited(w, id)) w.ieVisited.push_back(id);
}

static void IEDrawAd(Graphics& g, const RECT& r, const std::wstring& l1, const std::wstring& l2, Color c1, Color c2, int phase) {
    RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    GradV(g, rr, { {0,c1},{1,c2} });
    g.DrawRectangle(&Pen(C(120, 30, 30), 1), RectF(rr.X, rr.Y, rr.Width - 1, rr.Height - 1));
    // 闪烁的边框
    if ((GetTickCount() / 400) % 2) g.DrawRectangle(&Pen(C(255, 255, 160), 1), RectF(rr.X + 2, rr.Y + 2, rr.Width - 5, rr.Height - 5));
    Txt(g, l1, fUIB, C(255, 255, 80), RectF(rr.X + P(4), rr.Y + P(4) + phase, rr.Width - P(8), (REAL)P(18)), 1, 0, true);
    Txt(g, l2, fSmall, C(255, 255, 255), RectF(rr.X + P(4), rr.Y + P(26) + phase, rr.Width - P(8), (REAL)P(30)), 1, 0, true);
}

static void IEAdImg(Graphics& g, const RECT& r, const std::wstring& name) {
    DrawPng(g, name, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top)));
    Pen glow(C(255, 255, 160), 1);
    g.DrawRectangle(&glow, RectF((REAL)(r.left - 1), (REAL)(r.top - 1), (REAL)(r.right - r.left + 1), (REAL)(r.bottom - r.top + 1)));
}

static void IEFooter(Graphics& g, XpWindow& w) {
    RECT p = EdgePageRect(w);
    RECT f = MkRect(p.left, p.bottom - P(24), p.right - p.left, P(22));
    g.DrawLine(&Pen(C(140, 140, 140), 1), PointF((REAL)f.left, (REAL)f.top), PointF((REAL)f.right, (REAL)f.top));
    Txt(g, L"最佳分辨率 800×600，推荐使用 IE6.0 浏览器浏览本站", fSmall, C(70, 70, 70),
        RectF((REAL)f.left, (REAL)f.top, (REAL)(f.right - f.left), (REAL)(f.bottom - f.top)), 1, 1);
    Txt(g, L"本站已通过 IE6 兼容性测试    © 2005", fSmall, C(120, 120, 120),
        RectF((REAL)f.right - P(280), (REAL)f.top, (REAL)P(270), (REAL)(f.bottom - f.top)), 2, 1);
}

static void EdgeSiteBar(Graphics& g, XpWindow& w, int site) {
    RECT p = EdgePageRect(w);
    RectF bar((REAL)p.left, (REAL)p.top, (REAL)(p.right - p.left), (REAL)P(34));
    SolidBrush bg(C(0, 51, 153));
    g.FillRectangle(&bg, bar);
    Txt(g, SITES[site].title, fUIB, C(255, 255, 255), RectF(bar.X + P(10), bar.Y, (REAL)P(360), bar.Height), 0, 1, true);
    // 顶部的 468x60 横幅广告
    RECT ad = MkRect(p.left + P(470), p.top + P(4), P(430), P(60));
    IEAdImg(g, ad, (site % 2) ? L"ad_banner_game" : L"ad_banner_qq");
    // 侧边竖幅广告，缓慢上下飘
    RECT ad2 = MkRect(p.right - P(120), p.top + P(96) + (int)(P(8) * ((GetTickCount() / 90) % 10) / 10.0), P(108), P(240));
    IEAdImg(g, ad2, L"ad_vert");
    // 闪烁欢迎语
    bool on = (GetTickCount() / 500) % 2;
    Txt(g, L"欢迎光临！", fUIB, on ? C(255, 40, 40) : C(255, 200, 0),
        RectF(bar.X + P(360), bar.Y, (REAL)P(120), bar.Height), 0, 1);
}

static void EdgeGenericPage(Graphics& g, XpWindow& w) {
    RECT p = EdgePageRect(w);
    std::wstring host = w.ieHost.empty() ? L"www.example.com" : w.ieHost;
    // 顶部横幅（表格拼的）
    RectF top((REAL)(p.left + P(8)), (REAL)(p.top + P(6)), (REAL)(p.right - p.left - P(16)), (REAL)P(54));
    GradH(g, top, { {0,C(28,72,150)},{1,C(90,150,220)} });
    Txt(g, host, fBig, C(255, 255, 255), RectF(top.X + P(12), top.Y, (REAL)P(420), top.Height), 0, 1);
    Txt(g, (GetTickCount() / 420) % 2 ? L"欢迎光临！" : L"★ 本站已开通 ★", fUIB,
        (GetTickCount() / 420) % 2 ? C(255, 230, 90) : C(255, 120, 120),
        RectF(top.X + top.Width - P(230), top.Y, (REAL)P(218), top.Height), 2, 1);
    // 导航条
    RectF nav((REAL)(p.left + P(8)), (REAL)(top.Y + top.Height + P(2)), (REAL)(p.right - p.left - P(16)), (REAL)P(22));
    FillRect(g, nav, C(236, 240, 246));
    g.DrawRectangle(&Pen(C(150, 160, 176), 1), RectF(nav.X, nav.Y, nav.Width - 1, nav.Height - 1));
    const wchar_t* nv[6] = { L"首页", L"新闻", L"产品", L"下载", L"论坛", L"联系我们" };
    for (int i = 0; i < 6; ++i) {
        Txt(g, nv[i], fSmall, C(0, 0, 238), RectF(nav.X + P(12) + i * P(64), nav.Y, (REAL)P(58), nav.Height), 0, 1);
    }
    // 左栏
    RectF left((REAL)(p.left + P(8)), (REAL)(nav.Y + nav.Height + P(6)), (REAL)P(150), (REAL)(p.bottom - nav.Y - nav.Height - P(90)));
    FillRect(g, left, C(255, 255, 255));
    g.DrawRectangle(&Pen(C(150, 150, 150), 1), RectF(left.X, left.Y, left.Width - 1, left.Height - 1));
    Txt(g, L"栏目导航", fUIB, C(160, 20, 20), RectF(left.X + P(6), left.Y + P(4), left.Width - P(12), (REAL)P(18)), 0, 0);
    const wchar_t* cat[8] = { L"国内新闻", L"国际新闻", L"科技资讯", L"软件下载", L"游戏专区", L"音乐频道", L"论坛热帖", L"友情链接" };
    for (int i = 0; i < 8; ++i) {
        Txt(g, L"· " + std::wstring(cat[i]), fSmall, C(0, 0, 238),
            RectF(left.X + P(8), left.Y + P(26) + i * P(22), left.Width - P(16), (REAL)P(20)), 0, 0);
    }
    // 主栏新闻
    RectF mainc((REAL)(left.X + left.Width + P(8)), (REAL)left.Y, (REAL)(p.right - P(8) - (left.X + left.Width + P(8)) - P(176)), (REAL)left.Height);
    FillRect(g, mainc, C(255, 255, 255));
    g.DrawRectangle(&Pen(C(150, 150, 150), 1), RectF(mainc.X, mainc.Y, mainc.Width - 1, mainc.Height - 1));
    RectF mh((REAL)mainc.X, (REAL)mainc.Y, (REAL)mainc.Width, (REAL)P(24));
    FillRect(g, mh, C(212, 208, 200));
    Txt(g, L"今日要闻 · 更新于 2005-11-21", fUIB, C(20, 20, 20), RectF(mh.X + P(8), mh.Y, mh.Width - P(16), mh.Height), 0, 1);
    const wchar_t* news[9] = {
        L"神舟六号载人飞船成功返回 两名航天员平安出舱",
        L"超级女声总决赛落幕 短信投票超过 800 万条",
        L"国产网游同时在线人数首破百万 传奇世界居首",
        L"《无极》12 月上映 陈凯歌：这是一部爱情片",
        L"宽带提速降价 电信 1M 包月降至 98 元",
        L"MP3 播放器价格战 512M 跌破 300 元",
        L"教育部：明年高校招生规模继续扩大",
        L"《老鼠爱大米》彩铃下载量破千万",
        L"全国网吧专项整治 严查未成年人上网"
    };
    for (int i = 0; i < 9; ++i) {
        int y = (int)mh.Y + (int)mh.Height + P(6) + i * P(26);
        if (y + P(24) > mainc.Y + mainc.Height - P(6)) break;
        Txt(g, L"· " + std::wstring(news[(i + (int)(host.size())) % 9]), fUI, C(0, 0, 238),
            RectF(mainc.X + P(10), (REAL)y, mainc.Width * 0.72f, (REAL)P(22)), 0, 0, true);
        Txt(g, L"2005-11-2" + std::to_wstring(i % 9), fSmall, C(120, 120, 120),
            RectF(mainc.X + mainc.Width - P(96), (REAL)y, (REAL)P(88), (REAL)P(22)), 2, 0);
    }
    // 右栏广告（会闪）
    RectF ad((REAL)(mainc.X + mainc.Width + P(8)), (REAL)left.Y, (REAL)P(160), (REAL)P(200));
    bool blink = (GetTickCount() / 500) % 2 != 0;
    GradV(g, ad, { {0, blink ? C(255, 240, 120) : C(255, 200, 60)},{1, C(230, 90, 40)} });
    g.DrawRectangle(&Pen(C(120, 60, 20), 1), RectF(ad.X, ad.Y, ad.Width - 1, ad.Height - 1));
    Txt(g, L"网上赚钱", fUIB, C(180, 20, 20), RectF(ad.X, ad.Y + P(50), ad.Width, (REAL)P(24)), 1, 0);
    Txt(g, L"日赚 300 元", fUIB, C(180, 20, 20), RectF(ad.X, ad.Y + P(76), ad.Width, (REAL)P(24)), 1, 0);
    Txt(g, L"点这里注册", fSmall, C(0, 0, 238), RectF(ad.X, ad.Y + P(110), ad.Width, (REAL)P(20)), 1, 0);
    IEFooter(g, w);
}

static void EdgeListPage(Graphics& g, XpWindow& w, int site) {
    EdgeSiteBar(g, w, site);
    RECT p = EdgePageRect(w);
    int style = SITES[site].style;
    // 表格拼出来的内容框：白底 + 1px 灰边
    RECT box = MkRect(p.left + P(12), p.top + P(76), p.right - p.left - P(260), p.bottom - p.top - P(112));
    SolidBrush wb(C(255, 255, 255));
    g.FillRectangle(&wb, RectF((REAL)box.left, (REAL)box.top, (REAL)(box.right - box.left), (REAL)(box.bottom - box.top)));
    g.DrawRectangle(&Pen(C(128, 128, 128), 1), RectF((REAL)box.left, (REAL)box.top, (REAL)(box.right - box.left - 1), (REAL)(box.bottom - box.top - 1)));
    RECT head = MkRect(box.left, box.top, box.right - box.left, P(26));
    SolidBrush hb(C(212, 208, 200));
    g.FillRectangle(&hb, RectF((REAL)head.left, (REAL)head.top, (REAL)(head.right - head.left), (REAL)(head.bottom - head.top)));
    g.DrawRectangle(&Pen(C(128, 128, 128), 1), RectF((REAL)head.left, (REAL)head.top, (REAL)(head.right - head.left - 1), (REAL)(head.bottom - head.top - 1)));
    Txt(g, style == 1 ? L"论坛热帖列表" : L"软件列表", fUIB, C(20, 20, 20),
        RectF((REAL)(head.left + P(8)), (REAL)head.top, (REAL)P(200), (REAL)(head.bottom - head.top)), 0, 1);

    for (int i = 0; i < 6; ++i) {
        RECT r = MkRect(box.left + P(6), head.bottom + P(4) + i * P(34), box.right - box.left - P(12), P(30));
        bool hv = (g_hover.kind == 42 && g_hover.b == i && g_hover.a == w.id);
        int id = w.ieSite * 10 + i;
        bool vis = IEVisited(w, id);
        std::wstring pre = (style == 1) ? L"【热帖】" : L"· ";
        Color lc = vis ? C(128, 0, 128) : C(0, 0, 238);
        Txt(g, pre + SITES[site].items[i], fUI, hv ? C(200, 40, 40) : lc,
            RectF((REAL)(r.left + P(4)), (REAL)r.top, (REAL)(r.right - r.left - P(70)), (REAL)(r.bottom - r.top)), 0, 1, true);
        if (!hv) g.DrawLine(&Pen(lc, 1), PointF((REAL)(r.left + P(4)), (REAL)(r.bottom - 5)), PointF((REAL)(r.left + P(8) + (int)(SITES[site].items[i] ? 0 : 0)), (REAL)(r.bottom - 5)));
        Txt(g, L"下载 | 收藏", fSmall, C(0, 0, 238), RectF((REAL)(r.right - P(96)), (REAL)r.top, (REAL)P(92), (REAL)(r.bottom - r.top)), 2, 1);
    }
    // 右侧的“热点排行”小框
    RECT rank = MkRect(p.right - P(210), p.top + P(76), P(190), P(220));
    g.FillRectangle(&wb, RectF((REAL)rank.left, (REAL)rank.top, (REAL)(rank.right - rank.left), (REAL)(rank.bottom - rank.top)));
    g.DrawRectangle(&Pen(C(128, 128, 128), 1), RectF((REAL)rank.left, (REAL)rank.top, (REAL)(rank.right - rank.left - 1), (REAL)(rank.bottom - rank.top - 1)));
    Txt(g, L"本周热点排行", fUIB, C(160, 20, 20), RectF((REAL)(rank.left + P(8)), (REAL)rank.top, (REAL)P(160), (REAL)P(22)), 0, 1);
    for (int i = 0; i < 5; ++i) {
        Txt(g, std::wstring(1, wchar_t(L'1' + i)) + L". " + SITES[site].items[i], fSmall, C(0, 0, 238),
            RectF((REAL)(rank.left + P(8)), (REAL)(rank.top + P(24) + i * P(26)), (REAL)(rank.right - rank.left - P(14)), (REAL)P(22)), 0, 0, true);
    }
    Txt(g, L"1 2 3 4 5 下一页", fSmall, C(0, 0, 238), RectF((REAL)p.left, (REAL)(p.bottom - P(48)), (REAL)(p.right - p.left), (REAL)P(20)), 1, 0);
    IEFooter(g, w);
}

// ---------------- IE7 欢迎页（microsoft.com/windows/ie/default.mspx）----------------
static const wchar_t* IE7_NAV[] = {
    L"关于 Internet Explorer 7", L"技术", L"社区", L"下载",
    L"支持", L"全球站点", L"Internet Explorer 6"
};
static const int IE7_NAV_COUNT = 7;
static const wchar_t* IE7_PILLS[] = { L"新外观", L"标签页", L"打印", L"RSS 源", L"搜索", L"安全" };
static const int IE7_PILL_COUNT = 6;

static RECT IEHomeHeaderRect(const XpWindow& w) {
    RECT p = EdgePageRect(w); return MkRect(p.left, p.top, p.right - p.left, P(26));
}
static RECT IEHomeNavRect(const XpWindow& w, int i) {
    RECT p = EdgePageRect(w);
    return MkRect(p.left, p.top + P(26) + P(56) + i * P(25), P(208), P(24));
}
static RECT IEHomeHeroRect(const XpWindow& w) {
    RECT p = EdgePageRect(w);
    return MkRect(p.left + P(208), p.top + P(26), p.right - p.left - P(208), p.bottom - p.top - P(26));
}
static RECT IEHomePillRect(const XpWindow& w, int i) {
    RECT h = IEHomeHeroRect(w);
    int pw = P(96), gap = P(6);
    int total = IE7_PILL_COUNT * pw + (IE7_PILL_COUNT - 1) * gap;
    int x0 = h.right - P(28) - total;
    return MkRect(x0 + i * (pw + gap), h.bottom - P(46), pw, P(26));
}
static RECT IEHomeTopLinkRect(const XpWindow& w, int i) {
    RECT h = IEHomeHeroRect(w);
    int y = h.top + P(56) + i * P(22);
    return MkRect(h.right - P(200), y, P(180), P(20));
}
static RECT IEHomeHaoRect(const XpWindow& w) {
    RECT hd = IEHomeHeaderRect(w);
    return MkRect(hd.left + P(10), hd.top, P(110), hd.bottom - hd.top);
}

static void DrawIE7Home(Graphics& g, XpWindow& w) {
    RECT p = EdgePageRect(w);
    RECT hd = IEHomeHeaderRect(w);
    // 顶部细条
    GradV(g, RectF((REAL)hd.left, (REAL)hd.top, (REAL)(hd.right - hd.left), (REAL)(hd.bottom - hd.top)),
        { {0,C(250,251,253)},{1,C(233,238,245)} });
    g.DrawLine(&Pen(C(200, 209, 222), 1), PointF((REAL)hd.left, (REAL)hd.bottom), PointF((REAL)hd.right, (REAL)hd.bottom));
    Txt(g, L"好123", fSmall, g_hover.kind == 49 && g_hover.b == 100 ? C(220, 90, 0) : C(0, 82, 155),
        RectF((REAL)(hd.left + P(12)), (REAL)hd.top, (REAL)P(90), (REAL)(hd.bottom - hd.top)), 0, 1);
    Txt(g, L"快捷链接 ▾", fSmall, C(0, 82, 155), RectF((REAL)(hd.right - P(330)), (REAL)hd.top, (REAL)P(84), (REAL)(hd.bottom - hd.top)), 0, 1);
    Txt(g, L"主页", fSmall, C(0, 82, 155), RectF((REAL)(hd.right - P(244)), (REAL)hd.top, (REAL)P(40), (REAL)(hd.bottom - hd.top)), 0, 1);
    Txt(g, L"全球", fSmall, C(0, 82, 155), RectF((REAL)(hd.right - P(202)), (REAL)hd.top, (REAL)P(40), (REAL)(hd.bottom - hd.top)), 0, 1);
    {
        RECT sb = MkRect(hd.right - P(150), hd.top + P(4), P(140), P(18));
        FillRect(g, RectF((REAL)sb.left, (REAL)sb.top, (REAL)(sb.right - sb.left), (REAL)(sb.bottom - sb.top)), C(255, 255, 255));
        g.DrawRectangle(&Pen(C(150, 165, 185), 1), RectF((REAL)sb.left, (REAL)sb.top, (REAL)(sb.right - sb.left - 1), (REAL)(sb.bottom - sb.top - 1)));
        Txt(g, L"搜索 Microsoft.com", fSmall, C(150, 158, 168), RectF((REAL)(sb.left + P(4)), (REAL)sb.top, (REAL)(sb.right - sb.left - P(8)), (REAL)(sb.bottom - sb.top)), 0, 1);
    }

    // -------- 左栏 --------
    RECT nav = MkRect(p.left, p.top + P(26), P(208), p.bottom - p.top - P(26));
    FillRect(g, RectF((REAL)nav.left, (REAL)nav.top, (REAL)(nav.right - nav.left), (REAL)(nav.bottom - nav.top)), C(255, 255, 255));
    g.DrawLine(&Pen(C(206, 214, 226), 1), PointF((REAL)nav.right, (REAL)nav.top), PointF((REAL)nav.right, (REAL)nav.bottom));
    {
        DrawFlag(g, RectF((REAL)(nav.left + P(10)), (REAL)(nav.top + P(10)), (REAL)P(22), (REAL)P(22)));
        Txt(g, L"Microsoft", fSmall, C(70, 76, 86), RectF((REAL)(nav.left + P(38)), (REAL)(nav.top + P(8)), (REAL)P(80), (REAL)P(14)), 0, 0);
        Txt(g, L"Windows", fUIB, C(40, 60, 90), RectF((REAL)(nav.left + P(38)), (REAL)(nav.top + P(22)), (REAL)P(90), (REAL)P(16)), 0, 0);
        g.DrawLine(&Pen(C(214, 221, 232), 1), PointF((REAL)(nav.left + P(8)), (REAL)(nav.top + P(48))), PointF((REAL)(nav.right - P(8)), (REAL)(nav.top + P(48))));
    }
    for (int i = 0; i < IE7_NAV_COUNT; ++i) {
        RECT r = IEHomeNavRect(w, i);
        bool hv = (g_hover.kind == 49 && g_hover.b == i);
        if (hv) FillRect(g, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top)), C(232, 240, 250));
        Txt(g, IE7_NAV[i], fSmall, hv ? C(200, 90, 0) : C(38, 38, 42),
            RectF((REAL)(r.left + P(10)), (REAL)r.top, (REAL)(r.right - r.left - P(26)), (REAL)(r.bottom - r.top)), 0, 1);
        Txt(g, L"▸", fSmall, C(150, 158, 168), RectF((REAL)(r.right - P(18)), (REAL)r.top, (REAL)P(14), (REAL)(r.bottom - r.top)), 0, 1);
    }
    {
        int by = nav.top + P(56) + IE7_NAV_COUNT * P(25) + P(14);
        Txt(g, L"Windows 家族", fUIB, C(90, 96, 106),
            RectF((REAL)(nav.left + P(10)), (REAL)by, (REAL)P(180), (REAL)P(16)), 0, 0);
        // 右侧小广告：Windows Server 2003
        RECT ad = MkRect(nav.left + P(12), by + P(22), P(178), P(120));
        FillRect(g, RectF((REAL)ad.left, (REAL)ad.top, (REAL)(ad.right - ad.left), (REAL)(ad.bottom - ad.top)), C(250, 250, 250));
        g.DrawRectangle(&Pen(C(200, 205, 214), 1), RectF((REAL)ad.left, (REAL)ad.top, (REAL)(ad.right - ad.left - 1), (REAL)(ad.bottom - ad.top - 1)));
        DrawFlag(g, RectF((REAL)(ad.left + P(6)), (REAL)(ad.top + P(6)), (REAL)P(14), (REAL)P(14)));
        Txt(g, L"Microsoft®", fSmall, C(90, 96, 106), RectF((REAL)(ad.left + P(24)), (REAL)(ad.top + P(5)), (REAL)P(80), (REAL)P(12)), 0, 0);
        Txt(g, L"Windows Server 2003", fSmall, C(40, 60, 90), RectF((REAL)(ad.left + P(24)), (REAL)(ad.top + P(16)), (REAL)P(146), (REAL)P(12)), 0, 0);
        Txt(g, L"免费获得 Small Business 技术评估。", fSmall, C(150, 40, 40),
            RectF((REAL)(ad.left + P(6)), (REAL)(ad.top + P(36)), (REAL)(ad.right - ad.left - P(12)), (REAL)P(30)), 0, 0, false, true);
        Txt(g, L"立即注册 ▸", fSmall, C(0, 82, 155),
            RectF((REAL)(ad.left + P(6)), (REAL)(ad.bottom - P(18)), (REAL)P(120), (REAL)P(14)), 0, 0);
    }

    // -------- 右侧主视觉 --------
    RECT h = IEHomeHeroRect(w);
    RectF hr((REAL)h.left, (REAL)h.top, (REAL)(h.right - h.left), (REAL)(h.bottom - h.top));
    GradV(g, hr, { {0,C(120,205,238)},{0.45f,C(62,170,220)},{1,C(30,140,200)} });
    {
        // 左上柔光
        for (int i = 7; i >= 1; --i) {
            REAL r = P(90) + P(26) * i;
            SolidBrush sb(C(255, 255, 255, (BYTE)(4 + i)));
            g.FillEllipse(&sb, RectF(hr.X + P(120) - r, hr.Y + P(40) - r, r * 2, r * 2));
        }
    }
    {
        // IE 标志
        DrawPng(g, L"ie", RectF(hr.X + P(26), hr.Y + P(22), (REAL)P(54), (REAL)P(54)));
        Txt(g, L"Windows®", fSmall, C(236, 248, 255), RectF(hr.X + P(86), hr.Y + P(26), (REAL)P(90), (REAL)P(14)), 0, 0);
        Txt(g, L"Internet Explorer 7", fUIB, C(255, 255, 255), RectF(hr.X + P(86), hr.Y + P(40), (REAL)P(260), (REAL)P(24)), 0, 0);
        // 右上三行链接
        const wchar_t* tl[3] = { L"下载 ▶", L"看一看新功能 ▶", L"了解有哪些改变 ▶" };
        for (int i = 0; i < 3; ++i) {
            RECT r = IEHomeTopLinkRect(w, i);
            bool hv = (g_hover.kind == 49 && g_hover.b == 200 + i);
            Txt(g, tl[i], i == 0 ? fUIB : fSmall, i == 0 ? (hv ? C(255, 255, 255) : C(20, 60, 100)) : C(232, 245, 252),
                RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top)), 2, 1);
        }
        // 大标语
        Txt(g, L"我们听到了你的声音", fIEHero, C(255, 255, 255),
            RectF(hr.X + P(40), hr.Y + P(120), hr.Width - P(80), (REAL)P(48)), 2, 0);
        Txt(g, L"你要的是更简单、也更安全", fIEIntro, C(240, 250, 255),
            RectF(hr.X + P(40), hr.Y + P(170), hr.Width - P(80), (REAL)P(26)), 2, 0);
        Txt(g, L"隆重推出 Internet Explorer 7", fIEIntro, C(255, 255, 255),
            RectF(hr.X + P(40), hr.Y + P(206), hr.Width - P(80), (REAL)P(26)), 2, 0);
        // 六个圆角按钮
        for (int i = 0; i < IE7_PILL_COUNT; ++i) {
            RECT r = IEHomePillRect(w, i);
            RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
            bool hv = (g_hover.kind == 49 && g_hover.b == i && false);
            (void)hv;
            bool hot = (g_hover.kind == 50 && g_hover.b == i);
            SolidBrush pb(hot ? C(255, 255, 255, 235) : C(226, 244, 252, 210));
            GraphicsPath path;
            float rad = P(10);
            path.AddArc(rr.X, rr.Y, rad, rad, 180.0f, 90.0f);
            path.AddArc(rr.X + rr.Width - rad, rr.Y, rad, rad, 270.0f, 90.0f);
            path.AddArc(rr.X + rr.Width - rad, rr.Y + rr.Height - rad, rad, rad, 0.0f, 90.0f);
            path.AddArc(rr.X, rr.Y + rr.Height - rad, rad, rad, 90.0f, 90.0f);
            path.CloseFigure();
            g.FillPath(&pb, &path);
            g.DrawPath(&Pen(C(255, 255, 255, 190), P(1.0f)), &path);
            Txt(g, IE7_PILLS[i], fIEPill, hot ? C(20, 80, 130) : C(36, 92, 132), rr, 1, 1);
        }
    }
}

static void DrawIE7Feature(Graphics& g, XpWindow& w) {
    RECT p = EdgePageRect(w);
    RectF pr((REAL)p.left, (REAL)p.top, (REAL)(p.right - p.left), (REAL)(p.bottom - p.top));
    FillRect(g, pr, C(255, 255, 255));
    // 顶部蓝色条
    RectF bar(pr.X, pr.Y, pr.Width, P(44));
    GradH(g, bar, { {0,C(24,90,160)},{1,C(66,150,214)} });
    DrawPng(g, L"ie", RectF(bar.X + P(12), bar.Y + P(8), (REAL)P(28), (REAL)P(28)));
    Txt(g, w.ieArticle, fBig, C(255, 255, 255), RectF(bar.X + P(50), bar.Y, (REAL)P(500), bar.Height), 0, 1);
    Txt(g, L"Windows Internet Explorer 7  ·  microsoft.com", fSmall, C(214, 236, 252),
        RectF(bar.X + P(50) + P(240), bar.Y, (REAL)P(360), bar.Height), 0, 1);
    Txt(g, w.ieBody, fUI, C(30, 34, 42),
        RectF(pr.X + P(24), pr.Y + P(64), pr.Width - P(48), pr.Height - P(84)), 0, 0, false, true);
}

static void DrawEdgePage(Graphics& g, XpWindow& w) {
    RECT p = EdgePageRect(w);
    RectF pr((REAL)p.left, (REAL)p.top, (REAL)(p.right - p.left), (REAL)(p.bottom - p.top));
    if (w.ieKind == 0) { DrawIE7Home(g, w); return; }
    if (w.ieKind == 9) { DrawIE7Feature(g, w); return; }
    // 老网页底色：灰蓝平铺
    SolidBrush pageBg(C(236, 233, 216));
    g.FillRectangle(&pageBg, pr);
    for (int y = (int)pr.Y; y < (int)(pr.Y + pr.Height); y += P(16))
        g.DrawLine(&Pen(C(228, 225, 208), 1), PointF(pr.X, (REAL)y), PointF(pr.X + pr.Width, (REAL)y));

    if (w.ieKind == 8) {
        Txt(g, L"欢迎光临 好123 网址大全", fUIB, (GetTickCount() / 500) % 2 ? C(255, 40, 40) : C(20, 20, 20),
            RectF(pr.X + P(20), pr.Y + P(12), (REAL)P(420), (REAL)P(24)), 0, 0);
        Txt(g, L"把下面这些网站都点一遍，就是 2005 年的上网方式", fSmall, C(60, 60, 60),
            RectF(pr.X + P(22), pr.Y + P(36), (REAL)P(460), (REAL)P(18)), 0, 0);
        // 跑马灯：整行字从右往左滚
        {
            RECT mr = MkRect(p.left + P(20), p.top + P(58), p.right - p.left - P(40), P(20));
            SolidBrush mrb(C(255, 255, 224));
            g.FillRectangle(&mrb, RectF((REAL)mr.left, (REAL)mr.top, (REAL)(mr.right - mr.left), (REAL)(mr.bottom - mr.top)));
            g.DrawRectangle(&Pen(C(180, 180, 120), 1), RectF((REAL)mr.left, (REAL)mr.top, (REAL)(mr.right - mr.left - 1), (REAL)(mr.bottom - mr.top - 1)));
            std::wstring msg = L"★ 欢迎光临好123网址大全 ★ 本站每日更新最新网址 ★ 免费申请 QQ 号码，免费申请 126 邮箱 ★ 请把本站加入收藏夹 ★";
            int sw = (int)P(760);
            int off = (int)((GetTickCount() / 12) % (sw + (mr.right - mr.left)));
            g.SetClip(RectF((REAL)mr.left, (REAL)mr.top, (REAL)(mr.right - mr.left), (REAL)(mr.bottom - mr.top)));
            Txt(g, msg, fUI, C(200, 20, 20), RectF((REAL)(mr.right - off), (REAL)(mr.top + P(1)), (REAL)P(720), (REAL)(mr.bottom - mr.top - 2)), 0, 1);
            g.ResetClip();
        }
        // 友情链接 88x31 小按钮 + 计数器
        {
            int bx = p.left + P(24), by = p.bottom - P(74);
            const wchar_t* btns[3] = { L"本站已备案", L"IE6.0 优化", L"无病毒下载" };
            Color bc[3] = { C(40, 60, 160), C(160, 40, 40), C(40, 120, 60) };
            for (int i = 0; i < 3; ++i) {
                RECT r = MkRect(bx + i * P(104), by, P(96), P(31));
                SolidBrush bbr(bc[i]);
                g.FillRectangle(&bbr, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top)));
                g.DrawRectangle(&Pen(C(255, 255, 255), 1), RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left - 1), (REAL)(r.bottom - r.top - 1)));
                Txt(g, btns[i], fSmall, C(255, 255, 255), RectF((REAL)(r.left + P(2)), (REAL)(r.top + P(6)), (REAL)(r.right - r.left - P(4)), (REAL)P(16)), 1, 0);
            }
            Txt(g, L"您是第 00012345 位访问者", fSmall, C(60, 60, 60),
                RectF((REAL)(bx + P(330)), (REAL)(by + P(2)), (REAL)P(210), (REAL)P(18)), 0, 0);
            Txt(g, L"2005-11-21 更新", fSmall, C(60, 60, 60),
                RectF((REAL)(bx + P(330)), (REAL)(by + P(16)), (REAL)P(210), (REAL)P(18)), 0, 0);
        }
        for (int i = 0; i < EdgeQuickCount(w); ++i) {
            RECT q = EdgeQuickRect(w, i);
            bool hv = (g_hover.kind == 35 && g_hover.b == i && g_hover.a == w.id);
            g.FillRectangle(&pageBg, RectF((REAL)q.left, (REAL)q.top, (REAL)(q.right - q.left), (REAL)(q.bottom - q.top)));
            g.DrawRectangle(&Pen(C(160, 160, 160), 1), RectF((REAL)q.left, (REAL)q.top, (REAL)(q.right - q.left - 1), (REAL)(q.bottom - q.top - 1)));
            Color lc = IEVisited(w, i * 10) ? C(128, 0, 128) : C(0, 0, 238);
            Txt(g, SITES[i].title, fUI, hv ? C(200, 40, 40) : lc, RectF((REAL)(q.left + P(8)), (REAL)q.top, (REAL)(q.right - q.left - P(12)), (REAL)(q.bottom - q.top)), 0, 1, true);
            (void)0;
            g.DrawLine(&Pen(lc, 1), PointF((REAL)(q.left + P(8)), (REAL)(q.top + P(40))), PointF((REAL)(q.left + P(8) + P(4) * (int)SITES[i].title[0]), (REAL)(q.top + P(40))));
        }
        RECT had = MkRect(p.right - P(132), p.top + P(40), P(108), P(240));
        IEAdImg(g, had, L"ad_vert");
        IEFooter(g, w);
        return;
    }
    if (w.ieKind == 7) {
        // 没拨号时的“无法显示该网页”
        Txt(g, L"Internet Explorer 无法显示该网页", fUIB, C(10, 10, 10),
            RectF(pr.X + P(30), pr.Y + P(28), pr.Width - P(60), (REAL)P(26)), 0, 0, true);
        Txt(g, L"您还没有连接到 Internet。", fUI, C(30, 30, 30),
            RectF(pr.X + P(30), pr.Y + P(62), pr.Width - P(60), (REAL)P(20)), 0, 0, true);
        Txt(g, L"请尝试以下操作：", fUI, C(30, 30, 30),
            RectF(pr.X + P(30), pr.Y + P(90), pr.Width - P(60), (REAL)P(20)), 0, 0, true);
        Txt(g, L"①  双击桌面上的“宽带连接”，拨号上网后再试一次。", fSmall, C(40, 40, 40),
            RectF(pr.X + P(46), pr.Y + P(114), pr.Width - P(76), (REAL)P(20)), 0, 0, true);
        Txt(g, L"②  或者直接点这里打开“宽带连接”。", fSmall, C(0, 0, 238),
            RectF(pr.X + P(46), pr.Y + P(136), pr.Width - P(76), (REAL)P(20)), 0, 0, true);
        {
            int tw = MeasureW(L"②  或者直接点这里打开“宽带连接”。", fSmall);
            g.DrawLine(&Pen(C(0, 0, 238), 1), PointF((REAL)(pr.X + P(46) + P(24)), (REAL)(pr.Y + P(154))),
                PointF((REAL)(pr.X + P(46) + P(24) + tw - P(30)), (REAL)(pr.Y + P(154))));
        }
        Txt(g, L"HTTP 12007 - 无法解析服务器名称", fSmall, C(120, 120, 120),
            RectF(pr.X + P(30), pr.Y + P(178), pr.Width - P(60), (REAL)P(18)), 0, 0, true);
        IEFooter(g, w);
        return;
    }
    if (w.ieKind == 5) {
        Txt(g, L"无法访问此网站", fBig, C(160, 0, 0), RectF(pr.X, pr.Y + P(110), pr.Width, (REAL)P(34)), 1, 0);
        Txt(g, L"这里只收录了这些站点，点“后退”回上一页。", fSmall, C(60, 60, 60),
            RectF(pr.X, pr.Y + P(150), pr.Width, (REAL)P(24)), 1, 0);
        Txt(g, L"HTTP 404 - 找不到网页", fSmall, C(90, 90, 90),
            RectF(pr.X, pr.Y + P(178), pr.Width, (REAL)P(22)), 1, 0);
        IEFooter(g, w);
        return;
    }
    if (w.ieKind == 4) {
        EdgeSiteBar(g, w, (w.ieSite >= 0 && w.ieSite < SITE_COUNT) ? w.ieSite : 0);
        RECT box = MkRect(p.left + P(16), p.top + P(80), p.right - p.left - P(150), p.bottom - p.top - P(120));
        g.FillRectangle(&pageBg, RectF((REAL)box.left, (REAL)box.top, (REAL)(box.right - box.left), (REAL)(box.bottom - box.top)));
        g.DrawRectangle(&Pen(C(150, 150, 150), 1), RectF((REAL)box.left, (REAL)box.top, (REAL)(box.right - box.left - 1), (REAL)(box.bottom - box.top - 1)));
        Txt(g, w.ieArticle, fUIB, C(20, 20, 20), RectF((REAL)(box.left + P(10)), (REAL)(box.top + P(8)), (REAL)(box.right - box.left - P(20)), (REAL)P(28)), 0, 0, true);
        Txt(g, L"2005-06-12    来源：本站原创    点击 2381 次", fSmall, C(90, 90, 90),
            RectF((REAL)(box.left + P(10)), (REAL)(box.top + P(38)), (REAL)P(420), (REAL)P(18)), 0, 0);
        std::wstring body = L"　　2005 年前后，下载一个 8MB 的 QQ 安装包要等十几分钟，下载按钮还分电信、网通好几个镜像。\r\n\r\n"
            L"　　那会儿上网的固定路线：先开好 123 找网址，再去华军软件园、天空软件站下软件，然后挂上 QQ 聊一晚上，顺便刷刷猫扑和天涯。\r\n\r\n"
            L"　　这个浏览器只在窗口里打开内置的网站，不是真的上网。点“后退”可以回到首页。";
        Txt(g, body, fUI, C(30, 30, 30), RectF((REAL)(box.left + P(10)), (REAL)(box.top + P(62)), (REAL)(box.right - box.left - P(20)), (REAL)(box.bottom - box.top - P(70))), 0, 0, false, true);
        IEFooter(g, w);
        return;
    }
    if (w.ieKind == 6) { EdgeGenericPage(g, w); return; }
    EdgeListPage(g, w, w.ieSite);

    // Flash 插件弹窗
    if (w.ieFlash) {
        RECT d = MkRect(p.left + (p.right - p.left - P(360)) / 2, p.top + P(120), P(360), P(140));
        RectF dr((REAL)d.left, (REAL)d.top, (REAL)(d.right - d.left), (REAL)(d.bottom - d.top));
        SolidBrush wb2(C(255, 255, 255));
        g.FillRectangle(&wb2, dr);
        g.DrawRectangle(&Pen(C(0, 0, 0), 1), RectF(dr.X, dr.Y, dr.Width - 1, dr.Height - 1));
        SolidBrush tb(C(0, 51, 153));
        g.FillRectangle(&tb, RectF(dr.X + 1, dr.Y + 1, dr.Width - 2, (REAL)P(24)));
        Txt(g, L"来自网页的消息", fUIB, C(255, 255, 255), RectF(dr.X + P(8), dr.Y + P(1), (REAL)P(240), (REAL)P(24)), 0, 1);
        Txt(g, L"此网页需要安装 Adobe Flash Player 9 插件。", fUI, C(20, 20, 20), RectF(dr.X + P(16), dr.Y + P(40), dr.Width - P(32), (REAL)P(22)), 0, 0);
        Txt(g, L"是否立即安装？（点“否”也能关掉）", fSmall, C(60, 60, 60), RectF(dr.X + P(16), dr.Y + P(64), dr.Width - P(32), (REAL)P(20)), 0, 0);
        RECT y = MkRect(d.right - P(190), d.bottom - P(36), P(80), P(24));
        RECT n = MkRect(d.right - P(100), d.bottom - P(36), P(80), P(24));
        g.FillRectangle(&SolidBrush(C(212, 208, 200)), RectF((REAL)y.left, (REAL)y.top, (REAL)(y.right - y.left), (REAL)(y.bottom - y.top)));
        g.DrawRectangle(&Pen(C(80, 80, 80), 1), RectF((REAL)y.left, (REAL)y.top, (REAL)(y.right - y.left - 1), (REAL)(y.bottom - y.top - 1)));
        Txt(g, L"是(Y)", fSmall, C(20, 20, 20), RectF((REAL)y.left, (REAL)y.top, (REAL)(y.right - y.left), (REAL)(y.bottom - y.top)), 1, 1);
        g.FillRectangle(&SolidBrush(C(212, 208, 200)), RectF((REAL)n.left, (REAL)n.top, (REAL)(n.right - n.left), (REAL)(n.bottom - n.top)));
        g.DrawRectangle(&Pen(C(80, 80, 80), 1), RectF((REAL)n.left, (REAL)n.top, (REAL)(n.right - n.left - 1), (REAL)(n.bottom - n.top - 1)));
        Txt(g, L"否(N)", fSmall, C(20, 20, 20), RectF((REAL)n.left, (REAL)n.top, (REAL)(n.right - n.left), (REAL)(n.bottom - n.top)), 1, 1);
    }
}
static void DrawIEBtn(Graphics& g, const RECT& r, const std::wstring& label, const std::wstring& glyph, bool hv) {
    RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    if (hv) { SolidBrush hb(C(232, 234, 240)); g.FillRectangle(&hb, rr); StrokeRound(g, rr, P(2), C(150, 165, 190), 0.8f); }
    Txt(g, glyph, fUIB, C(30, 32, 36), RectF(rr.X + P(4), rr.Y + P(2), (REAL)P(18), (REAL)P(20)), 1, 1);
    Txt(g, label, fSmall, C(30, 32, 36), RectF(rr.X + P(20), rr.Y + P(6), rr.Width - P(22), (REAL)P(18)), 0, 1, true);
}

static std::wstring IECurrentTitle(XpWindow& w) {
    if (w.ieKind == 0) return L"Internet Explorer 7: Home";
    if (w.ieKind == 8) return L"好123 网址大全";
    if (w.ieKind == 7) return L"无法显示该网页";
    if (w.ieKind == 5) return L"无法访问此网站";
    if (w.ieKind == 9) return w.ieArticle;
    if (w.ieKind == 4) return w.ieArticle;
    if (w.ieSite >= 0 && w.ieSite < SITE_COUNT) return SITES[w.ieSite].title;
    return L"Internet Explorer 7";
}

static void DrawEdge(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    // ---------- 第一行：后退 / 前进 / 地址栏 / 搜索框 / 刷新 / 停止 ----------
    RECT cmd = EdgeCmdRect(w);
    RectF cmr((REAL)cmd.left, (REAL)cmd.top, (REAL)(cmd.right - cmd.left), (REAL)(cmd.bottom - cmd.top));
    GradV(g, cmr, { {0,C(252,253,255)},{0.55f,C(238,242,249)},{1,C(226,233,244)} });
    g.DrawLine(&Pen(C(150, 170, 199), 1), PointF(cmr.X, cmr.Y + cmr.Height), PointF(cmr.X + cmr.Width, cmr.Y + cmr.Height));

    bool canBack = (w.ieKind != 0);
    IERoundBtn(g, EdgeBackRect(w), 0, g_hover.kind == 34 && g_hover.a == w.id && g_hover.b == 0, canBack);
    IERoundBtn(g, EdgeFwdRect(w), 1, g_hover.kind == 34 && g_hover.a == w.id && g_hover.b == 1, false);

    // 地址栏
    RECT ad = EdgeAddressRect(w);
    RectF adr((REAL)ad.left, (REAL)ad.top, (REAL)(ad.right - ad.left), (REAL)(ad.bottom - ad.top));
    SolidBrush white(C(255, 255, 255));
    g.FillRectangle(&white, adr);
    g.DrawRectangle(&Pen(w.ieUrlFocus ? C(76, 145, 213) : C(158, 172, 190), 1), RectF(adr.X, adr.Y, adr.Width - 1, adr.Height - 1));
    DrawPng(g, L"ie", RectF(adr.X + P(4), adr.Y + P(3), (REAL)P(15), (REAL)P(15)));
    std::wstring shown = w.ieUrl.empty() ? L"about:blank" : w.ieUrl;
    // 地址栏一律显示成 https（那个年代其实全是 http）
    if (shown.rfind(L"http://", 0) == 0) shown = L"https://" + shown.substr(7);
    Txt(g, shown, fUI, C(24, 24, 28), RectF(adr.X + P(23), adr.Y, adr.Width - P(48), adr.Height), 0, 1, true);
    if (w.ieUrlFocus) {
        int cxp = adr.X + P(23) + (int)w.ieCaret * P(6);
        g.DrawLine(&Pen(C(20, 20, 20), 1), PointF((REAL)cxp, adr.Y + P(4)), PointF((REAL)cxp, adr.Y + adr.Height - P(4)));
        ImeCaretAt(cxp, adr.Y + adr.Height);
    }
    // 地址栏右端的“转到 / 下拉”
    RECT go = EdgeGoRect(w);
    {
        RectF gr((REAL)go.left, (REAL)go.top, (REAL)(go.right - go.left), (REAL)(go.bottom - go.top));
        SolidBrush gb(C(236, 242, 249));
        g.FillRectangle(&gb, gr);
        g.DrawRectangle(&Pen(C(158, 172, 190), 1), RectF(gr.X, gr.Y, gr.Width - 1, gr.Height - 1));
        Pen ap(C(40, 96, 160), P(1.6f));
        float cx = gr.X + gr.Width / 2, cy = gr.Y + gr.Height / 2;
        g.DrawLine(&ap, PointF(cx - PF(3.4f), cy - PF(1.2f)), PointF(cx, cy + PF(2.6f)));
        g.DrawLine(&ap, PointF(cx + PF(3.4f), cy - PF(1.2f)), PointF(cx, cy + PF(2.6f)));
    }

    // 搜索框
    RECT sbf = EdgeSearchBoxRect(w);
    RectF sbr((REAL)sbf.left, (REAL)sbf.top, (REAL)(sbf.right - sbf.left), (REAL)(sbf.bottom - sbf.top));
    SolidBrush sbw(C(255, 255, 255));
    g.FillRectangle(&sbw, sbr);
    g.DrawRectangle(&Pen(C(158, 172, 190), 1), RectF(sbr.X, sbr.Y, sbr.Width - 1, sbr.Height - 1));
    {
        // 放大镜
        Pen mg(C(120, 130, 145), P(1.3f));
        g.DrawEllipse(&mg, RectF(sbr.X + P(6), sbr.Y + P(7), P(10), P(10)));
        g.DrawLine(&mg, PointF(sbr.X + P(15), sbr.Y + P(16)), PointF(sbr.X + P(19), sbr.Y + P(20)));
        Txt(g, L"Google", fUI, C(150, 156, 165), RectF(sbr.X + P(24), sbr.Y, sbr.Width - P(30), sbr.Height), 0, 1);
    }
    IERoundBtn(g, EdgeRefreshRect(w), 2, g_hover.kind == 34 && g_hover.a == w.id && g_hover.b == 2, true);
    IERoundBtn(g, EdgeStopRect(w), 3, g_hover.kind == 34 && g_hover.a == w.id && g_hover.b == 3, true);

    // ---------- 第二行：标签栏 ----------
    RECT tb = EdgeTabRect(w);
    RectF tbr((REAL)tb.left, (REAL)tb.top, (REAL)(tb.right - tb.left), (REAL)(tb.bottom - tb.top));
    GradV(g, tbr, { {0,C(214,231,247)},{1,C(233,242,251)} });
    g.DrawLine(&Pen(C(150, 170, 199), 1), PointF(tbr.X, tbr.Y + tbr.Height), PointF(tbr.X + tbr.Width, tbr.Y + tbr.Height));
    {
        RECT t0 = EdgeOneTabRect(w, 0);
        RectF t0r((REAL)t0.left, (REAL)t0.top, (REAL)(t0.right - t0.left), (REAL)(t0.bottom - t0.top));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        GraphicsPath tp; tp.AddArc(t0r.X, t0r.Y, (REAL)P(7), (REAL)P(7), 180.0f, 90.0f);
        tp.AddArc(t0r.X + t0r.Width - (REAL)P(7), t0r.Y, (REAL)P(7), (REAL)P(7), 270.0f, 90.0f);
        tp.AddLine(t0r.X + t0r.Width, t0r.Y + t0r.Height, t0r.X, t0r.Y + t0r.Height);
        tp.CloseFigure();
        SolidBrush tbw(C(255, 255, 255));
        g.FillPath(&tbw, &tp);
        g.DrawPath(&Pen(C(140, 162, 190), 1), &tp);
        DrawPng(g, L"ie", RectF(t0r.X + P(7), t0r.Y + P(5), (REAL)P(14), (REAL)P(14)));
        Txt(g, IECurrentTitle(w), fSmall, C(30, 32, 36),
            RectF(t0r.X + P(25), t0r.Y, t0r.Width - P(52), t0r.Height), 0, 1, true);
        Txt(g, L"✕", fSmall, C(90, 96, 104), RectF(t0r.X + t0r.Width - P(22), t0r.Y, (REAL)P(18), t0r.Height), 1, 1);
        // “+ 新建标签页”
        RECT nt = EdgeNewTabRect(w);
        RectF ntr((REAL)nt.left, (REAL)nt.top, (REAL)(nt.right - nt.left), (REAL)(nt.bottom - nt.top));
        bool hv = (g_hover.kind == 47 && g_hover.a == w.id);
        if (hv) { SolidBrush hb(C(255, 255, 255, 170)); g.FillRectangle(&hb, ntr); }
        Txt(g, L"+", fUIB, hv ? C(20, 90, 170) : C(70, 90, 120), ntr, 1, 1);
        Txt(g, L"快速标签", fSmall, C(80, 96, 118), RectF(ntr.X + P(28), ntr.Y, (REAL)P(70), ntr.Height), 0, 1);
    }

    // ---------- 第三行：收藏中心 / 添加 / 页面 / 工具 ----------
    RECT tl = EdgeToolRect(w);
    RectF tlr((REAL)tl.left, (REAL)tl.top, (REAL)(tl.right - tl.left), (REAL)(tl.bottom - tl.top));
    FillRect(g, tlr, C(246, 249, 253));
    g.DrawLine(&Pen(C(150, 170, 199), 1), PointF(tlr.X, tlr.Y + tlr.Height), PointF(tlr.X + tlr.Width, tlr.Y + tlr.Height));
    {
        const wchar_t* labs[4] = { L"收藏中心", L"添加到收藏夹", L"页面(P)", L"工具(T)" };
        const wchar_t* gl[4] = { L"★", L"⊕", L"▤", L"⚙" };
        for (int i = 0; i < 4; ++i) {
            RECT b = EdgeCmdBtnRect(w, i);
            RectF br((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top));
            bool hv = (g_hover.kind == 48 && g_hover.a == w.id && g_hover.b == i);
            if (hv) { SolidBrush hb(C(219, 232, 247)); g.FillRectangle(&hb, br); g.DrawRectangle(&Pen(C(150, 175, 205), 1), RectF(br.X, br.Y, br.Width - 1, br.Height - 1)); }
            Txt(g, gl[i], fUI, i == 0 ? C(210, 150, 20) : C(60, 70, 85), RectF(br.X + P(6), br.Y, (REAL)P(16), br.Height), 1, 1);
            Txt(g, labs[i], fSmall, C(40, 44, 52), RectF(br.X + P(24), br.Y, br.Width - P(26), br.Height), 0, 1, true);
        }
        // 右侧：页面缩放比例
        Txt(g, L"100%", fSmall, C(90, 96, 104), RectF(tlr.X + tlr.Width - P(60), tlr.Y, (REAL)P(52), tlr.Height), 2, 1);
    }

    // ---------- 页面 ----------
    RECT pg = EdgePageRect(w);
    RectF pgr((REAL)pg.left, (REAL)pg.top, (REAL)(pg.right - pg.left), (REAL)(pg.bottom - pg.top));
    SolidBrush pageBg(C(255, 255, 255));
    g.FillRectangle(&pageBg, pgr);
    GraphicsState st = g.Save();
    g.SetClip(pgr);
    DrawEdgePage(g, w);
    g.Restore(st);

    // ---------- 状态栏 ----------
    RECT sb = EdgeStatusRect(w);
    RectF sbr2((REAL)sb.left, (REAL)sb.top, (REAL)(sb.right - sb.left), (REAL)(sb.bottom - sb.top));
    GradV(g, sbr2, { {0,C(246,249,253)},{1,C(230,237,246)} });
    g.DrawLine(&Pen(C(150, 170, 199), 1), PointF((REAL)sb.left, (REAL)sb.top), PointF((REAL)sb.right, (REAL)sb.top));
    DrawPng(g, L"ie", RectF((REAL)(sb.left + P(6)), (REAL)(sb.top + P(3)), (REAL)P(15), (REAL)P(15)));
    Txt(g, w.ieStatus, fSmall, C(40, 44, 52), RectF((REAL)sb.left + P(26), (REAL)sb.top, (REAL)P(600), (REAL)(sb.bottom - sb.top)), 0, 1, true);
    // 右侧：本地区域 + 缩放
    Txt(g, L"Internet | 受保护模式: 关", fSmall, C(70, 76, 86),
        RectF((REAL)(sb.right - P(300)), (REAL)sb.top, (REAL)P(190), (REAL)(sb.bottom - sb.top)), 2, 1);
    {
        RectF zr((REAL)(sb.right - P(104)), (REAL)(sb.top + P(2)), (REAL)P(72), (REAL)(sb.bottom - sb.top - P(4)));
        Txt(g, L"100%", fSmall, C(50, 56, 66), zr, 0, 1);
        Pen mg(C(80, 90, 100), P(1.2f));
        g.DrawEllipse(&mg, RectF(zr.X + P(40), zr.Y + P(4), P(9), P(9)));
        g.DrawLine(&mg, PointF(zr.X + P(48), zr.Y + P(12)), PointF(zr.X + P(52), zr.Y + P(16)));
    }
}
// ================= Windows 应用商店 =================
struct StoreApp { std::wstring name; std::wstring size; std::wstring desc; int icon; int cat; };
static StoreApp STORE_APPS[] = {
    { L"QQ飞车",        L"1.2 GB", L"漂移竞速，网吧必备",    IC_MEDIA,  0 },
    { L"QQ炫舞",        L"860 MB", L"跟着节拍跳舞",          IC_MUSIC,  0 },
    { L"泡泡堂",        L"120 MB", L"放泡泡炸对手",          IC_MINE,   0 },
    { L"传奇世界",      L"1.8 GB", L"沙巴克等你来战",        IC_DRIVE,  0 },
    { L"反恐精英 1.6",  L"640 MB", L"de_dust2 不见不散",     IC_IE,     0 },
    { L"梦幻西游",      L"2.1 GB", L"回合制经典",            IC_FOLDER, 0 },
    { L"劲舞团",        L"950 MB", L"八键连按",              IC_MUSIC,  0 },
    { L"浩方对战平台",  L"36 MB",  L"联机对战大厅",          IC_NET,    1 },
    { L"酷狗音乐",      L"48 MB",  L"听歌识曲的祖师爷",      IC_MUSIC,  1 },
    { L"千千静听",      L"12 MB",  L"最小巧的本地播放器",    IC_MEDIA,  1 },
    { L"暴风影音",      L"56 MB",  L"什么格式都能放",        IC_MEDIA,  1 },
    { L"迅雷 5",        L"22 MB",  L"下载速度全靠它",        IC_DRIVE,  1 },
    { L"WinRAR",        L"3 MB",   L"解压缩神器",            IC_FOLDER, 1 },
    { L"QQ空间",        L"78 MB",  L"装扮你的小窝",          IC_QQ,     1 },
    { L"4399小游戏盒",  L"18 MB",  L"网页小游戏合集",        IC_IE,     1 },
    { L"联众世界",      L"64 MB",  L"下棋打牌的地方",        IC_NET,    1 },
};
static const int STORE_COUNT = 16;
static std::vector<int> g_storeInst;   // 0 未装 1 已装

static RECT StoreHeadRect(const XpWindow& w) {
    RECT c = ContentRect(w); return MkRect(c.left, c.top, c.right - c.left, P(56));
}
static RECT StoreNavRect(const XpWindow& w) {
    RECT c = ContentRect(w); return MkRect(c.left, c.top + P(56), P(150), c.bottom - c.top - P(56) - P(24));
}
static RECT StoreListRect(const XpWindow& w) {
    RECT c = ContentRect(w); return MkRect(c.left + P(150), c.top + P(56), c.right - c.left - P(150), c.bottom - c.top - P(56) - P(24));
}
static RECT StoreStatusRect(const XpWindow& w) {
    RECT c = ContentRect(w); return MkRect(c.left, c.bottom - P(24), c.right - c.left, P(24));
}
static RECT StoreCatRect(const XpWindow& w, int i) {
    RECT n = StoreNavRect(w); return MkRect(n.left + P(8), n.top + P(46) + i * P(34), (n.right - n.left) - P(16), P(30));
}
static RECT StoreCardRect(const XpWindow& w, int i) {
    RECT l = StoreListRect(w);
    int cw = P(186), chh = P(96), gapx = P(10), gapy = P(10);
    int cols = 4;
    int x0 = l.left + P(12) + (i % cols) * (cw + gapx);
    int y0 = l.top + P(12) + (i / cols) * (chh + gapy);
    return MkRect(x0, y0, cw, chh);
}
static int StoreVisibleCount(const XpWindow& w) {
    int h = (StoreListRect(w).bottom - StoreListRect(w).top) - P(20);
    int rows = h / (P(96) + P(10));
    return rows * 4;
}
static bool StoreFiltered(int i, int cat) {
    if (cat == 0) return true;
    if (cat == 1) return STORE_APPS[i].cat == 1;
    if (cat == 2) return STORE_APPS[i].icon == IC_MUSIC || STORE_APPS[i].icon == IC_MEDIA;
    if (cat == 3) return (i < (int)g_storeInst.size() && g_storeInst[i] != 0);
    return true;
}
// 屏幕上第 k 张卡片 -> 应用索引
static int StoreCardApp(int k, int cat) {
    int seen = 0;
    for (int i = 0; i < STORE_COUNT; ++i) {
        if (!StoreFiltered(i, cat)) continue;
        if (seen == k) return i;
        ++seen;
    }
    return -1;
}

static void DrawStore(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    // 顶部
    RECT hd = StoreHeadRect(w);
    RectF hdr((REAL)hd.left, (REAL)hd.top, (REAL)(hd.right - hd.left), (REAL)(hd.bottom - hd.top));
    GradV(g, hdr, { {0,C(24,90,190)},{1,C(12,58,140)} });
    DrawPng(g, L"store", RectF(hdr.X + P(16), hdr.Y + P(12), (REAL)P(32), (REAL)P(32)));
    Txt(g, L"Windows 应用商店", fBig, C(255, 255, 255), RectF(hdr.X + P(56), hdr.Y, (REAL)P(300), hdr.Height), 0, 1);
    Txt(g, L"2004 年精选软件 · 下载后自动安装", fSmall, C(200, 220, 250),
        RectF(hdr.X + P(58), hdr.Y + P(28), (REAL)P(320), (REAL)P(18)), 0, 1);
    RectF sbox(hdr.X + hdr.Width - P(250), hdr.Y + P(14), (REAL)P(230), (REAL)P(26));
    SolidBrush wb(C(255, 255, 255));
    g.FillRectangle(&wb, sbox);
    StrokeRound(g, sbox, P(13), C(255, 255, 255), 1.0f);
    Txt(g, L"搜索应用、游戏…", fSmall, C(140, 144, 150), RectF(sbox.X + P(12), sbox.Y, sbox.Width - P(20), sbox.Height), 0, 1, true);

    // 左侧分类
    RECT nav = StoreNavRect(w);
    SolidBrush navBg(C(244, 246, 250)); g.FillRectangle(&navBg, RectF((REAL)nav.left, (REAL)nav.top, (REAL)(nav.right - nav.left), (REAL)(nav.bottom - nav.top)));
    g.DrawLine(&Pen(C(214, 220, 230), 1), PointF((REAL)nav.right, (REAL)nav.top), PointF((REAL)nav.right, (REAL)nav.bottom));
    Txt(g, L"应用分类", fUI, C(60, 62, 66), RectF((REAL)(nav.left + P(12)), (REAL)(nav.top + P(12)), (REAL)P(120), (REAL)P(20)), 0, 0);
    const wchar_t* cats[4] = { L"全部应用", L"游戏专区", L"音乐影视", L"已安装" };
    for (int i = 0; i < 4; ++i) {
        RECT r = StoreCatRect(w, i);
        bool sel = (w.storeCat == i);
        if (sel) { SolidBrush cbg(C(214, 230, 250)); g.FillRectangle(&cbg, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top))); }
        Txt(g, cats[i], fUI, sel ? C(12, 60, 150) : C(50, 52, 56),
            RectF((REAL)(r.left + P(12)), (REAL)r.top, (REAL)(r.right - r.left - P(16)), (REAL)(r.bottom - r.top)), 0, 1);
        if (sel) { SolidBrush lb(C(20, 100, 200)); g.FillRectangle(&lb, RectF((REAL)r.left, (REAL)r.top, (REAL)P(3), (REAL)(r.bottom - r.top))); }
    }

    // 卡片区
    RECT lst = StoreListRect(w);
    SolidBrush listBg(C(238, 241, 246)); g.FillRectangle(&listBg, RectF((REAL)lst.left, (REAL)lst.top, (REAL)(lst.right - lst.left), (REAL)(lst.bottom - lst.top)));
    int shown = StoreVisibleCount(w);
    int k = 0;
    for (int i = 0; i < STORE_COUNT && k < shown; ++i) {
        if (!StoreFiltered(i, w.storeCat)) continue;
        if (w.storeCat == 3 && i > 0) { /* 已安装只显示装过的 */ }
        RECT cr = StoreCardRect(w, k);
        RectF card((REAL)cr.left, (REAL)cr.top, (REAL)(cr.right - cr.left), (REAL)(cr.bottom - cr.top));
        bool sel = (w.storeSel == i);
        SolidBrush cardBg(C(255, 255, 255)); g.FillRectangle(&cardBg, card);
        StrokeRound(g, card, P(4), sel ? C(20, 110, 210) : C(206, 212, 222), sel ? 1.6f : 0.8f);
        DrawIcon(g, STORE_APPS[i].icon, RectF(card.X + P(12), card.Y + P(12), (REAL)P(40), (REAL)P(40)));
        Txt(g, STORE_APPS[i].name, fUI, C(24, 26, 30), RectF(card.X + P(60), card.Y + P(10), card.Width - P(66), (REAL)P(20)), 0, 0, true);
        Txt(g, STORE_APPS[i].size, fSmall, C(120, 124, 130), RectF(card.X + P(60), card.Y + P(30), card.Width - P(66), (REAL)P(16)), 0, 0, true);
        Txt(g, STORE_APPS[i].desc, fSmall, C(90, 94, 100), RectF(card.X + P(12), card.Y + P(56), card.Width - P(24), (REAL)P(18)), 0, 0, true);
        RECT br = MkRect(cr.right - P(66), cr.bottom - P(30), P(56), P(22));
        bool inst = (i < (int)g_storeInst.size() && g_storeInst[i]);
        bool downloading = (w.storeProg >= 0 && w.storeApp == i);
        RectF brr((REAL)br.left, (REAL)br.top, (REAL)(br.right - br.left), (REAL)(br.bottom - br.top));
        if (inst) {
            Txt(g, L"已安装", fSmall, C(40, 130, 60), brr, 1, 1);
        } else if (downloading) {
            SolidBrush progBg(C(232, 236, 242)); g.FillRectangle(&progBg, brr);
            RectF fillr(brr.X, brr.Y, brr.Width * (w.storeProg / 100.0f), brr.Height);
            SolidBrush progFg(C(70, 165, 80)); g.FillRectangle(&progFg, fillr);
            wchar_t buf[32]; swprintf_s(buf, L"%d%%", w.storeProg);
            Txt(g, buf, fSmall, C(20, 40, 20), brr, 1, 1);
        } else {
            GradV(g, brr, { {0,C(120,195,255)},{1,C(30,110,210)} });
            StrokeRound(g, brr, P(3), C(255, 255, 255, 140), 0.6f);
            Txt(g, L"下载", fSmall, C(255, 255, 255), brr, 1, 1);
        }
        ++k;
    }

    // 状态栏
    RECT stb = StoreStatusRect(w);
    SolidBrush stbBg(C(246, 247, 249)); g.FillRectangle(&stbBg, RectF((REAL)stb.left, (REAL)stb.top, (REAL)(stb.right - stb.left), (REAL)(stb.bottom - stb.top)));
    g.DrawLine(&Pen(C(214, 216, 220), 1), PointF((REAL)stb.left, (REAL)stb.top), PointF((REAL)stb.right, (REAL)stb.top));
    std::wstring msg = w.storeMsg.empty() ? L"双击卡片即可下载安装；单击卡片选中后再点“下载”按钮也行。" : w.storeMsg;
    RectF stbr((REAL)(stb.left + P(8)), (REAL)stb.top, (REAL)(stb.right - stb.left - P(16)), (REAL)(stb.bottom - stb.top));
    Txt(g, msg, fSmall, C(50, 52, 56), stbr, 0, 1, true);
}

// ================= 宽带连接（PPPoE 拨号） =================
// XP 的“连接 宽带连接”对话框：用户名 / 密码 / 连接 / 属性 / 取消
static RECT BBUserRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(104), c.top + P(76), P(260), P(24));
}
static RECT BBPassRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(104), c.top + P(110), P(260), P(24));
}
static RECT BBChkRect(const XpWindow& w) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(18), c.top + P(145), P(13), P(13));
}
static RECT BBRadioRect(const XpWindow& w, int i) {
    RECT c = ContentRect(w);
    return MkRect(c.left + P(38) + i * P(100), c.top + P(172), P(13), P(13));
}
static RECT BBBtnRect(const XpWindow& w, int i) {
    RECT c = ContentRect(w);
    int bw = P(78), bh = P(26), gap = P(8);
    int y = c.bottom - P(38);
    int x2 = c.right - P(14) - bw;
    int x1 = x2 - gap - bw;
    int x0 = x1 - gap - bw;
    if (i == 0) return MkRect(x0, y, bw, bh);
    if (i == 1) return MkRect(x1, y, bw, bh);
    return MkRect(x2, y, bw, bh);
}
static void BBDrawEdit(Graphics& g, RECT b, const std::wstring& text, bool caret, int caretPos, bool password) {
    FillRect(g, RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top)), C(255, 255, 255));
    Pen bd(C(127, 157, 185), 1);
    g.DrawRectangle(&bd, RectF((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left - 1), (REAL)(b.bottom - b.top - 1)));
    std::wstring show = text;
    if (password) { show.clear(); for (size_t i = 0; i < text.size(); ++i) show += L"\u25CF"; }
    Txt(g, show, fUI, C(20, 20, 20),
        RectF((REAL)(b.left + P(5)), (REAL)(b.top + 3), (REAL)(b.right - b.left - P(10)), (REAL)(b.bottom - b.top - 6)), 0, 0);
    if (caret && g_caretOn) {
        SolidBrush cb(C(0, 0, 0));
        g.FillRectangle(&cb, RectF((REAL)(b.left + P(5) + caretPos * P(8)), (REAL)(b.top + P(3)), 2.0f, (REAL)(b.bottom - b.top - P(6))));
        ImeCaretAt(b.left + P(5) + caretPos * P(8), b.bottom);
    }
}
static void BBDrawButton(Graphics& g, const RECT& b, const std::wstring& label, bool hot, bool on) {
    RectF br((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top));
    if (on && hot) FillRound(g, br, P(3), C(240, 232, 205));
    else if (on) FillRound(g, br, P(3), C(252, 252, 248));
    else FillRound(g, br, P(3), C(238, 238, 234));
    StrokeRound(g, br, P(3), on ? C(112, 112, 108) : C(178, 178, 174), 1);
    Txt(g, label, fUI, on ? C(20, 20, 20) : C(130, 130, 130), br, 1, 1);
}
static void DrawDial(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    int cw = c.right - c.left;
    FillRect(g, RectF((REAL)c.left, (REAL)c.top, (REAL)cw, (REAL)(c.bottom - c.top)), C(236, 233, 216));

    // 顶部：图标 + 标题 + 说明
    DrawIcon(g, IC_BB, RectF((REAL)(c.left + P(14)), (REAL)(c.top + P(12)), (REAL)P(44), (REAL)P(44)));
    std::wstring head = (w.bbState == 1) ? L"正在连接 宽带连接…" : L"宽带连接";
    Txt(g, head, fUIB, C(10, 10, 10),
        RectF((REAL)(c.left + P(68)), (REAL)(c.top + P(14)), (REAL)(cw - P(80)), (REAL)P(22)), 0, 0, true);
    std::wstring sub;
    if (w.bbState == 1) sub = L"正在验证用户名和密码，请稍候。";
    else if (w.bbState == 2) sub = L"已连接。";
    else sub = L"输入您的用户名和密码，然后单击“连接”。";
    Txt(g, sub, fSmall, C(70, 70, 70),
        RectF((REAL)(c.left + P(68)), (REAL)(c.top + P(38)), (REAL)(cw - P(80)), (REAL)P(18)), 0, 0, true);

    // 分隔线
    g.DrawLine(&Pen(C(196, 192, 182), 1), PointF((REAL)(c.left + P(12)), (REAL)(c.top + P(64))),
        PointF((REAL)(c.right - P(12)), (REAL)(c.top + P(64))));

    if (w.bbState == 0) {
        Txt(g, L"用户名(U):", fUI, C(20, 20, 20),
            RectF((REAL)(c.left + P(16)), (REAL)(c.top + P(80)), (REAL)P(84), (REAL)P(20)), 2, 0);
        Txt(g, L"密码(P):", fUI, C(20, 20, 20),
            RectF((REAL)(c.left + P(16)), (REAL)(c.top + P(114)), (REAL)P(84), (REAL)P(20)), 2, 0);
        BBDrawEdit(g, BBUserRect(w), w.bbUser, w.bbField == 0, w.bbUserCaret, false);
        BBDrawEdit(g, BBPassRect(w), w.bbPass, w.bbField == 1, w.bbPassCaret, true);

        RECT ck = BBChkRect(w);
        FillRect(g, RectF((REAL)ck.left, (REAL)ck.top, (REAL)(ck.right - ck.left), (REAL)(ck.bottom - ck.top)), C(255, 255, 255));
        Pen cb(C(112, 112, 108), 1);
        g.DrawRectangle(&cb, RectF((REAL)ck.left, (REAL)ck.top, (REAL)(ck.right - ck.left - 1), (REAL)(ck.bottom - ck.top - 1)));
        g.DrawLine(&cb, PointF((REAL)(ck.left + 2), (REAL)(ck.top + 6)), PointF((REAL)(ck.left + 5), (REAL)(ck.bottom - 3)));
        g.DrawLine(&cb, PointF((REAL)(ck.left + 5), (REAL)(ck.bottom - 3)), PointF((REAL)(ck.right - 2), (REAL)(ck.top + 2)));
        Txt(g, L"为下面用户保存用户名和密码(S)", fUI, C(20, 20, 20),
            RectF((REAL)(ck.right + P(4)), (REAL)(ck.top - 3), (REAL)P(240), (REAL)P(18)), 0, 0, true);

        const wchar_t* radios[2] = { L"仅我(S)", L"任何人(A)" };
        for (int i = 0; i < 2; ++i) {
            RECT rr = BBRadioRect(w, i);
            RectF rrf((REAL)rr.left, (REAL)rr.top, (REAL)(rr.right - rr.left), (REAL)(rr.bottom - rr.top));
            SolidBrush wb(C(255, 255, 255)); g.FillEllipse(&wb, rrf);
            Pen rb(C(112, 112, 108), 1); g.DrawEllipse(&rb, rrf);
            if (i == 0) {
                REAL dd = rrf.Width - P(6);
                SolidBrush db(C(20, 20, 20));
                g.FillEllipse(&db, RectF(rrf.X + P(3), rrf.Y + P(3), dd, dd));
            }
            Txt(g, radios[i], fUI, C(20, 20, 20),
                RectF((REAL)(rr.right + P(3)), (REAL)(rr.top - 3), (REAL)P(80), (REAL)P(18)), 0, 0, true);
        }
        Txt(g, L"提示：账号已经填好了，密码随便输（比如 123456），点“连接”就能上网。", fSmall, C(96, 96, 96),
            RectF((REAL)(c.left + P(16)), (REAL)(c.top + P(198)), (REAL)(cw - P(32)), (REAL)P(32)), 0, 0, true, true);
        if (!w.bbErr.empty()) {
            Txt(g, w.bbErr, fSmall, C(190, 30, 30),
                RectF((REAL)(c.left + P(16)), (REAL)(c.top + P(226)), (REAL)(cw - P(32)), (REAL)P(18)), 0, 0, true);
        }
    } else if (w.bbState == 1) {
        DWORD el = GetTickCount() - (DWORD)w.bbTick;
        std::wstring step = (el < 900) ? L"正在拨号 80000805…"
                          : (el < 1800) ? L"正在验证用户名和密码…"
                          : L"正在注册您的电脑…";
        Txt(g, step, fUI, C(20, 20, 20),
            RectF((REAL)(c.left + P(16)), (REAL)(c.top + P(96)), (REAL)(cw - P(32)), (REAL)P(20)), 1, 0);
        RECT pb = MkRect(c.left + P(16), c.top + P(126), cw - P(32), P(16));
        FillRect(g, RectF((REAL)pb.left, (REAL)pb.top, (REAL)(pb.right - pb.left), (REAL)(pb.bottom - pb.top)), C(255, 255, 255));
        Pen pbd(C(132, 158, 182), 1);
        g.DrawRectangle(&pbd, RectF((REAL)pb.left, (REAL)pb.top, (REAL)(pb.right - pb.left - 1), (REAL)(pb.bottom - pb.top - 1)));
        const int nb = 10;
        int segW = (pb.right - pb.left - P(4)) / nb;
        int lead = (int)(el / 130) % (nb + 3);
        for (int i = 0; i < nb; ++i) {
            if (i > lead) break;
            FillRect(g, RectF((REAL)(pb.left + P(2) + i * segW), (REAL)(pb.top + P(2)), (REAL)(segW - P(2)), (REAL)(pb.bottom - pb.top - P(4))),
                C(49, 106, 197));
        }
        Txt(g, L"连接中…（点“取消”可以中断）", fSmall, C(96, 96, 96),
            RectF((REAL)(c.left + P(16)), (REAL)(c.top + P(154)), (REAL)(cw - P(32)), (REAL)P(18)), 1, 0);
    } else {
        DWORD sec = (DWORD)((GetTickCount() - (DWORD)w.bbTick) / 1000);
        wchar_t dur[32];
        swprintf_s(dur, L"%02u:%02u:%02u", (unsigned)(sec / 3600), (unsigned)((sec / 60) % 60), (unsigned)(sec % 60));
        struct Row { const wchar_t* k; std::wstring v; };
        std::vector<Row> rows;
        rows.push_back({ L"状态(Z):", L"已连接" });
        rows.push_back({ L"设备:", L"WAN Miniport (PPPOE)" });
        rows.push_back({ L"持续时间:", dur });
        rows.push_back({ L"速度:", L"100.0 Mbps" });
        rows.push_back({ L"发送:", L"12,884 字节" });
        rows.push_back({ L"接收:", L"186,996 字节" });
        int y = c.top + P(76);
        for (auto& r : rows) {
            Txt(g, r.k, fUI, C(80, 80, 80), RectF((REAL)(c.left + P(16)), (REAL)y, (REAL)P(86), (REAL)P(18)), 2, 0);
            Txt(g, r.v, fUI, C(20, 20, 20), RectF((REAL)(c.left + P(112)), (REAL)y, (REAL)P(240), (REAL)P(18)), 0, 0, true);
            y += P(22);
        }
        Txt(g, L"连接已建立，可以打开 Internet Explorer 上网了。", fSmall, C(50, 110, 60),
            RectF((REAL)(c.left + P(16)), (REAL)(c.top + P(214)), (REAL)(cw - P(32)), (REAL)P(18)), 0, 0, true);
    }

    // 按钮
    const wchar_t* labels[3];
    if (w.bbState == 0) { labels[0] = L"连接(C)"; labels[1] = L"属性(P)"; labels[2] = L"取消"; }
    else if (w.bbState == 1) { labels[0] = L"连接(C)"; labels[1] = L"属性(P)"; labels[2] = L"取消"; }
    else { labels[0] = L"断开(D)"; labels[1] = L"属性(P)"; labels[2] = L"关闭"; }
    for (int i = 0; i < 3; ++i) {
        RECT br = BBBtnRect(w, i);
        bool hot = (g_hover.kind == 17 && g_hover.a == w.id && g_hover.b == i);
        bool on = !(w.bbState == 1 && i != 2);
        BBDrawButton(g, br, labels[i], hot, on);
    }
}

// ================= 内容分发 =================
static void Balloon(const std::wstring& title, const std::wstring& text) {
    g_balloonTitle = title;
    g_balloonText = text;
    g_balloonTick = GetTickCount();
    InvalidateAll();
}

static void BBButton(XpWindow& w, int i) {
    if (i < 0 || i > 2) return;
    Dbg("BBButton i=" + std::to_string(i) + " state=" + std::to_string(w.bbState));
    if (w.bbState == 1) {                       // 拨号中：只有“取消”有用
        if (i == 2) {
            w.bbState = 0;
            w.bbErr = L"拨号已取消。";
            if (g_hwnd) KillTimer(g_hwnd, 3);
            Snd(L"click.wav");
        } else {
            Snd(L"ding.wav");
        }
        InvalidateAll();
        return;
    }
    if (w.bbState == 2) {                       // 已连接状态窗
        if (i == 0) {                           // 断开
            g_online = false;
            g_onlineTick = 0;
            w.bbState = 0;
            w.title = L"连接 宽带连接";
            w.bbField = 0;
            Snd(L"logoff.wav");
            Balloon(L"宽带连接", L"已断开连接。");
        } else if (i == 1) {
            Snd(L"ding.wav");
        } else {
            CloseWin(w.id);
        }
        InvalidateAll();
        return;
    }
    // 待连接：连接 / 属性 / 取消
    if (i == 0) {
        std::wstring u = ConTrim(w.bbUser);
        if (u.empty()) { w.bbErr = L"请输入用户名。"; w.bbField = 0; Snd(L"error.wav"); InvalidateAll(); return; }
        if (w.bbPass.empty()) { w.bbErr = L"密码不能为空。"; w.bbField = 1; Snd(L"error.wav"); InvalidateAll(); return; }
        w.bbErr.clear();
        w.bbField = -1;
        w.bbState = 1;
        w.bbTick = (int)GetTickCount();
        Snd(L"click.wav");
        if (g_hwnd) SetTimer(g_hwnd, 3, 110, nullptr);
    } else if (i == 1) {
        Snd(L"ding.wav");
    } else {
        CloseWin(w.id);
    }
    InvalidateAll();
}
// 当年那种红圆白叉的错误图标（XP 消息框标准图标）
static void DrawErrorIcon(Graphics& g, const RectF& r) {
    REAL d = (std::min)(r.Width, r.Height);
    RectF c(r.X + (r.Width - d) / 2.0f, r.Y + (r.Height - d) / 2.0f, d, d);
    GraphicsPath p;
    p.AddEllipse(c.X, c.Y, d, d);
    LinearGradientBrush lb(RectF(c.X, c.Y, d, d), C(248, 96, 86), C(178, 16, 16), LinearGradientModeVertical);
    g.FillPath(&lb, &p);
    g.DrawPath(&Pen(C(120, 8, 8), 1.0f), &p);
    // 白色粗叉
    Pen x(C(255, 255, 255), d * 0.11f);
    REAL a = d * 0.26f;
    g.DrawLine(&x, PointF(c.X + d / 2 - a, c.Y + d / 2 - a), PointF(c.X + d / 2 + a, c.Y + d / 2 + a));
    g.DrawLine(&x, PointF(c.X + d / 2 + a, c.Y + d / 2 - a), PointF(c.X + d / 2 - a, c.Y + d / 2 + a));
    // 左上高光
    GraphicsPath hl;
    hl.AddEllipse(c.X + d * 0.12f, c.Y + d * 0.08f, d * 0.42f, d * 0.30f);
    SolidBrush hb(C(255, 255, 255, 46));
    g.FillPath(&hb, &hl);
}

static void DrawWindowContent(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    GraphicsState st = g.Save();
    g.SetClip(RectF((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top)));
    switch (w.app) {
    case APP_NOTEPAD:  DrawNotepad(g, w); break;
    case APP_EXPLORER: DrawExplorer(g, w); break;
    case APP_MINES:    DrawMines(g, w); break;
    case APP_ABOUT:    DrawAbout(g, w); break;
    case APP_RUN:      DrawRun(g, w); break;
    case APP_SHUTDOWN: DrawShutdownDialog(g, w); break;
    case APP_CONSOLE:
    case APP_POWERSHELL: DrawConsole(g, w); break;
    case APP_QQ:       DrawQQ(g, w); break;
    case APP_QQCHAT:   DrawQQChat(g, w); break;
    case APP_QQLOGIN:  DrawQQLogin(g, w); break;
    case APP_IE:     DrawEdge(g, w); break;
    case APP_STORE:    DrawStore(g, w); break;
    case APP_DIALUP:   DrawDial(g, w); break;
    case APP_PRODUCT:  DrawProduct(g, w); break;
    }
    g.Restore(st);
}

// ================= 桌面 =================
struct DeskIcon { std::wstring name; int icon; int action; };
static const DeskIcon DESK_ICONS[] = {
    { L"回收站",         IC_RECYCLE, 1 },
    { L"我的电脑",       IC_MYCOMP,  2 },
    { L"我的文档",       IC_DOCS,    3 },
    { L"Internet Explorer", IC_IE,   7 },
    { L"网上邻居",       IC_NET,     5 },
    { L"腾讯QQ2004",     IC_QQ,      6 },
    { L"宽带连接",       IC_BB,      8 },
};
static const int DESK_ICON_COUNT = (int)(sizeof(DESK_ICONS) / sizeof(DESK_ICONS[0]));

// 每列摆几个图标：按屏幕高度算（原来写死 5 个，1080p 下第 6 个就折到第二列，下面留一大片空）
static int DeskIconRows() {
    int rows = (g_H - TaskbarH() - P(10)) / P(80);
    if (rows < 1) rows = 1;
    if (rows > 14) rows = 14;
    return rows;
}
static RECT DeskIconRect(int idx) {
    int cw = P(76), chh = P(80);
    auto it = g_deskPos.find(idx);
    if (it != g_deskPos.end()) return MkRect(it->second.x, it->second.y, cw, chh);
    int rows = DeskIconRows();
    int x = P(8) + (idx / rows) * cw;
    int y = P(6) + (idx % rows) * chh;
    return MkRect(x, y, cw, chh);
}

// 壁纸预缩放：只在启动或改分辨率时做一次双三次重采样，之后每帧就是一次整块位图拷贝
static void BuildWallCache() {
    if (g_wallCache) { delete g_wallCache; g_wallCache = nullptr; }
    g_wallCacheW = g_W; g_wallCacheH = g_H;
    if (!g_wall || g_wall->GetLastStatus() != Ok || g_W <= 0 || g_H <= 0) return;
    Bitmap* bmp = new Bitmap(g_W, g_H, PixelFormat32bppPARGB);
    if (!bmp || bmp->GetLastStatus() != Ok) { delete bmp; return; }
    Graphics cg(bmp);
    cg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    cg.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    REAL sw = (REAL)g_wall->GetWidth(), sh = (REAL)g_wall->GetHeight();
    REAL sc = (std::max)((REAL)g_W / sw, (REAL)g_H / sh);
    REAL w = sw * sc, h = sh * sc;
    cg.DrawImage(g_wall, RectF(((REAL)g_W - w) / 2.0f, ((REAL)g_H - h) / 2.0f, w, h), 0, 0, sw, sh, UnitPixel);
    g_wallCache = bmp;
}

static void DrawWallpaper(Graphics& g) {
    if (g_wallCacheW != g_W || g_wallCacheH != g_H) BuildWallCache();
    if (g_wallCache) {
        g.DrawImage(g_wallCache, 0, 0, g_W, g_H);
        return;
    }
    if (g_wall && g_wall->GetLastStatus() == Ok) {
        REAL sw = (REAL)g_wall->GetWidth(), sh = (REAL)g_wall->GetHeight();
        REAL sc = (std::max)((REAL)g_W / sw, (REAL)g_H / sh);
        REAL w = sw * sc, h = sh * sc;
        g.DrawImage(g_wall, RectF(((REAL)g_W - w) / 2.0f, ((REAL)g_H - h) / 2.0f, w, h),
            0, 0, sw, sh, UnitPixel);
    } else {
        GradV(g, RectF(0, 0, (REAL)g_W, (REAL)(g_H - TaskbarH())),
            { {0,C(38,110,200)},{0.55f,C(120,180,235)},{1,C(80,160,90)} });
    }
}
static RECT DeskExtraRect(int k);

// 真机选中图标时，文字那一块压成实心蓝、字变白（图标本身只蒙一层淡蓝）
static void DeskIconTextBand(Graphics& g, const RECT& r, const std::wstring& name) {
    RectF sz(0, 0, 0, 0);
    g.MeasureString(name.c_str(), -1, fSmall, RectF(0, 0, 4000.0f, 400.0f), &sz);
    int availW = r.right - r.left - P(8);
    int nLine = (sz.Width > (REAL)availW) ? 2 : 1;
    int lh = P(15);
    int bh = nLine * lh + P(2);
    int bandTop = r.top + P(51) + (P(28) - bh) / 2;
    FillRect(g, RectF((REAL)(r.left + P(3)), (REAL)bandTop, (REAL)(r.right - r.left - P(6)), (REAL)bh), C(49, 106, 197));
}

static void DrawDesktop(Graphics& g) {
    DrawWallpaper(g);
    // 桌面图标（被“显示桌面图标”关掉时整片不画）
    for (int i = 0; !g_deskIconsHidden && i < DESK_ICON_COUNT; ++i) {
        RECT r = DeskIconRect(i);
        bool sel = g_deskSel.count(i) > 0;
        bool hov = (g_hover.kind == 3 && g_hover.a == i) && !sel;
        if (sel || hov) {
            RectF rr((REAL)r.left + P(4), (REAL)r.top + P(2), (REAL)(r.right - r.left - P(8)), (REAL)(r.bottom - r.top - P(4)));
            FillRound(g, rr, P(3), sel ? C(60, 130, 215, 62) : C(60, 130, 215, 38));
            StrokeRound(g, rr, P(3), sel ? C(190, 214, 245, 90) : C(190, 214, 245, 55), 1);
        }
        if (sel) DeskIconTextBand(g, r, DESK_ICONS[i].name);
        DrawIcon(g, DESK_ICONS[i].icon, RectF((REAL)(r.left + (r.right - r.left - P(48)) / 2), (REAL)(r.top + P(2)), (REAL)P(48), (REAL)P(48)));
        TxtShadow(g, DESK_ICONS[i].name, fSmall, C(255, 255, 255),
            RectF((REAL)r.left, (REAL)(r.top + P(51)), (REAL)(r.right - r.left), (REAL)P(28)), 1, 0, true);
    }
    // 从应用商店真正下载到桌面的程序
    for (int k = 0; k < (int)g_deskApps.size(); ++k) {
        if (g_deskIconsHidden) break;
        int app = g_deskApps[k];
        if (app < 0 || app >= STORE_COUNT) continue;
        int idx = DESK_ICON_COUNT + k;
        RECT r = DeskIconRect(idx);
        bool sel = g_deskSel.count(idx) > 0;
        bool hov = (g_hover.kind == 43 && g_hover.a == k) && !sel;
        if (sel || hov) {
            RectF rr((REAL)r.left + P(4), (REAL)r.top + P(2), (REAL)(r.right - r.left - P(8)), (REAL)(r.bottom - r.top - P(4)));
            FillRound(g, rr, P(3), sel ? C(60, 130, 215, 62) : C(60, 130, 215, 38));
            StrokeRound(g, rr, P(3), sel ? C(190, 214, 245, 90) : C(190, 214, 245, 55), 1);
        }
        if (sel) DeskIconTextBand(g, r, STORE_APPS[app].name);
        DrawIcon(g, STORE_APPS[app].icon, RectF((REAL)(r.left + (r.right - r.left - P(48)) / 2), (REAL)(r.top + P(2)), (REAL)P(48), (REAL)P(48)));
        TxtShadow(g, STORE_APPS[app].name, fSmall, C(255, 255, 255),
            RectF((REAL)r.left, (REAL)(r.top + P(51)), (REAL)(r.right - r.left), (REAL)P(28)), 1, 0, true);
    }
    // 框选：XP 是一圈虚线 + 一层淡蓝
    if (g_deskMarquee) {
        int l = (std::min)(g_marqA.x, g_marqB.x), t = (std::min)(g_marqA.y, g_marqB.y);
        int rr2 = (std::max)(g_marqA.x, g_marqB.x), bb = (std::max)(g_marqA.y, g_marqB.y);
        if (rr2 - l > 2 || bb - t > 2) {
            RectF mr((REAL)l, (REAL)t, (REAL)(rr2 - l), (REAL)(bb - t));
            FillRect(g, mr, C(49, 106, 197, 55));
            Pen mp(C(255, 255, 255, 220), 1);
            mp.SetDashStyle(DashStyleDash);
            g.DrawRectangle(&mp, mr);
        }
    }
}

static RECT DeskExtraRect(int k) { return DeskIconRect(DESK_ICON_COUNT + k); }

// ================= 任务栏 =================
static void LayoutTaskbar() {
    RECT tb = TaskbarRect();
    // 真机的开始按钮是顶天立地的：高度等于任务栏，贴着屏幕左边缘，上下不留蓝边
    g_rcStart = MkRect(0, tb.top, P(97), TaskbarH());
    g_rcTray = MkRect(g_W - P(122), tb.top, P(122), TaskbarH());
    g_rcClock = MkRect(g_W - P(70), tb.top + P(2), P(66), TaskbarH() - P(4));

    g_taskBtns.clear();
    int startBtnX = g_rcStart.right + P(8);
    std::vector<int> vis;
    for (auto& w : g_wins) vis.push_back(w.id);
    int n = (int)vis.size();
    int left = startBtnX + P(56);
    int avail = g_rcTray.left - left - P(4);
    if (n > 0 && avail > P(40)) {
        int bw = (std::min)(P(172), avail / n);
        if (bw < P(60)) bw = P(60);
        for (int i = 0; i < n; ++i) {
            RECT r = MkRect(left + i * (bw + P(2)), tb.top + P(4), bw, TaskbarH() - P(8));
            if (r.right > g_rcTray.left - P(2)) break;
            g_taskBtns.push_back({ vis[i], r });
        }
    }
}

static void DrawStartButton(Graphics& g) {
    RECT r = g_rcStart;
    RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    bool hov = (g_hover.kind == 1);
    bool down = g_lbutton && hov;
    float rad = PF(11);
    // 真机 XP 的开始按钮是「左圆右直」：左边两个圆角，右边一刀切平直接接任务栏
    GraphicsPath p;
    p.AddArc(rr.X, rr.Y, rad * 2, rad * 2, 180, 90);
    p.AddLine(PointF(rr.X + rad, rr.Y), PointF(rr.X + rr.Width, rr.Y));
    p.AddLine(PointF(rr.X + rr.Width, rr.Y), PointF(rr.X + rr.Width, rr.Y + rr.Height));
    p.AddLine(PointF(rr.X + rr.Width, rr.Y + rr.Height), PointF(rr.X + rad, rr.Y + rr.Height));
    p.AddArc(rr.X, rr.Y + rr.Height - rad * 2, rad * 2, rad * 2, 90, 90);
    p.CloseFigure();
    Color c1 = down ? C(60, 140, 45) : (hov ? C(116, 205, 88) : C(96, 190, 72));
    Color c2 = down ? C(30, 95, 22) : (hov ? C(48, 140, 32) : C(40, 120, 28));
    LinearGradientBrush lb(rr, c1, c2, LinearGradientModeVertical);
    g.FillPath(&lb, &p);
    Pen edge(down ? C(25, 80, 20) : C(30, 100, 25), 1);
    g.DrawPath(&edge, &p);
    if (!down) {
        Pen top(C(255, 255, 255, 90), 1);
        g.DrawLine(&top, PointF(rr.X + rad, rr.Y + 1), PointF(rr.X + rr.Width - 1, rr.Y + 1));
    }
    DrawFlag(g, RectF((REAL)r.left + P(8), (REAL)r.top + P(5), P(20), P(17)), true);
    // 中文版 XP 这里写的是"开始"，不是 start
    Txt(g, L"开始", fStart, C(10, 40, 5, 160),
        RectF((REAL)r.left + P(31), (REAL)r.top + 1, (REAL)r.right - (REAL)r.left - P(34), (REAL)(r.bottom - r.top)), 0, 1);
    Txt(g, L"开始", fStart, C(255, 255, 255),
        RectF((REAL)r.left + P(30), (REAL)r.top, (REAL)r.right - (REAL)r.left - P(32), (REAL)(r.bottom - r.top)), 0, 1);
}

static void DrawTaskbar(Graphics& g) {
    LayoutTaskbar();
    RECT tb = TaskbarRect();
    RectF tr((REAL)tb.left, (REAL)tb.top, (REAL)(tb.right - tb.left), (REAL)(tb.bottom - tb.top));
    GradV(g, tr, { {0,C(70,133,246)},{0.06f,C(40,101,224)},{0.5f,C(36,92,216)},{0.94f,C(26,70,180)},{1,C(22,60,155)} });
    Pen topLine(C(120, 175, 250), 1);
    g.DrawLine(&topLine, PointF(tr.X, tr.Y + 0.5f), PointF(tr.X + tr.Width, tr.Y + 0.5f));
    Pen botLine(C(12, 38, 110), 1);
    g.DrawLine(&botLine, PointF(tr.X, tr.Y + tr.Height - 1), PointF(tr.X + tr.Width, tr.Y + tr.Height - 1));

    DrawStartButton(g);

    // 快速启动
    int qx = g_rcStart.right + P(8);
    int qy = tb.top + P(5);
    RECT q1 = MkRect(qx, qy, P(22), P(22));
    RECT q2 = MkRect(qx + P(24), qy, P(22), P(22));
    if (g_hover.kind == 2 && g_hover.a == 0) FillRound(g, RectF((REAL)q1.left, (REAL)q1.top, P(22), P(22)), P(3), C(255, 255, 255, 90));
    if (g_hover.kind == 2 && g_hover.a == 1) FillRound(g, RectF((REAL)q2.left, (REAL)q2.top, P(22), P(22)), P(3), C(255, 255, 255, 90));
    DrawIcon(g, IC_IE, RectF((REAL)q1.left, (REAL)q1.top, P(22), P(22)));
    DrawIcon(g, IC_SHOWDESK, RectF((REAL)q2.left, (REAL)q2.top, P(22), P(22)));
    Pen sep(C(16, 52, 130), 1), sep2(C(80, 140, 240, 160), 1);
    g.DrawLine(&sep, PointF((REAL)(qx + P(50)), (REAL)tb.top + P(3)), PointF((REAL)(qx + P(50)), (REAL)tb.bottom - P(4)));
    g.DrawLine(&sep2, PointF((REAL)(qx + P(51)), (REAL)tb.top + P(3)), PointF((REAL)(qx + P(51)), (REAL)tb.bottom - P(4)));

    // 任务按钮
    for (auto& pr : g_taskBtns) {
        XpWindow* w = FindWin(pr.first);
        if (!w) continue;
        RECT r = pr.second;
        RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
        bool isActive = (g_active == w->id && w->state != 1);
        bool hov = (g_hover.kind == 4 && g_hover.a == w->id);
        if (isActive) {
            GradV(g, rr, { {0,C(28,66,155)},{0.12f,C(48,98,196)},{1,C(30,72,168)} });
            StrokeRound(g, rr, P(3), C(15, 45, 110), 1);
            Pen inner(C(255, 255, 255, 40), 1); g.DrawLine(&inner, PointF(rr.X + 1, rr.Y + 1), PointF(rr.X + rr.Width - 1, rr.Y + 1));
        } else {
            GradV(g, rr, { {0,C(76,132,240)},{0.15f,C(52,108,226)},{1,C(38,86,200)} });
            StrokeRound(g, rr, P(3), C(28, 70, 170), 1);
            if (hov) {
                SolidBrush gl(C(255, 255, 255, 55));
                g.FillRectangle(&gl, RectF(rr.X + 1, rr.Y + 1, rr.Width - 2, rr.Height - 2));
            }
        }
        if (w->state == 1 && !isActive) {
            Pen inner(C(255, 255, 255, 20), 1); g.DrawLine(&inner, PointF(rr.X + 2, rr.Y + 2), PointF(rr.X + rr.Width - 2, rr.Y + 2));
        }
        DrawIcon(g, w->icon, RectF(rr.X + PF(5), rr.Y + PF(3), PF(16), PF(16)));
        Txt(g, w->title, fUI, C(255, 255, 255), RectF(rr.X + PF(25), rr.Y, rr.Width - PF(30), rr.Height), 0, 1, true);
    }

    // 系统托盘
    RectF tray((REAL)g_rcTray.left, (REAL)g_rcTray.top, (REAL)(g_rcTray.right - g_rcTray.left), (REAL)(g_rcTray.bottom - g_rcTray.top));
    GradV(g, tray, { {0,C(36,96,200)},{0.2f,C(22,74,178)},{1,C(14,52,140)} });
    Pen tsep(C(90, 150, 240, 180), 1);
    g.DrawLine(&tsep, PointF(tray.X + 0.5f, tray.Y + PF(4)), PointF(tray.X + 0.5f, tray.Y + tray.Height - PF(4)));
    DrawIcon(g, IC_VOLUME, RectF(tray.X + PF(6), tray.Y + PF(8), PF(15), PF(15)));
    DrawIcon(g, IC_TRAYNET, RectF(tray.X + PF(26), tray.Y + PF(8), PF(15), PF(15)));
    RectF clk((REAL)g_rcClock.left, (REAL)g_rcClock.top, (REAL)(g_rcClock.right - g_rcClock.left), (REAL)(g_rcClock.bottom - g_rcClock.top));
    if (g_hover.kind == 5) {
        FillRound(g, clk, P(2), C(255, 255, 255, 40));
    }
    Txt(g, g_clockStr, fSmall, C(255, 255, 255), clk, 2, 1);
    // 时间提示气泡
    if (g_hover.kind == 5) {
        int tw = MeasureW(g_dateStr, fSmall) + P(14);
        RECT tt = MkRect(g_rcClock.left - P(6), tb.top - P(26), tw, P(22));
        FillRect(g, RectF((REAL)tt.left, (REAL)tt.top, (REAL)(tt.right - tt.left), (REAL)(tt.bottom - tt.top)), C(255, 255, 225));
        Pen te(C(90, 90, 60), 1); g.DrawRectangle(&te, RectF((REAL)tt.left, (REAL)tt.top, (REAL)(tt.right - tt.left - 1), (REAL)(tt.bottom - tt.top - 1)));
        Txt(g, g_dateStr, fSmall, C(20, 20, 20), RectF((REAL)tt.left, (REAL)tt.top, (REAL)(tt.right - tt.left), (REAL)(tt.bottom - tt.top)), 1, 1);
    }
    // 系统托盘气泡（宽带连接 已连接 / 已断开）
    if (g_balloonTick) {
        int bw = P(252), bh = P(74);
        RECT b = MkRect(g_rcTray.right - bw - P(4), tb.top - bh - P(6), bw, bh);
        RectF brr((REAL)b.left, (REAL)b.top, (REAL)bw, (REAL)bh);
        FillRound(g, brr, P(10), C(255, 255, 225));
        StrokeRound(g, brr, P(10), C(120, 120, 90), 1);
        DrawIcon(g, IC_TRAYNET, RectF(brr.X + PF(10), brr.Y + PF(9), PF(16), PF(16)));
        Txt(g, g_balloonTitle, fUIB, C(20, 20, 20),
            RectF(brr.X + PF(32), brr.Y + PF(7), brr.Width - PF(44), (REAL)P(18)), 0, 0, true);
        Txt(g, g_balloonText, fSmall, C(40, 40, 40),
            RectF(brr.X + PF(12), brr.Y + PF(30), brr.Width - PF(24), brr.Height - PF(36)), 0, 0, false, true);
    }
}

// ================= 开始菜单 =================
struct SMEntry { int id; std::wstring text; int icon; bool bold; bool sep; std::wstring sub; };
static const SMEntry SM_LEFT_ITEMS[] = {
    { 1, L"Internet",               IC_IE,      false, false, L"Internet Explorer" },
    { 2, L"电子邮件",               IC_MAIL,    false, false, L"Outlook Express" },
    { 3, L"Windows Media Player",   IC_MEDIA,   false, false, L"" },
    { 4, L"Windows Messenger",      IC_MSG,     false, false, L"" },
    { 5, L"漫游 Windows XP",        IC_HELP,    false, false, L"" },
    { 6, L"文件和设置转移向导",      IC_RUN,     false, false, L"" },
    { 7, L"所有程序",                IC_ALLPROG, true,  true,  L"" },
};
static const int SM_LEFT_COUNT = (int)(sizeof(SM_LEFT_ITEMS) / sizeof(SM_LEFT_ITEMS[0]));
static const SMEntry SM_RIGHT_ITEMS[] = {
    { 20, L"我的文档",          IC_DOCS,    false, false },
    { 21, L"我最近的文档",      IC_FOLDER,  false, false },
    { 22, L"图片收藏",          IC_PICTURES,false, false },
    { 23, L"我的音乐",          IC_MUSIC,   false, false },
    { 24, L"我的电脑",          IC_MYCOMP,  false, false },
    { 25, L"控制面板",          IC_CONTROL, false, true  },
    { 35, L"设定程序访问和默认值", IC_CONTROL, false, false },
    { 26, L"打印机和传真",      IC_PRINTER, false, false },
    { 27, L"帮助和支持",        IC_HELP,    false, true  },
    { 28, L"搜索",              IC_SEARCH,  false, false },
    { 29, L"运行...",           IC_RUN,     false, false },
};
static const int SM_RIGHT_COUNT = (int)(sizeof(SM_RIGHT_ITEMS) / sizeof(SM_RIGHT_ITEMS[0]));
static const SMEntry ALL_PROG_ITEMS[] = {
    { 60, L"记事本",             IC_NOTEPAD, false, false },
    { 61, L"扫雷",               IC_MINE,    false, false },
    { 62, L"Windows 资源管理器", IC_FOLDER,  false, false },
    { 63, L"我的电脑",           IC_MYCOMP,  false, false },
    { 64, L"控制面板",           IC_CONTROL, false, false },
    { 65, L"命令提示符",         IC_CONSOLE, false, false },
    { 66, L"Windows PowerShell", IC_CONSOLE, false, false },
    { 67, L"腾讯QQ2004",         IC_QQ,      false, false },
    { 68, L"Internet Explorer",   IC_IE,      false, false },
    { 69, L"Windows 应用商店",    IC_STORE,   false, false },
    { 70, L"宽带连接",            IC_BB,      false, false },
};
static const int ALL_PROG_COUNT = (int)(sizeof(ALL_PROG_ITEMS) / sizeof(ALL_PROG_ITEMS[0]));

static int SMHeaderH() { return P(68); }
static int SMFooterH() { return P(44); }
static int SMItemH() { return P(40); }
static int SMItemHDbl() { return P(50); }

static void StartMenuRect() {
    int w = P(402), h = P(474);
    int x = P(4), y = TaskbarRect().top - h - P(2);
    g_smRect = MkRect(x, y, w, h);
}
static RECT SMLeftPaneRc() {
    RECT r = g_smRect;
    int top = r.top + SMHeaderH();
    int bottom = r.bottom - SMFooterH() - P(2);
    return MkRect(r.left + P(2), top, P(210), bottom - top);
}
static RECT SMRightPaneRc() {
    RECT r = g_smRect;
    RECT l = SMLeftPaneRc();
    return MkRect(l.right, l.top, r.right - l.right - P(2), l.bottom - l.top);
}
static RECT SMLeftItemRc(int idx) {
    RECT p = SMLeftPaneRc();
    int y = p.top + P(4);
    for (int i = 0; i < idx; ++i)
        y += SM_LEFT_ITEMS[i].sub.empty() ? SMItemH() : SMItemHDbl();
    int h = (idx < SM_LEFT_COUNT && !SM_LEFT_ITEMS[idx].sub.empty()) ? SMItemHDbl() : SMItemH();
    return MkRect(p.left + P(2), y, p.right - p.left - P(4), h);
}
static RECT SMRightItemRc(int idx) {
    RECT p = SMRightPaneRc();
    int y = p.top + P(6);
    for (int i = 0; i < idx && i < SM_RIGHT_COUNT; ++i) {
        if (SM_RIGHT_ITEMS[i].sep) y += P(8);
        y += P(32);
    }
    if (idx < SM_RIGHT_COUNT && SM_RIGHT_ITEMS[idx].sep) y += P(8);
    return MkRect(p.left + P(2), y, p.right - p.left - P(4), P(32));
}
static RECT SMAllProgramsRc() {
    RECT lp = SMLeftPaneRc();
    return MkRect(lp.left + P(2), lp.bottom - P(38), lp.right - lp.left - P(4), P(34));
}
static RECT SMFooterRc() {
    RECT r = g_smRect;
    return MkRect(r.left + P(2), r.bottom - SMFooterH(), r.right - r.left - P(4), SMFooterH() - P(2));
}
static RECT SMPowerRc() {
    RECT f = SMFooterRc();
    return MkRect(f.right - P(140), f.top + P(6), P(134), f.bottom - f.top - P(12));
}
static RECT SMLogoffRc() {
    RECT f = SMFooterRc();
    RECT p = SMPowerRc();
    return MkRect(p.left - P(94), f.top + P(6), P(90), f.bottom - f.top - P(12));
}
static RECT AllProgramsPanelRc() {
    int w = P(200), h = ALL_PROG_COUNT * P(26) + P(12);
    RECT sm = SMAllProgramsRc();
    int x = g_smRect.right - P(4);
    int y = sm.bottom - h;
    if (y < g_smRect.top) y = g_smRect.top;
    return MkRect(x, y, w, h);
}
static RECT AllProgramsItemRc(int idx) {
    RECT p = AllProgramsPanelRc();
    return MkRect(p.left + P(4), p.top + P(6) + idx * P(26), p.right - p.left - P(8), P(26));
}

// left=true 左栏大图标（可双行），false 右栏小图标
static void DrawSMItem(Graphics& g, const SMEntry& e, const RECT& r, bool hover, bool left,
                       const std::wstring& hint = L"", bool arrowRight = false) {
    RectF rr((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    if (hover) {
        GradV(g, rr, { {0,C(70,130,220)},{1,C(42,96,190)} });
        StrokeRound(g, rr, P(2), C(30, 70, 160), 1);
    }
    Color tc = hover ? C(255, 255, 255) : C(10, 10, 10);
    Color sc = hover ? C(225, 235, 255) : C(120, 120, 120);
    int iconSize = left ? P(24) : P(20);
    int ix = r.left + P(7);
    int iy = r.top + ((r.bottom - r.top) - iconSize) / 2;
    DrawIcon(g, e.icon, RectF((REAL)ix, (REAL)iy, (REAL)iconSize, (REAL)iconSize));
    int tx = ix + iconSize + P(8);
    float tw = (float)(r.right - tx - P(10));
    if (left && !e.sub.empty()) {
        Txt(g, e.text, fUIB, tc, RectF((REAL)tx, (REAL)r.top + PF(7), (REAL)tw, (REAL)P(17)), 0, 0, true);
        Txt(g, e.sub, fSmall, sc, RectF((REAL)tx, (REAL)r.top + PF(26), (REAL)tw, (REAL)P(15)), 0, 0, true);
    } else {
        Txt(g, e.text, left ? fUIB : fUI, tc, RectF((REAL)tx, (REAL)r.top, (REAL)tw, (REAL)(r.bottom - r.top)), 0, 0, true);
        if (!hint.empty()) {
            int wmain = MeasureW(e.text, left ? fUIB : fUI);
            Txt(g, hint, fUI, sc, RectF((REAL)(tx + wmain + P(3)), (REAL)r.top, (REAL)P(40), (REAL)(r.bottom - r.top)), 0, 0, true);
        }
    }
    if (arrowRight) {
        SolidBrush tb(C(255, 255, 255, 0));
        Pen ar(tc, 1.2f);
        float x = rr.X + rr.Width - PF(11), y = rr.Y + rr.Height / 2;
        g.DrawLine(&ar, PointF(x, y - PF(4)), PointF(x + PF(4), y));
        g.DrawLine(&ar, PointF(x + PF(4), y), PointF(x, y + PF(4)));
    }
}

static void DrawStartMenu(Graphics& g) {
    StartMenuRect();
    RECT sm = g_smRect;
    // 外框
    GraphicsPath path;
    float rad = PF(9);
    RectF rr((REAL)sm.left, (REAL)sm.top, (REAL)(sm.right - sm.left), (REAL)(sm.bottom - sm.top));
    path.AddArc(rr.X, rr.Y, rad * 2, rad * 2, 180, 90);
    path.AddArc(rr.X + rr.Width - rad * 2, rr.Y, rad * 2, rad * 2, 270, 90);
    path.AddLine(PointF(rr.X + rr.Width, rr.Y + rr.Height), PointF(rr.X, rr.Y + rr.Height));
    path.AddLine(PointF(rr.X, rr.Y + rr.Height), PointF(rr.X, rr.Y + rad));
    path.CloseFigure();
    SolidBrush frame(C(20, 60, 160));
    g.FillPath(&frame, &path);
    Pen edge(C(10, 40, 120), 1);
    g.DrawPath(&edge, &path);

    RECT inner = MkRect(sm.left + P(2), sm.top + P(2), sm.right - sm.left - P(4), sm.bottom - sm.top - P(4));
    // 头部
    RECT hr = MkRect(inner.left, inner.top, inner.right - inner.left, SMHeaderH());
    RectF hrf((REAL)hr.left, (REAL)hr.top, (REAL)(hr.right - hr.left), (REAL)(hr.bottom - hr.top));
    GradV(g, hrf, { {0,C(18,68,182)},{0.30f,C(62,128,224)},{0.62f,C(40,100,205)},{1,C(24,74,180)} });
    Pen hb(C(120, 175, 240, 180), 1);
    g.DrawLine(&hb, PointF(hrf.X, hrf.Y + hrf.Height - 0.5f), PointF(hrf.X + hrf.Width, hrf.Y + hrf.Height - 0.5f));
    // 头像（白框 + 橙色花朵）——头图只有 68px，头像要跟着收小，否则会顶出蓝条
    RECT av = MkRect(hr.left + P(9), hr.top + P(8), P(48), P(48));
    FillRect(g, RectF((REAL)av.left - P(2), (REAL)av.top - P(2), (REAL)P(52), (REAL)P(52)), C(255, 255, 255, 90));
    RectF avi((REAL)av.left + P(1), (REAL)av.top + P(1), (REAL)av.right - P(1) - (REAL)(av.left + P(1)), (REAL)av.bottom - P(1) - (REAL)(av.top + P(1)));
    GradV(g, avi, { {0,C(236,244,252)},{1,C(168,205,238)} });
    {
        float cx = avi.X + avi.Width / 2.0f, cy = avi.Y + avi.Height / 2.0f;
        SolidBrush pet(C(238, 118, 26));
        float d8 = PF(9.5);
        for (int k = 0; k < 8; ++k) {
            float dx = 0.0f, dy = 0.0f;
            if (k == 0) dx = PF(13);
            else if (k == 1) dx = PF(9); else if (k == 2) dy = PF(13);
            else if (k == 3) dy = PF(9); else if (k == 4) dx = -PF(13);
            else if (k == 5) dx = -PF(9); else if (k == 6) dy = -PF(13);
            else if (k == 7) dy = -PF(9);
            g.FillEllipse(&pet, RectF(cx + dx - d8, cy + dy - d8, d8 * 2, d8 * 2));
        }
        SolidBrush pet2(C(252, 158, 44));
        g.FillEllipse(&pet2, RectF(cx - PF(9), cy - PF(9), PF(18), PF(18)));
        SolidBrush core(C(150, 34, 12));
        g.FillEllipse(&core, RectF(cx - PF(5), cy - PF(5), PF(10), PF(10)));
    }
    StrokeRound(g, RectF((REAL)av.left, (REAL)av.top, (REAL)(av.right - av.left), (REAL)(av.bottom - av.top)), 0.5f, C(255, 255, 255, 230), 1.2f);
    TxtShadow(g, L"Administrator", fUIB, C(255, 255, 255),
        RectF((REAL)av.right + PF(10), (REAL)hr.top + PF(25), (REAL)(hr.right - av.right - P(20)), (REAL)P(22)), 0, 0, true);

    // 左栏（白底）
    RECT lp = SMLeftPaneRc();
    FillRect(g, RectF((REAL)lp.left, (REAL)lp.top, (REAL)(lp.right - lp.left), (REAL)(lp.bottom - lp.top)), C(255, 255, 255));
    Pen ldiv(C(150, 178, 214), 1);
    g.DrawLine(&ldiv, PointF((REAL)lp.right - 0.5f, (REAL)lp.top), PointF((REAL)lp.right - 0.5f, (REAL)lp.bottom));
    for (int i = 0; i < SM_LEFT_COUNT - 1; ++i) {
        RECT r = SMLeftItemRc(i);
        DrawSMItem(g, SM_LEFT_ITEMS[i], r, g_smHover == SM_LEFT_ITEMS[i].id, true);
    }
    // 所有程序固定在左栏底部，上方一条分隔线 + 右侧绿色圆形箭头
    RECT ap = SMAllProgramsRc();
    Pen apl(C(190, 198, 210), 1);
    g.DrawLine(&apl, PointF((REAL)ap.left + PF(18), (REAL)ap.top - PF(5)), PointF((REAL)ap.right - PF(18), (REAL)ap.top - PF(5)));
    bool apH = (g_smHover == 7 || g_smSubOpen);
    if (apH) FillRound(g, RectF((REAL)ap.left, (REAL)ap.top, (REAL)(ap.right - ap.left), (REAL)(ap.bottom - ap.top)), P(2), C(42, 96, 190));
    Txt(g, L"所有程序(P)", fUIB, apH ? C(255, 255, 255) : C(10, 10, 10),
        RectF((REAL)ap.left + P(14), (REAL)ap.top, (REAL)(ap.right - ap.left - P(52)), (REAL)(ap.bottom - ap.top)), 0, 1, true);
    {
        int bs = P(22);
        RectF bc((REAL)(ap.right - P(10) - bs), (REAL)(ap.top + ((ap.bottom - ap.top) - bs) / 2), (REAL)bs, (REAL)bs);
        GradV(g, bc, { {0,C(140,210,90)},{1,C(46,142,40)} });
        Pen be(C(30, 100, 26), 1);
        g.DrawEllipse(&be, bc);
        SolidBrush wt(C(255, 255, 255));
        float ax = bc.X + bc.Width / 2.0f, ay = bc.Y + bc.Height / 2.0f;
        PointF pts[3] = { PointF(ax - PF(3), ay - PF(5)), PointF(ax + PF(5), ay), PointF(ax - PF(3), ay + PF(5)) };
        g.FillPolygon(&wt, pts, 3);
    }

    // 右栏
    RECT rp = SMRightPaneRc();
    RectF rpf((REAL)rp.left, (REAL)rp.top, (REAL)(rp.right - rp.left), (REAL)(rp.bottom - rp.top));
    GradV(g, rpf, { {0,C(206,225,248)},{0.10f,C(233,241,252)},{0.55f,C(247,250,255)},{1,C(214,230,248)} });
    static const wchar_t* hints[] = { L"", L"(D)", L"", L"", L"", L"(C)", L"", L"", L"(H)", L"(S)", L"(R)" };
    for (int i = 0; i < SM_RIGHT_COUNT; ++i) {
        RECT r = SMRightItemRc(i);
        if (SM_RIGHT_ITEMS[i].sep) {
            Pen s(C(178, 196, 220), 1);
            g.DrawLine(&s, PointF((REAL)r.left + PF(8), (REAL)r.top - PF(4)), PointF((REAL)r.right - PF(8), (REAL)r.top - PF(4)));
        }
        std::wstring hint = (i < 11) ? hints[i] : L"";
        DrawSMItem(g, SM_RIGHT_ITEMS[i], r, g_smHover == SM_RIGHT_ITEMS[i].id, false, hint,
                   SM_RIGHT_ITEMS[i].id == 21);
    }

    // 底部
    RECT fr = SMFooterRc();
    RectF frf((REAL)fr.left, (REAL)fr.top, (REAL)(fr.right - fr.left), (REAL)(fr.bottom - fr.top));
    GradV(g, frf, { {0,C(52,112,212)},{0.45f,C(36,86,186)},{1,C(22,60,146)} });
    Pen fl(C(120, 170, 240, 160), 1);
    g.DrawLine(&fl, PointF(frf.X, (REAL)fr.top + 0.5f), PointF(frf.X + frf.Width, (REAL)fr.top + 0.5f));
    RECT lo = SMLogoffRc(), pw = SMPowerRc();
    bool loH = (g_smHover == 30), pwH = (g_smHover == 31);
    if (loH) FillRound(g, RectF((REAL)lo.left, (REAL)lo.top, (REAL)(lo.right - lo.left), (REAL)(lo.bottom - lo.top)), P(3), C(255, 255, 255, 55));
    if (pwH) FillRound(g, RectF((REAL)pw.left, (REAL)pw.top, (REAL)(pw.right - pw.left), (REAL)(pw.bottom - pw.top)), P(3), C(255, 255, 255, 55));
    DrawIcon(g, IC_LOGOFF, RectF((REAL)lo.left + P(3), (REAL)(lo.top + (lo.bottom - lo.top - P(20)) / 2), P(20), P(20)));
    Txt(g, L"注销(L)", fSmall, C(255, 255, 255), RectF((REAL)lo.left + P(26), (REAL)lo.top, (REAL)(lo.right - lo.left - P(26)), (REAL)(lo.bottom - lo.top)), 0, 1);
    DrawIcon(g, IC_POWER, RectF((REAL)pw.left + P(3), (REAL)(pw.top + (pw.bottom - pw.top - P(20)) / 2), P(20), P(20)));
    Txt(g, L"关闭计算机(U)", fSmall, C(255, 255, 255), RectF((REAL)pw.left + P(26), (REAL)pw.top, (REAL)(pw.right - pw.left - P(26)), (REAL)(pw.bottom - pw.top)), 0, 1);

    // 所有程序弹出面板
    if (g_smSubOpen) {
        RECT pp = AllProgramsPanelRc();
        FillRect(g, RectF((REAL)pp.left, (REAL)pp.top, (REAL)(pp.right - pp.left), (REAL)(pp.bottom - pp.top)), C(255, 255, 255));
        Pen pe(C(20, 60, 160), 1);
        g.DrawRectangle(&pe, RectF((REAL)pp.left, (REAL)pp.top, (REAL)(pp.right - pp.left - 1), (REAL)(pp.bottom - pp.top - 1)));
        for (int i = 0; i < ALL_PROG_COUNT; ++i) {
            RECT r = AllProgramsItemRc(i);
            if (g_smSub == ALL_PROG_ITEMS[i].id) {
                FillRound(g, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top)), P(2), C(49, 106, 197));
            }
            DrawIcon(g, ALL_PROG_ITEMS[i].icon, RectF((REAL)r.left + P(6), (REAL)(r.top + (r.bottom - r.top - P(20)) / 2), P(20), P(20)));
            Txt(g, ALL_PROG_ITEMS[i].text, fUI, g_smSub == ALL_PROG_ITEMS[i].id ? C(255, 255, 255) : C(20, 20, 20),
                RectF((REAL)r.left + P(32), (REAL)r.top, (REAL)(r.right - r.left - P(38)), (REAL)(r.bottom - r.top)), 0, 1, true);
        }
    }
}

// ================= 弹出菜单 =================
static int MenuItemH() { return P(21); }
static int PopupMenuWidth(const std::vector<MItem>& items) {
    int w = P(130);
    for (auto& it : items) {
        if (it.sep) continue;
        // 用真正绘制时的字体量，不然菜单会虚胖一截
        int tw = MeasureW(it.label, it.bold ? fUIB : fUI) + P(52);
        if (!it.sub.empty()) tw += P(14);
        if (tw > w) w = tw;
    }
    return w;
}
static int PopupMenuHeight(const std::vector<MItem>& items) {
    int h = P(6);
    for (auto& it : items) h += it.sep ? P(9) : MenuItemH();
    return h + P(4);
}
static RECT PopupItemRect(int idx) {
    int y = g_menuY + P(3);
    for (int i = 0; i < idx && i < (int)g_menuItems.size(); ++i)
        y += g_menuItems[i].sep ? P(9) : MenuItemH();
    return MkRect(g_menuX, y, g_menuW, g_menuItems[idx].sep ? P(9) : MenuItemH());
}
static std::vector<MItem> SubItems() {
    if (g_menuSub >= 0 && g_menuSub < (int)g_menuItems.size()) return g_menuItems[g_menuSub].sub;
    return {};
}
static RECT SubMenuRect() {
    std::vector<MItem> sub = SubItems();
    if (sub.empty() || g_menuSub < 0) return RECT{ 0,0,0,0 };
    int w = PopupMenuWidth(sub);
    int h = PopupMenuHeight(sub);
    RECT r = PopupItemRect(g_menuSub);
    int x = g_menuX + g_menuW - P(3);
    int y = r.top - P(3);
    if (x + w > g_W - 4) x = g_menuX - w + P(3);
    if (y + h > g_H - TaskbarH() - 4) y = g_H - TaskbarH() - 4 - h;
    return MkRect(x, y, w, h);
}
static RECT SubItemRect(int idx) {
    RECT sr = SubMenuRect();
    std::vector<MItem> sub = SubItems();
    if (idx < 0 || idx >= (int)sub.size()) return RECT{ 0,0,0,0 };
    int y = sr.top + P(3);
    for (int i = 0; i < idx; ++i) y += sub[i].sep ? P(9) : MenuItemH();
    return MkRect(sr.left, y, sr.right - sr.left, sub[idx].sep ? P(9) : MenuItemH());
}

static void DrawMenuPanel(Graphics& g, const std::vector<MItem>& items, int x, int y, int w, int hover, int subIdx) {
    int h = PopupMenuHeight(items);
    // 一点点投影，真机菜单不是平贴在桌面上的
    {
        SolidBrush sh(C(0, 0, 0, 55));
        g.FillRectangle(&sh, RectF((REAL)x + P(3), (REAL)y + P(3), (REAL)w, (REAL)h));
        SolidBrush sh2(C(0, 0, 0, 28));
        g.FillRectangle(&sh2, RectF((REAL)x + P(2), (REAL)y + P(2), (REAL)w, (REAL)h));
    }
    FillRect(g, RectF((REAL)x, (REAL)y, (REAL)w, (REAL)h), C(255, 255, 255));
    // 真机 Luna 菜单只有一圈 1px 灰边，没有内层白线
    Pen border(C(132, 134, 142), 1);
    g.DrawRectangle(&border, RectF((REAL)x, (REAL)y, (REAL)w - 1, (REAL)h - 1));
    int cy = y + P(3);
    for (int i = 0; i < (int)items.size(); ++i) {
        int ih = items[i].sep ? P(9) : MenuItemH();
        if (items[i].sep) {
            Pen s(C(190, 195, 205), 1);
            g.DrawLine(&s, PointF((REAL)x + P(24), (REAL)cy + ih / 2), PointF((REAL)x + w - P(10), (REAL)cy + ih / 2));
            cy += ih;
            continue;
        }
        RectF ir((REAL)x + 1, (REAL)cy, (REAL)w - 3, (REAL)ih);
        if (i == hover && !items[i].disabled) {
            // 真机高亮条是上浅下深的一点点渐变
            LinearGradientBrush hb(ir, C(63, 122, 214), C(38, 88, 178), LinearGradientModeVertical);
            g.FillRectangle(&hb, ir);
            Pen hl(C(120, 168, 232, 160), 1);
            g.DrawRectangle(&hl, RectF(ir.X, ir.Y, ir.Width - 1, ir.Height - 1));
        }
        Color tc = items[i].disabled ? C(150, 150, 150) : (i == hover ? C(255, 255, 255) : C(20, 20, 20));
        if (items[i].checked) {
            Pen ck(tc, P(1.4f));
            float bx = ir.X + PF(8), by = ir.Y + ir.Height / 2 - PF(2);
            g.DrawLine(&ck, PointF(bx, by), PointF(bx + PF(3), by + PF(3)));
            g.DrawLine(&ck, PointF(bx + PF(3), by + PF(3)), PointF(bx + PF(7), by - PF(3)));
        }
        Txt(g, items[i].label, items[i].bold ? fUIB : fUI, tc,
            RectF(ir.X + PF(24), ir.Y, ir.Width - PF(44), ir.Height), 0, 1, true);
        if (!items[i].sub.empty()) {
            // 子菜单箭头是真机那个实心小三角，不是两根线拼的 V
            float ax = ir.X + ir.Width - PF(11), ay = ir.Y + ir.Height / 2;
            PointF tri[3] = { PointF(ax, ay - PF(4)), PointF(ax + PF(5), ay), PointF(ax, ay + PF(4)) };
            SolidBrush ab(tc);
            g.FillPolygon(&ab, tri, 3);
        }
        cy += ih;
    }
}
static void DrawPopupMenu(Graphics& g) {
    if (!g_menuOpen) return;
    DrawMenuPanel(g, g_menuItems, g_menuX, g_menuY, g_menuW, g_menuHover, -1);
    if (g_menuSub >= 0) {
        std::vector<MItem> sub = SubItems();
        if (!sub.empty()) {
            RECT sr = SubMenuRect();
            DrawMenuPanel(g, sub, (int)sr.left, (int)sr.top, (int)(sr.right - sr.left), g_menuSubHover, -1);
        }
    }
}

// ================= 欢迎 / 关机 =================
static RECT WelcomeTileRect() {
    int w = P(200), h = P(180);
    return MkRect((g_W - w) / 2, g_H / 2 - P(46), w, h);
}
static RECT WelcomePowerRect() {
    return MkRect(P(22), g_H - P(46), P(150), P(32));
}
static void DrawWelcome(Graphics& g) {
    // 背景：上浅下深的蓝渐变，XP 登录界面
    GradV(g, RectF(0, 0, (REAL)g_W, (REAL)g_H),
        { {0,C(98,150,220)},{0.42f,C(40,96,186)},{0.62f,C(26,72,158)},{1,C(14,42,110)} });
    // 顶部深色条
    FillRect(g, RectF(0, 0, (REAL)g_W, (REAL)P(96)), C(18, 52, 128));
    Pen topLine(C(120, 170, 235), 1);
    g.DrawLine(&topLine, PointF(0, (REAL)P(96)), PointF((REAL)g_W, (REAL)P(96)));
    // 左上 XP 标志
    DrawFlag(g, RectF((REAL)P(26), (REAL)P(20), P(58), P(44)), true);
    Txt(g, L"Microsoft", fSmall, C(220, 235, 255), RectF((REAL)P(92), (REAL)P(16), P(220), P(20)), 0, 0);
    Txt(g, L"Windows XP", fTitle, C(255, 255, 255), RectF((REAL)P(92), (REAL)P(34), P(260), P(34)), 0, 0);
    // 标题
    Txt(g, L"欢迎使用", fBig, C(255, 255, 255),
        RectF(0, (REAL)P(160), (REAL)g_W, P(50)), 1, 0);
    Txt(g, L"要开始，请单击您的用户名", fUI, C(215, 233, 255),
        RectF(0, (REAL)P(212), (REAL)g_W, P(26)), 1, 0);

    // 用户磁贴
    RECT tile = WelcomeTileRect();
    bool hov = (g_hover.kind == 20);
    RectF tr((REAL)tile.left, (REAL)tile.top, (REAL)(tile.right - tile.left), (REAL)(tile.bottom - tile.top));
    FillRound(g, tr, P(10), hov ? C(74, 130, 220) : C(40, 94, 178));
    StrokeRound(g, tr, P(10), C(160, 200, 250, 180), 1.4f);
    // 头像
    int avW = P(96);
    RECT av = MkRect(tile.left + (tile.right - tile.left - avW) / 2, tile.top + P(16), avW, avW);
    FillRound(g, RectF((REAL)av.left, (REAL)av.top, (REAL)avW, (REAL)avW), P(6), C(30, 80, 165));
    StrokeRound(g, RectF((REAL)av.left, (REAL)av.top, (REAL)avW, (REAL)avW), P(6), C(200, 225, 255, 200), 1.2f);
    DrawPng(g, L"flower", RectF((REAL)av.left + P(4), (REAL)av.top + P(4), (REAL)(avW - P(8)), (REAL)(avW - P(8))));
    // 名字
    Txt(g, L"Administrator", fUI, C(255, 255, 255),
        RectF((REAL)tile.left, (REAL)(tile.top + P(118)), (REAL)(tile.right - tile.left), P(22)), 1, 0);
    Txt(g, L"已登录", fSmall, C(190, 215, 250),
        RectF((REAL)tile.left, (REAL)(tile.top + P(142)), (REAL)(tile.right - tile.left), P(18)), 1, 0);

    // 底部栏：关闭计算机 / 提示
    FillRect(g, RectF(0, (REAL)(g_H - P(56)), (REAL)g_W, (REAL)P(56)), C(16, 46, 116));
    Pen bot(C(110, 160, 230), 1);
    g.DrawLine(&bot, PointF(0, (REAL)(g_H - P(56))), PointF((REAL)g_W, (REAL)(g_H - P(56))));
    RECT pw = WelcomePowerRect();
    FillRound(g, RectF((REAL)pw.left, (REAL)pw.top, (REAL)(pw.right - pw.left), (REAL)(pw.bottom - pw.top)), P(4),
        (g_hover.kind == 5 && InRect(g_mx, g_my, pw)) ? C(198, 210, 226) : C(222, 232, 244));
    DrawIcon(g, IC_POWER, RectF((REAL)(pw.left + P(6)), (REAL)(pw.top + P(6)), P(20), P(20)));
    Txt(g, L"关闭计算机", fUI, C(16, 40, 80),
        RectF((REAL)(pw.left + P(30)), (REAL)pw.top, (REAL)(pw.right - pw.left - P(34)), (REAL)(pw.bottom - pw.top)), 0, 0);
    Txt(g, L"Windows XP  ·  点击 Administrator 登录", fSmall, C(180, 205, 245),
        RectF((REAL)(pw.right + P(20)), (REAL)pw.top, (REAL)(g_W - pw.right - P(40)), (REAL)(pw.bottom - pw.top)), 2, 0);
}
// ================= 开机启动画面 =================
// 黑底 + Windows XP 标志 + 底部蓝色方块进度条（XP 原版那三块来回跑）
static void DrawBoot(Graphics& g) {
    FillRect(g, RectF(0, 0, (REAL)g_W, (REAL)g_H), C(0, 0, 0));
    DWORD el = GetTickCount() - g_bootTick;

    int flagW = P(126), flagH = P(126);   // 旗帜位图是正方形画布，按方框画不变形
    int gap = P(20);
    int wW = MeasureW(L"Windows", fBootLogo);
    int wX = MeasureW(L"xp", fBootXP);
    int wP = MeasureW(L"Professional", fBootSub);
    int textW = wW + P(8) + wX;
    int totalW = flagW + gap + textW;
    int left = (g_W - totalW) / 2;
    int top = (int)(g_H * 0.355);

    DrawFlag(g, RectF((REAL)left, (REAL)(top + P(2)), (REAL)flagW, (REAL)flagH), true);

    int tx = left + flagW + gap;
    Txt(g, L"Microsoft\u00AE", fBootMicro, C(228, 228, 228),
        RectF((REAL)tx, (REAL)(top + P(2)), (REAL)textW, (REAL)P(22)), 0, 0, true);
    Txt(g, L"Windows", fBootLogo, C(255, 255, 255),
        RectF((REAL)tx, (REAL)(top + P(20)), (REAL)(wW + P(6)), (REAL)P(64)), 0, 0, true);
    // xp 比 Windows 抬高一截，跟原版一样
    Txt(g, L"xp", fBootXP, C(255, 138, 26),
        RectF((REAL)(tx + wW + P(4)), (REAL)(top + P(30)), (REAL)(wX + P(10)), (REAL)P(44)), 0, 0, true);
    Txt(g, L"Professional", fBootSub, C(246, 246, 246),
        RectF((REAL)(tx + (textW - wP) / 2), (REAL)(top + P(78)), (REAL)(wP + P(10)), (REAL)P(34)), 0, 0, true);

    // 进度条：胶囊边框 + 内部黑底 + 3 个蓝色方块从左往右循环
    int barW = P(286), barH = P(21);
    int bx = (g_W - barW) / 2;
    int by = (int)(g_H * 0.80);
    RectF bar((REAL)bx, (REAL)by, (REAL)barW, (REAL)barH);
    FillRound(g, bar, (REAL)barH / 2, C(10, 10, 10));
    StrokeRound(g, bar, (REAL)barH / 2, C(128, 128, 128), P(1.4f));

    if (el > 220) {
        GraphicsState st = g.Save();
        g.SetClip(bar);
        int inner = barW - P(8);
        int bw = P(34), bh = barH - P(6);
        int period = inner + bw;
        int off = (int)((el - 220) * (P(150) / 620.0f)) % period;
        for (int k = 0; k < 3; ++k) {
            int x = bx + P(4) + ((off + k * (period / 3)) % period) - bw;
            RectF blk((REAL)x, (REAL)(by + P(3)), (REAL)bw, (REAL)bh);
            if (blk.X + blk.Width < bar.X || blk.X > bar.X + bar.Width) continue;
            FillRound(g, blk, (REAL)P(3), C(46, 96, 178));
            FillRound(g, RectF(blk.X + P(1), blk.Y + P(1), blk.Width - P(2), blk.Height * 0.55f), (REAL)P(2), C(116, 168, 232));
        }
        g.Restore(st);
    }

    // 底部小字
    Txt(g, L"Microsoft Corporation", fBootMicro, C(90, 90, 90),
        RectF(0, (REAL)(g_H - P(38)), (REAL)g_W, (REAL)P(18)), 1, 0);
}
static void DrawShutdown(Graphics& g) {
    GradV(g, RectF(0, 0, (REAL)g_W, (REAL)g_H), { {0,C(64,110,196)},{0.55f,C(40,78,160)},{1,C(14,32,88)} });
    // 柔光，避免图标像“贴上去的一块”
    {
        REAL cx = (REAL)g_W / 2, cy = (REAL)(g_H / 2 - P(70));
        for (int i = 6; i >= 1; --i) {
            REAL r = P(70) + P(9) * i;
            SolidBrush sb(C(255, 255, 255, (BYTE)(6 + i)));
            g.FillEllipse(&sb, RectF(cx - r, cy - r, r * 2, r * 2));
        }
    }
    DrawFlag(g, RectF((REAL)(g_W / 2 - P(74)), (REAL)(g_H / 2 - P(134)), P(148), P(128)), true);
    Txt(g, L"Windows 正在关机...", fBig, C(255, 255, 255),
        RectF(0, (REAL)(g_H / 2 - P(6)), (REAL)g_W, P(40)), 1, 0);
    Txt(g, L"（计算机将在 3 秒后关闭）", fSmall, C(206, 220, 248),
        RectF(0, (REAL)(g_H / 2 + P(40)), (REAL)g_W, P(26)), 1, 0);
}

// ================= 总绘制 =================
// ---- 公开发布版补充：登录进桌面后飘一条"按 Esc 退出"的提示，5 秒后淡出 ----
static void ShowExitTip() {
    g_tipTick = GetTickCount();
    if (!g_tipTick) g_tipTick = 1;
    if (g_hwnd) SetTimer(g_hwnd, 7, 100, nullptr);
}

static void DrawExitTip(Graphics& g) {
    if (!g_tipTick) return;
    const DWORD hold = 6500, fin = 1000;
    DWORD el = GetTickCount() - g_tipTick;
    if (el >= hold) { g_tipTick = 0; return; }
    int a = 255;
    if (el < 300) a = (int)(el * 255 / 300);
    else if (el + fin > hold) a = (int)((hold - el) * 255 / fin);
    if (a <= 0) return;
    if (a > 255) a = 255;

    Font* f = fTip ? fTip : fUI;
    std::wstring s1 = L"按 Esc 退出模拟器";
    std::wstring s2 = L"Win 键 打开开始菜单　·　F1 查看说明";
    int w1 = MeasureW(s1, f), w2 = MeasureW(s2, f);
    int w = (w1 > w2 ? w1 : w2) + P(44);
    int h = P(58);
    int x = (g_W - w) / 2;
    int y = g_H - TaskbarH() - h - P(40);
    RectF box((REAL)x, (REAL)y, (REAL)w, (REAL)h);
    GraphicsPath p;
    float d = (float)P(9) * 2;
    p.AddArc(box.X, box.Y, d, d, 180, 90);
    p.AddArc(box.X + box.Width - d, box.Y, d, d, 270, 90);
    p.AddArc(box.X + box.Width - d, box.Y + box.Height - d, d, d, 0, 90);
    p.AddArc(box.X, box.Y + box.Height - d, d, d, 90, 90);
    p.CloseFigure();
    SolidBrush bg(C(12, 32, 78, a * 205 / 255));
    g.FillPath(&bg, &p);
    Pen pn(C(150, 195, 255, a * 90 / 255), (REAL)PF(1));
    g.DrawPath(&pn, &p);
    Txt(g, s1, f, C(255, 255, 255, a), RectF(box.X, box.Y + P(8), box.Width, P(22)), 1, 1);
    Txt(g, s2, fSmall, C(198, 220, 255, a), RectF(box.X, box.Y + P(31), box.Width, P(20)), 1, 1);
}

static void DrawAll(Graphics& g) {
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.SetCompositingQuality(CompositingQualityHighSpeed);
    if (g_shutting) { DrawShutdown(g); return; }
    if (g_boot) { DrawBoot(g); return; }
    if (g_welcome) { DrawWelcome(g); return; }
    DrawDesktop(g);
    // 按 z 顺序绘制窗口
    std::vector<int> order;
    for (auto& w : g_wins) order.push_back(w.id);
    std::sort(order.begin(), order.end(), [](int a, int b) {
        XpWindow* wa = FindWin(a); XpWindow* wb = FindWin(b);
        return (wa ? wa->z : 0) < (wb ? wb->z : 0);
    });
    for (int id : order) {
        XpWindow* w = FindWin(id);
        if (w) DrawWindow(g, *w, g_active == w->id);
    }
    DrawTaskbar(g);
    if (g_startOpen) DrawStartMenu(g);
    if (g_menuOpen) DrawPopupMenu(g);
    DrawExitTip(g);
}

// ================= 菜单构建 =================
static void CloseMenu() {
    g_menuOpen = false; g_menuHover = -1; g_menuSub = -1; g_menuSubHover = -1;
}
static void OpenMenu(std::vector<MItem> items, int x, int y, int owner) {
    if (items.empty()) return;
    g_menuItems = items;
    g_menuW = PopupMenuWidth(items);
    int h = PopupMenuHeight(items);
    if (x + g_menuW > g_W - P(4)) x = g_W - P(4) - g_menuW;
    if (y + h > g_H - TaskbarH() - P(4)) y -= h;
    if (y < P(2)) y = P(2);
    if (x < P(2)) x = P(2);
    g_menuX = x; g_menuY = y;
    g_menuOpen = true; g_menuHover = -1; g_menuSub = -1; g_menuSubHover = -1;
    g_menuOwner = owner;
    InvalidateAll();
}
static void DoMenuCommand(const std::function<void()>& fn) {
    CloseMenu();
    Snd(L"click.wav");
    if (fn) fn();
    InvalidateAll();
}

static std::vector<MItem> BuildMenu(XpWindow& w, int idx) {
    int id = w.id;
    std::vector<MItem> m;
    auto add = [&](const wchar_t* s) { MItem it = MI(s); m.push_back(it); };
    auto addAct = [&](const wchar_t* s, std::function<void()> fn) { MItem it = MI(s); it.act = fn; m.push_back(it); };
    if (w.app == APP_NOTEPAD) {
        if (idx == 0) {
            addAct(L"新建", [id]() { if (XpWindow* ww = FindWin(id)) { ww->text.clear(); ww->caret = 0; ww->scroll = 0; } });
            addAct(L"打开...", [id]() { if (XpWindow* ww = FindWin(id)) { ww->text = L"这台机器上还没存过文件。\r\n可以随便敲点字试试记事本。"; ww->caret = (int)ww->text.size(); } });
            add(L"保存");
            add(L"另存为...");
            m.push_back(MISep());
            add(L"页面设置...");
            add(L"打印...");
            m.push_back(MISep());
            addAct(L"退出", [id]() { CloseWin(id); });
        } else if (idx == 1) {
            MItem undo = MI(L"撤销");
            undo.disabled = w.undoText.empty();
            undo.act = [id]() {
                if (XpWindow* ww = FindWin(id)) {
                    std::wstring t = ww->text; int c0 = ww->caret;
                    ww->text = ww->undoText; ww->caret = ww->undoCaret;
                    ww->undoText = t; ww->undoCaret = c0;
                    NpClearSel(*ww);
                    NotepadClampCaret(*ww); NotepadEnsureVisible(*ww);
                }
            };
            m.push_back(undo);
            m.push_back(MISep());
            bool hasSel = NpHasSel(w);
            MItem cut = MI(L"剪切"); cut.disabled = !hasSel;
            cut.act = [id]() { if (XpWindow* ww = FindWin(id)) NotepadCopy(*ww, true); };
            m.push_back(cut);
            MItem cp = MI(L"复制"); cp.disabled = !hasSel;
            cp.act = [id]() { if (XpWindow* ww = FindWin(id)) NotepadCopy(*ww, false); };
            m.push_back(cp);
            MItem ps = MI(L"粘贴");
            ps.disabled = !IsClipboardFormatAvailable(CF_UNICODETEXT);
            ps.act = [id]() { if (XpWindow* ww = FindWin(id)) NotepadPaste(*ww); };
            m.push_back(ps);
            MItem del = MI(L"删除"); del.disabled = !hasSel;
            del.act = [id]() { if (XpWindow* ww = FindWin(id)) NotepadDeleteSel(*ww); };
            m.push_back(del);
            m.push_back(MISep());
            addAct(L"全选", [id]() { if (XpWindow* ww = FindWin(id)) NotepadSelectAll(*ww); });
            addAct(L"时间/日期", [id]() {
                if (XpWindow* ww = FindWin(id)) {
                    SYSTEMTIME st; GetLocalTime(&st);
                    wchar_t buf[64]; swprintf_s(buf, L"%d:%02d %d-%02d-%02d", st.wHour, st.wMinute, (int)st.wYear, (int)st.wMonth, (int)st.wDay);
                    NotepadInsert(*ww, buf);
                }
            });
        } else if (idx == 2) {
            MItem wrap = MI(L"自动换行");
            wrap.checked = w.wrap;
            wrap.act = [id]() { if (XpWindow* ww = FindWin(id)) ww->wrap = !ww->wrap; };
            m.push_back(wrap);
            add(L"字体...");
        } else if (idx == 3) {
            MItem sb = MI(L"状态栏"); sb.checked = false; m.push_back(sb);
        } else if (idx == 4) {
            add(L"帮助主题");
            m.push_back(MISep());
            addAct(L"关于记事本", []() { ShowAboutDialog(); });
        }
    } else if (w.app == APP_EXPLORER) {
        if (idx == 0) {
            add(L"新建");
            add(L"创建快捷方式");
            add(L"删除");
            add(L"重命名");
            m.push_back(MISep());
            add(L"属性");
            m.push_back(MISep());
            addAct(L"关闭", [id]() { CloseWin(id); });
        } else if (idx == 1) {
            MItem cut = MI(L"剪切"); cut.disabled = true; m.push_back(cut);
            MItem cp = MI(L"复制"); cp.disabled = true; m.push_back(cp);
            MItem ps = MI(L"粘贴"); ps.disabled = true; m.push_back(ps);
            m.push_back(MISep());
            add(L"全部选定");
            add(L"反向选择");
        } else if (idx == 2) {
            MItem tb = MI(L"工具栏"); tb.checked = true; m.push_back(tb);
            MItem sb = MI(L"状态栏"); sb.checked = true; m.push_back(sb);
            m.push_back(MISep());
            add(L"大图标");
            add(L"小图标");
            add(L"列表");
            add(L"详细信息");
            m.push_back(MISep());
            addAct(L"刷新", []() {});
        } else if (idx == 3) {
            add(L"添加到收藏夹...");
            add(L"整理收藏夹...");
        } else if (idx == 4) {
            add(L"映射网络驱动器...");
            add(L"断开网络驱动器...");
            m.push_back(MISep());
            add(L"文件夹选项...");
        } else if (idx == 5) {
            addAct(L"帮助和支持中心", []() { ShowAboutDialog(); });
            m.push_back(MISep());
            addAct(L"关于 Windows", []() { ShowAboutDialog(); });
        }
    } else if (w.app == APP_MINES) {
        if (idx == 0) {
            addAct(L"开局", [id]() { if (XpWindow* ww = FindWin(id)) { StartMines(*ww); } });
            m.push_back(MISep());
            auto lvl = [&](const wchar_t* s, int level, bool checked) {
                MItem it = MI(s); it.checked = checked;
                it.act = [id, level]() {
                    XpWindow* ww = FindWin(id);
                    if (!ww) return;
                    int cols = level == 0 ? 9 : 16;
                    int rows = level == 0 ? 9 : 16;
                    int mines = level == 0 ? 10 : (level == 1 ? 40 : 99);
                    ww->cols = cols; ww->rows = rows; ww->nMines = mines;
                    ww->state = 0;
                    int cell = P(20);
                    int cw = cols * cell + P(24);
                    int chh = P(36) + rows * cell + P(30);
                    ww->rc = MkRect(ww->rc.left, ww->rc.top, cw + BorderW() * 2, chh + BorderW() * 2 + TitleH() + MenuBarH());
                    ww->rcNormal = ww->rc;
                    StartMines(*ww);
                };
                m.push_back(it);
            };
            lvl(L"初级", 0, w.cols == 9);
            lvl(L"中级", 1, w.cols == 16 && w.rows == 16 && w.nMines == 40);
            lvl(L"高级", 2, w.cols == 16 && w.rows == 16 && w.nMines == 99);
            m.push_back(MISep());
            addAct(L"退出", [id]() { CloseWin(id); });
        } else if (idx == 1) {
            addAct(L"关于扫雷", []() { ShowAboutDialog(); });
        }
    }
    return m;
}

// ================= 快捷键辅助 =================
// Alt+字母：打开当前窗口菜单栏对应的下拉菜单（和真 XP 一样）
static void OpenWinMenu(XpWindow& w, int idx) {
    if (!HasMenuBar(w.app)) return;
    std::vector<std::wstring> labs = MenuLabels(w.app);
    if (idx < 0 || idx >= (int)labs.size()) return;
    ActivateWin(w.id);
    w.menuHover = idx;
    std::vector<int> widths = MenuWidths(w);
    RECT ca = ClientAreaRc(w);
    int mx = ca.left + P(2);
    for (int i = 0; i < idx; ++i) mx += widths[i];
    OpenMenu(BuildMenu(w, idx), mx, ca.top + MenuBarH() - P(1), w.id);
}
static int MenuAccelIndex(AppKind a, int vk) {
    std::vector<std::wstring> labs = MenuLabels(a);
    wchar_t ch = (wchar_t)vk;
    if (ch >= L'a' && ch <= L'z') ch = (wchar_t)(ch - L'a' + L'A');
    for (size_t i = 0; i < labs.size(); ++i) {
        size_t p = labs[i].find(L'(');
        if (p != std::wstring::npos && p + 1 < labs[i].size()) {
            wchar_t c = labs[i][p + 1];
            if (c >= L'a' && c <= L'z') c = (wchar_t)(c - L'a' + L'A');
            if (c == ch) return (int)i;
        }
    }
    return -1;
}

// ================= 开始菜单命令 =================
static void StartMenuCommand(int id) {
    switch (id) {
    case 1: OpenApp(APP_EXPLORER, L"Internet Explorer"); break;
    case 2: OpenApp(APP_EXPLORER, L"Outlook Express"); break;
    case 3: OpenApp(APP_EXPLORER, L"Windows Media Player"); break;
    case 4: OpenApp(APP_EXPLORER, L"Windows Messenger"); break;
    case 5: case 6: ShowAboutDialog(); break;
    case 20: OpenApp(APP_EXPLORER, L"我的文档"); break;
    case 21: OpenApp(APP_EXPLORER, L"我最近的文档"); break;
    case 22: OpenApp(APP_EXPLORER, L"我的图片"); break;
    case 23: OpenApp(APP_EXPLORER, L"我的音乐"); break;
    case 24: OpenApp(APP_EXPLORER, L"我的电脑"); break;
    case 25: OpenApp(APP_EXPLORER, L"控制面板"); break;
    case 26: OpenApp(APP_EXPLORER, L"打印机和传真"); break;
    case 27: ShowAboutDialog(); break;
    case 28: OpenApp(APP_EXPLORER, L"搜索结果"); break;
    case 29: OpenApp(APP_RUN); break;
    case 30: Snd(L"logoff.wav"); g_welcome = 1; break;
    case 31: OpenApp(APP_SHUTDOWN); break;
    case 60: OpenApp(APP_NOTEPAD); break;
    case 61: OpenApp(APP_MINES); break;
    case 62: OpenApp(APP_EXPLORER, L"我的电脑"); break;
    case 63: OpenApp(APP_EXPLORER, L"我的电脑"); break;
    case 64: OpenApp(APP_EXPLORER, L"控制面板"); break;
    case 65: OpenApp(APP_CONSOLE); break;
    case 66: OpenApp(APP_POWERSHELL); break;
    case 67: OpenApp(APP_QQLOGIN); break;
    case 68: OpenApp(APP_IE); break;
    case 69: OpenApp(APP_STORE); break;
    case 70: OpenApp(APP_DIALUP); break;
    }
}

static void ShowAboutDialog() { Snd(L"ding.wav"); OpenApp(APP_ABOUT); }

// ================= 命令提示符 / Windows PowerShell =================
static std::wstring ConLower(const std::wstring& s) {
    std::wstring t = s;
    for (auto& c : t) { if (c >= L'A' && c <= L'Z') c = (wchar_t)(c + 32); }
    return t;
}
static std::wstring ConTrim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return L"";
    return s.substr(a, b - a + 1);
}
static std::wstring ConArg(const std::wstring& t, size_t i) {
    // 取第 i 个（从 0 数，0 是命令本身）空格分隔的参数
    size_t p = 0; int idx = 0;
    while (idx <= i) {
        while (p < t.size() && (t[p] == L' ' || t[p] == L'\t')) ++p;
        if (p >= t.size()) return L"";
        size_t q = p;
        while (q < t.size() && t[q] != L' ' && t[q] != L'\t') ++q;
        if (idx == i) return t.substr(p, q - p);
        p = q; ++idx;
    }
    return L"";
}
static std::wstring ConRest(const std::wstring& t) {
    // 命令之后剩下的全部内容
    size_t p = t.find(L' ');
    if (p == std::wstring::npos) return L"";
    return ConTrim(t.substr(p + 1));
}
static std::wstring ConsolePrompt(const XpWindow& w) {
    std::wstring p = w.path.empty() ? std::wstring(L"C:\\Documents and Settings\\Administrator") : w.path;
    return (w.app == APP_POWERSHELL ? std::wstring(L"PS ") : std::wstring()) + p + L">";
}
static void ConPrint(XpWindow& w, const std::wstring& s) {
    w.conLines.push_back(s);
    if (w.conLines.size() > 1500) w.conLines.erase(w.conLines.begin(), w.conLines.begin() + 500);
}
static void ConsoleExec(XpWindow& w) {
    std::wstring raw = w.conInput;
    ConPrint(w, ConsolePrompt(w) + raw);
    w.conInput.clear();

    std::wstring t = ConTrim(raw);
    if (t.empty()) return;
    if (w.conHist.empty() || w.conHist.back() != t) w.conHist.push_back(t);
    while (w.conHist.size() > 300) w.conHist.erase(w.conHist.begin());
    w.conHistPos = (int)w.conHist.size();

    std::wstring cmdW = ConLower(ConArg(t, 0));
    std::wstring a1 = ConArg(t, 1);
    bool ps = (w.app == APP_POWERSHELL);

    // -------- 清屏
    if (cmdW == L"cls" || cmdW == L"clear" || cmdW == L"clear-host") {
        w.conLines.clear();
        return;
    }
    // -------- 版本
    if (cmdW == L"ver") {
        if (ps) ConPrint(w, L"Windows PowerShell 1.0 (版本 5.1.2600.5512)");
        else ConPrint(w, L"Microsoft Windows XP [版本 5.1.2600]");
        return;
    }
    // -------- 帮助
    if (cmdW == L"help" || cmdW == L"?" || cmdW == L"get-help") {
        ConPrint(w, L"");
        if (ps) {
            ConPrint(w, L"  Clear-Host     清除控制台");
            ConPrint(w, L"  Get-Date       显示当前日期时间");
            ConPrint(w, L"  Get-ChildItem  列出目录内容");
            ConPrint(w, L"  Get-Process    列出运行中的程序");
            ConPrint(w, L"  Set-Location   切换当前目录");
            ConPrint(w, L"  Write-Output   输出文本");
        } else {
            ConPrint(w, L"  CLS            清除屏幕");
            ConPrint(w, L"  VER            显示系统版本");
            ConPrint(w, L"  DIR            列出目录内容");
            ConPrint(w, L"  CD             切换当前目录");
            ConPrint(w, L"  DATE / TIME    显示日期或时间");
            ConPrint(w, L"  ECHO           显示文本");
            ConPrint(w, L"  TITLE          设置窗口标题");
            ConPrint(w, L"  WHOAMI         显示当前用户");
            ConPrint(w, L"  IPCONFIG       显示网络配置");
            ConPrint(w, L"  TASKLIST       显示正在运行的程序");
            ConPrint(w, L"  START          启动程序（notepad / mines / cmd）");
            ConPrint(w, L"  EXIT           关闭这个窗口");
        }
        ConPrint(w, L"");
        return;
    }
    // -------- 目录
    if (cmdW == L"dir" || cmdW == L"ls" || cmdW == L"get-childitem" || cmdW == L"gci") {
        std::wstring p = w.path.empty() ? std::wstring(L"C:\\Documents and Settings\\Administrator") : w.path;
        if (ps) {
            ConPrint(w, L"");
            ConPrint(w, L"    目录: " + p);
            ConPrint(w, L"");
            ConPrint(w, L"Mode         LastWriteTime     Length Name");
            ConPrint(w, L"----         -------------     ------ ----");
            ConPrint(w, L"d----       2026/11/21    09:00           桌面");
            ConPrint(w, L"d----       2026/11/21    09:00           我的文档");
            ConPrint(w, L"d----       2026/11/21    09:00           图片收藏");
            ConPrint(w, L"d----       2026/11/21    09:00           我的音乐");
            ConPrint(w, L"");
        } else {
            ConPrint(w, L" 驱动器 C 中的卷没有标签。");
            ConPrint(w, L" 卷的序列号是 1234-ABCD");
            ConPrint(w, L"");
            ConPrint(w, L" " + p + L" 的目录");
            ConPrint(w, L"");
            ConPrint(w, L"2026-11-21  09:00    <DIR>          .");
            ConPrint(w, L"2026-11-21  09:00    <DIR>          ..");
            ConPrint(w, L"2026-11-21  09:00    <DIR>          桌面");
            ConPrint(w, L"2026-11-21  09:00    <DIR>          我的文档");
            ConPrint(w, L"2026-11-21  09:00    <DIR>          图片收藏");
            ConPrint(w, L"2026-11-21  09:00    <DIR>          我的音乐");
            ConPrint(w, L"               1 个文件          1,234 字节");
            ConPrint(w, L"               6 个目录  2,147,483,648 可用字节");
            ConPrint(w, L"");
        }
        return;
    }
    // -------- 切换目录
    if (cmdW == L"cd" || cmdW == L"chdir" || cmdW == L"set-location" || cmdW == L"sl") {
        if (a1.empty()) {
            ConPrint(w, w.path.empty() ? std::wstring(L"C:\\Documents and Settings\\Administrator") : w.path);
            return;
        }
        std::wstring cur = w.path.empty() ? std::wstring(L"C:\\Documents and Settings\\Administrator") : w.path;
        if (a1 == L".." || a1 == L"../") {
            size_t p = cur.find_last_of(L'\\');
            if (p != std::wstring::npos && p > 2) w.path = cur.substr(0, p);
            else w.path = L"C:";
        } else if (a1 == L"\\" || a1 == L"/") {
            w.path = L"C:\\";
        } else if (a1.size() >= 2 && a1[1] == L':') {
            w.path = a1;
        } else {
            std::wstring base = cur;
            if (!base.empty() && base.back() == L'\\') base.pop_back();
            w.path = base + L"\\" + a1;
        }
        return;
    }
    // -------- 日期 / 时间
    if (cmdW == L"date" || cmdW == L"time" || cmdW == L"get-date") {
        SYSTEMTIME st; GetLocalTime(&st);
        if (cmdW == L"time") {
            wchar_t b[64]; swprintf_s(b, L"当前时间: %d:%02d:%02d.%02d", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds / 10);
            ConPrint(w, b);
        } else if (cmdW == L"date") {
            wchar_t b[64]; swprintf_s(b, L"当前日期: %d/%d/%d", st.wYear, st.wMonth, st.wDay);
            ConPrint(w, b);
        } else {
            wchar_t b[96];
            swprintf_s(b, L"%d年%d月%d日 星期%d %d:%02d:%02d",
                       st.wYear, st.wMonth, st.wDay, st.wDayOfWeek,
                       st.wHour, st.wMinute, st.wSecond);
            ConPrint(w, b);
        }
        return;
    }
    // -------- 输出文本
    if (cmdW == L"echo" || cmdW == L"write-output" || cmdW == L"write") {
        ConPrint(w, ConRest(t));
        return;
    }
    // -------- 当前用户
    if (cmdW == L"whoami") {
        ConPrint(w, L"desktop-dv36js1\\administrator");
        return;
    }
    // -------- 网络配置
    if (cmdW == L"ipconfig" || cmdW == L"ipconfig/all") {
        ConPrint(w, L"");
        ConPrint(w, L"Windows IP Configuration");
        ConPrint(w, L"");
        ConPrint(w, L"Ethernet adapter 本地连接:");
        ConPrint(w, L"");
        ConPrint(w, L"        Connection-specific DNS Suffix  . :");
        ConPrint(w, L"        IP Address. . . . . . . . . . . . . : 192.168.1.100");
        ConPrint(w, L"        Subnet Mask . . . . . . . . . . . . : 255.255.255.0");
        ConPrint(w, L"        Default Gateway . . . . . . . . . . : 192.168.1.1");
        ConPrint(w, L"");
        return;
    }
    // -------- 进程列表（列出当前打开的窗口）
    if (cmdW == L"tasklist" || cmdW == L"get-process" || cmdW == L"ps") {
        if (ps) {
            ConPrint(w, L"");
            ConPrint(w, L"Handles  NPM(K)    PM(K)      WS(K) VM(M)   CPU(s)     Id ProcessName");
            ConPrint(w, L"-------  ------    -----      ----- -----   ------     -- -----------");
            ConPrint(w, L"     32       4     1200       2400    18     0.05   1088 explorer");
            ConPrint(w, L"     24       3      900       1800    14     0.02   1144 XPDesktop");
            for (auto& q : g_wins) { wchar_t b[160]; swprintf_s(b, L"     20       3      800       1600    12     0.01   %d win_%lld", 1200 + q.id, (long long)q.title.size()); ConPrint(w, b); }
            ConPrint(w, L"");
        } else {
            ConPrint(w, L"");
            ConPrint(w, L"映像名称                   PID 会话名              会话#       内存使用");
            ConPrint(w, L"========================= ====== ================ =========== ============");
            ConPrint(w, L"System Idle Process           0 Console                 0         28 K");
            ConPrint(w, L"explorer.exe               1088 Console                 0      8,164 K");
            ConPrint(w, L"XPDesktop.exe              1144 Console                 0     12,308 K");
            for (auto& q : g_wins) {
                wchar_t b[160];
                swprintf_s(b, L"%-25s %6d Console                 0      6,220 K", q.title.c_str(), 1200 + q.id);
                ConPrint(w, b);
            }
            ConPrint(w, L"");
        }
        return;
    }
    // -------- 设置标题
    if (cmdW == L"title") {
        std::wstring nt = ConRest(t);
        if (!nt.empty()) w.title = nt;
        return;
    }
    // -------- 启动程序
    if (cmdW == L"start" || cmdW == L"notepad" || cmdW == L"mines" || cmdW == L"cmd" || cmdW == L"powershell") {
        std::wstring what = ConLower(cmdW == L"start" ? a1 : cmdW);
        if (what == L"notepad" || what == L"记事本") { OpenApp(APP_NOTEPAD); return; }
        if (what == L"mines" || what == L"minesweeper" || what == L"扫雷") { OpenApp(APP_MINES); return; }
        if (what == L"cmd" || what == L"命令提示符") { OpenApp(APP_CONSOLE); return; }
        if (what == L"powershell" || what == L"ps") { OpenApp(APP_POWERSHELL); return; }
        if (what == L"explorer" || what == L"我的电脑") { OpenApp(APP_EXPLORER, L"我的电脑"); return; }
        if (what == L"control" || what == L"控制面板") { OpenApp(APP_EXPLORER, L"控制面板"); return; }
        ConPrint(w, ps ? L"Start-Process : 找不到程序“" + what + L"”。" 
                      : L"系统找不到指定的程序 " + what + L"。");
        return;
    }
    // -------- 暂停
    if (cmdW == L"pause") {
        ConPrint(w, L"请按任意键继续. . .");
        return;
    }
    // -------- 网络小工具
    if (cmdW == L"ping") {
        if (a1.empty()) { ConPrint(w, L"用法: ping 主机名"); return; }
        ConPrint(w, L"");
        ConPrint(w, L"正在 Ping " + a1 + L" [192.168.1.1] 具有 32 字节的数据:");
        ConPrint(w, L"来自 192.168.1.1 的回复: 字节=32 时间=1ms TTL=64");
        ConPrint(w, L"来自 192.168.1.1 的回复: 字节=32 时间=1ms TTL=64");
        ConPrint(w, L"来自 192.168.1.1 的回复: 字节=32 时间=2ms TTL=64");
        ConPrint(w, L"来自 192.168.1.1 的回复: 字节=32 时间=1ms TTL=64");
        ConPrint(w, L"");
        ConPrint(w, L"192.168.1.1 的 Ping 统计信息:");
        ConPrint(w, L"    数据包: 已发送 = 4，已接收 = 4，丢失 = 0 (0% 丢失)，");
        ConPrint(w, L"往返行程的估计时间(以毫秒为单位):");
        ConPrint(w, L"    最短 = 1ms，最长 = 2ms，平均 = 1ms");
        ConPrint(w, L"");
        return;
    }
    // -------- 关机
    if (cmdW == L"shutdown") {
        StartMenuCommand(31);
        return;
    }
    // -------- 颜色（真 cmd 支持，这里只记录不改变）
    if (cmdW == L"color") return;
    if (cmdW == L"set" || cmdW == L"path") {
        ConPrint(w, L"Path=C:\\WINDOWS\\system32;C:\\WINDOWS;C:\\WINDOWS\\System32\\Wbem");
        return;
    }
    // -------- 退出
    if (cmdW == L"exit" || cmdW == L"quit") {
        int id = w.id;
        CloseWin(id);
        return;
    }
    // -------- 未知命令
    Snd(L"error.wav");
    if (ps) {
        ConPrint(w, L"" + ConArg(t, 0) + L" : 无法将“" + ConArg(t, 0) + L"”项识别为 cmdlet、函数、脚本文件或可运行程序的名称。");
        ConPrint(w, L"请检查名称的拼写，如果包括路径，请确保路径正确，然后再试一次。");
    } else {
        ConPrint(w, L"'" + ConArg(t, 0) + L"' 不是内部或外部命令，也不是可运行的程序");
        ConPrint(w, L"或批处理文件。");
    }
    ConPrint(w, L"");
}

static void ConsoleKey(XpWindow& w, WPARAM vk) {
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (vk == VK_RETURN) { ConsoleExec(w); return; }
    if (vk == VK_BACK) { if (!w.conInput.empty()) w.conInput.pop_back(); return; }
    if (vk == VK_ESCAPE) { w.conInput.clear(); return; }
    if (vk == VK_UP) {
        if (!w.conHist.empty() && w.conHistPos > 0) {
            --w.conHistPos;
            w.conInput = w.conHist[w.conHistPos];
        }
        return;
    }
    if (vk == VK_DOWN) {
        if (w.conHistPos + 1 < (int)w.conHist.size()) {
            ++w.conHistPos;
            w.conInput = w.conHist[w.conHistPos];
        } else {
            w.conHistPos = (int)w.conHist.size();
            w.conInput.clear();
        }
        return;
    }
    if (vk == VK_HOME || vk == VK_END || vk == VK_LEFT || vk == VK_RIGHT) return;
    if (ctrl && vk == 'C') {
        ConPrint(w, ConsolePrompt(w) + w.conInput + L"^C");
        w.conInput.clear();
        return;
    }
    if (ctrl && vk == 'V') {
        std::wstring s = PasteFromClipboard();
        for (auto& c : s) {
            if (c == L'\r') continue;
            if (c == L'\n') { w.conInput += L' '; continue; }
            if (c >= 32) w.conInput += c;
        }
        return;
    }
    if (ctrl && vk == 'A') { w.conInput.clear(); return; }
    if (vk == VK_F7) {
        for (auto& h : w.conHist) ConPrint(w, h);
        return;
    }
}

static void ConsoleChar(XpWindow& w, wchar_t ch) {
    if (ch >= 32 && ch != 127 && w.conInput.size() < 500) w.conInput += ch;
}

// ================= QQ2004 =================
static std::wstring NowHM() {
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t b[16];
    swprintf_s(b, L"%02d:%02d", st.wHour, st.wMinute);
    return b;
}
// 聊天记录里的时间戳带秒——真机 QQ2004 就是 20:15:32 这个格式
static std::wstring NowHMS() {
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t b[16];
    swprintf_s(b, L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
    return b;
}
static std::vector<std::pair<std::wstring, std::wstring>> g_qqRep;
static std::vector<std::wstring> g_qqCasual;     // *|答| 万能接话：不挑话题，什么场合都能回
static std::vector<std::wstring> g_qqCasualMe;   // *|述| 自述式短句：只在没命中又没合适接话时兜底
static std::vector<std::wstring> g_qqAsk;        // *|问| 追问句：只在对方说了长句时接
static bool g_qqRepLoaded = false;
static std::wstring QQLower(const std::wstring& s) {
    std::wstring t = s;
    for (auto& c : t) {
        if (c >= L'A' && c <= L'Z') c = (wchar_t)(c + 32);
        else if (c >= 0xFF21 && c <= 0xFF3A) c = (wchar_t)(c - 0xFEE0 + 32);
    }
    return t;
}
static void LoadQQReplies() {
    if (g_qqRepLoaded) return;
    g_qqRepLoaded = true;
    std::wstring path = g_exePath + L"\\assets\\qq_replies.txt";
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER sz{}; GetFileSizeEx(h, &sz);
    std::string buf;
    if (sz.QuadPart > 0 && sz.QuadPart < 8 * 1024 * 1024) {
        buf.resize((size_t)sz.QuadPart);
        DWORD rd = 0;
        ReadFile(h, &buf[0], (DWORD)buf.size(), &rd, nullptr);
        buf.resize(rd);
    }
    CloseHandle(h);
    if (buf.empty()) return;
    int wn = MultiByteToWideChar(CP_UTF8, 0, buf.c_str(), (int)buf.size(), nullptr, 0);
    std::wstring wbuf(wn, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, buf.c_str(), (int)buf.size(), &wbuf[0], wn);
    size_t pos = 0;
    while (pos < wbuf.size()) {
        size_t nl = wbuf.find(L'\n', pos);
        std::wstring line = wbuf.substr(pos, (nl == std::wstring::npos ? wbuf.size() : nl) - pos);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        size_t bar = line.find(L'|');
        if (bar != std::wstring::npos && bar > 0) {
            std::wstring kw = line.substr(0, bar), rp = line.substr(bar + 1);
            if (kw == L"*") {
                // *|答|句子 = 万能接话；*|述|句子 = 自述句；不带前缀的按接话处理
                if (rp.size() > 2 && rp[0] == L'\u7b54' && rp[1] == L'|') g_qqCasual.push_back(rp.substr(2));
                else if (rp.size() > 2 && rp[0] == L'\u8ff0' && rp[1] == L'|') g_qqCasualMe.push_back(rp.substr(2));
                else if (rp.size() > 2 && rp[0] == L'\u95ee' && rp[1] == L'|') g_qqAsk.push_back(rp.substr(2));
                else if (!rp.empty()) g_qqCasual.push_back(rp);
            }
            else if (!rp.empty()) g_qqRep.push_back(std::make_pair(kw, rp));
        }
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
    }
}
static void QQLogin(XpWindow& w) {
    std::wstring num = ConTrim(w.qqNum);
    if (num.empty()) {
        w.qqErr = (w.qqTab == 2) ? L"请输入电子邮箱地址。" : (w.qqTab == 1 ? L"请输入手机号码。" : L"请输入QQ号码。");
        Snd(L"error.wav");
        InvalidateAll();
        return;
    }
    if (w.qqPass.empty()) {
        w.qqErr = L"您输入的密码不正确，请重新输入。";
        Snd(L"error.wav");
        w.qqField = 1;
        InvalidateAll();
        return;
    }
    int id = w.id;
    CloseWin(id);
    OpenApp(APP_QQ);
    Snd(L"qq_global.wav");
}
static void QQStartChat(int idx) {
    if (idx < 0 || idx >= QQ_FRIEND_COUNT + 1) return;
    CreateWindowOf(APP_QQCHAT, L"");
    XpWindow* w = ActiveWin();
    if (!w) return;
    w->qqName = QQ_LIST[idx].name;
    w->qqAva = idx;
    w->title = L"与" + w->qqName + L"聊天中";
    w->chatLines.clear();
    w->qqOut.clear();
    w->qqOutAt.clear();
    w->qqLastReply.clear();
    w->qqLastKw.clear();
    w->chatLines.push_back(L"系统消息：欢迎使用 QQ2004");
    InvalidateAll();
}
// 从候选里随机挑一条，尽量避开刚说过的那句（真人不会复读上一句）
static std::wstring QQRandomFrom(std::vector<const std::wstring*>& c, const std::wstring& avoid) {
    if (c.empty()) return L"";
    for (int k = 0; k < 8; ++k) {
        const std::wstring& s = *c[(size_t)(rand() % (int)c.size())];
        if (s != avoid) return s;
    }
    return *c[(size_t)(rand() % (int)c.size())];
}

// 按标点拆句：真人在 QQ 上经常一句话敲回车发一条
static void QQSplit(const std::wstring& s, std::vector<std::wstring>& out, int maxN) {
    std::wstring cur;
    for (size_t i = 0; i < s.size(); ++i) {
        wchar_t c = s[i];
        if (c == L'\u2026' && i + 1 < s.size() && s[i + 1] == L'\u2026') { cur += c; cur += s[++i]; }
        else cur += c;
        bool stop = (c == L'\u3002' || c == L'\uFF01' || c == L'\uFF1F' || c == L'!' || c == L'?' || c == L'\u2026');
        if (stop && !cur.empty()) {
            out.push_back(cur);
            cur.clear();
            if ((int)out.size() >= maxN) break;
        }
    }
    if (!cur.empty()) {
        if ((int)out.size() >= maxN) out.back() += cur;
        else out.push_back(cur);
    }
    if (out.empty()) out.push_back(s);
}

static void QQSend(XpWindow& w) {
    std::wstring t = ConTrim(w.chatInput);
    if (t.empty()) return;
    w.chatInput.clear();
    w.chatSel = 0;
    w.chatLines.push_back(L"我 " + NowHMS() + L": " + t);
    int idx = w.qqAva;
    if (idx >= 0 && idx < QQ_FRIEND_COUNT + 1 && !QQ_LIST[idx].online) {
        w.chatLines.push_back(L"系统消息：" + std::wstring(QQ_LIST[idx].name) + L" 当前不在线，消息已发送到服务器。");
        Snd(L"qq_system.wav");
        InvalidateAll();
        return;
    }
    LoadQQReplies();
    std::wstring low = QQLower(t);
    size_t bestLen = 0;
    std::wstring bestKw;
    for (auto& r : g_qqRep) {
        if (r.first.size() <= bestLen) continue;
        if (low.find(QQLower(r.first)) != std::wstring::npos) { bestLen = r.first.size(); bestKw = r.first; }
    }
    std::wstring rep;
    if (bestLen > 0) {
        std::vector<const std::wstring*> cands;
        for (auto& r : g_qqRep) if (r.first == bestKw) cands.push_back(&r.second);
        rep = QQRandomFrom(cands, w.qqLastReply);
    }
    if (rep.empty()) {
        // 没命中关键词：先挑不挑话题的接话句（嗯嗯/我懂/真的假的/然后呢），
        // 绝不拿“风有点大”这种自述句去回“今天上班好累”，那样一眼假
        std::vector<const std::wstring*> pool;
        // 对方讲了一长段，偶尔接一句“然后呢”才像在认真听；短消息就只答不问
        bool useAsk = (t.size() > 8) && ((rand() % 100) < 28);
        std::vector<std::wstring>& src = useAsk ? g_qqAsk : g_qqCasual;
        for (auto& c : src) {
            // 对方就丢来两三个字，回一句“就这样结束了？”会显得没在听，短问短答最像人
            if (t.size() <= 4) { if (c.size() <= 8) pool.push_back(&c); }
            else pool.push_back(&c);
        }
        if (pool.empty()) for (auto& c : g_qqCasual) pool.push_back(&c);
        rep = QQRandomFrom(pool, w.qqLastReply);
        if (rep.empty()) {
            std::vector<const std::wstring*> pool2;
            for (auto& c : g_qqCasualMe) if (c.size() <= 20) pool2.push_back(&c);
            rep = QQRandomFrom(pool2, w.qqLastReply);
        }
    }
    if (rep.empty()) rep = L"在的";
    w.qqLastReply = rep;
    w.qqLastKw = bestKw;

    // 排队送达：长句偶尔拆成两条，间隔几百毫秒，像一个个字敲出来的
    std::vector<std::wstring> parts;
    if (rep.size() > 26 && (rand() % 100) < 45) QQSplit(rep, parts, 2);
    else parts.push_back(rep);

    w.qqOut.clear();
    w.qqOutAt.clear();
    int at = (int)GetTickCount();
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) at += 450 + (int)(rand() % 600);
        at += 650 + (int)parts[i].size() * 52 + (int)(rand() % 700);
        w.qqOut.push_back(parts[i]);
        w.qqOutAt.push_back(at);
    }
    InvalidateAll();
}
// ================= 应用商店里装出来的程序 =================
//  每个都不一样：飞车/泡泡堂/CS/炫舞/劲舞团 能玩；千千静听/酷狗/暴风 能放；迅雷/WinRAR 能干活；
//  传奇/梦幻 能打怪升级；浩方/联众 能进房间。QQ空间、4399 直接开 IE。
static const wchar_t* PROD_SONGS[] = {
    L"01. 老鼠爱大米 - 杨臣刚", L"02. 两只蝴蝶 - 庞龙", L"03. 童话 - 光良",
    L"04. 七里香 - 周杰伦", L"05. 2002 年的第一场雪 - 刀郎"
};
static const int PROD_SONG_COUNT = 5;
static const wchar_t* PROD_TASKS[] = {
    L"QQ2004 正式版.exe", L"CS1.6 硬盘版.rar", L"火影忍者 第 128 集.rmvb", L"千千静听 4.6.exe"
};

static void ProdInit(XpWindow& w) {
    w.ps0 = 0; w.ps1 = 3; w.ps2 = 1;
    w.psx = 1; w.psy = 0;
    w.pmsg.clear();
    w.ptick = GetTickCount();
    w.pmap.assign(81, 0);
    int app = w.prod;
    if (app == 0) {                        // QQ 飞车
        w.pmap.assign(13, -1);              // 0..2 对手距离，3..12 十行障碍
        w.pmap[0] = 0; w.pmap[1] = 0; w.pmap[2] = 0;
        for (int i = 0; i < 10; ++i) if (i % 2 == 0) w.pmap[3 + i] = (int)(rand() % 3);
        w.ps0 = 0;
        w.rcSpd = 0; w.rcLat = 0; w.rcNitro = 0;
        w.rcDist = 0; w.rcLap = 1; w.rcCd = 3000; w.rcTime = 0;
        w.rcBoost = 0; w.rcRank = 4; w.rcFinish = 0; w.rcDrift = 0;
    } else if (app == 2) {                 // 泡泡堂：9x9 地图
        for (int i = 0; i < 81; ++i) {
            int cx = i % 9, cy = i / 9;
            if (cx == 0 || cy == 0 || cx == 8 || cy == 8) { w.pmap[i] = 2; continue; }
            if (cx % 2 == 0 && cy % 2 == 0) { w.pmap[i] = 2; continue; }
            w.pmap[i] = ((rand() % 100) < 42) ? 1 : 0;
        }
        w.pmap[1 * 9 + 1] = 0; w.pmap[1 * 9 + 2] = 0; w.pmap[2 * 9 + 1] = 0;
        w.psx = 1; w.psy = 1;
        w.ps2 = 0;                          // 炸弹计时
    } else if (app == 1 || app == 6) {      // 炫舞 / 劲舞团：4 轨音符
        w.pmap.assign(4, -1);
        w.ps0 = 0; w.ps1 = 0;               // 分数 / 连击
    } else if (app == 3 || app == 5) {      // 传奇 / 梦幻
        w.ps0 = 1; w.ps1 = 0; w.ps2 = 100;  // 等级 / 经验 / 怪物血
        w.pmsg = L"野外的怪已经刷出来了，点“攻击”开打。";
    } else if (app == 4) {                  // CS 1.6：回合制
        w.csState = 0; w.csTimer = 115; w.csFreeze = 5;
        w.csCT = 0; w.csT = 0; w.csKills = 0; w.csNeed = 5;
        w.csAmmo = 12; w.csMag = 12; w.csHp = 100; w.csArmor = 0;
        w.csWeapon = 0; w.csMoney = 800; w.csEnemyHp = 100;
        w.csFeed.clear(); w.csFlash = 0; w.csMs = 0;
        w.psx = P(430); w.psy = P(30);
        w.pmsg = L"";
    } else if (app == 8 || app == 9 || app == 10) {
        w.ps0 = 0; w.ps1 = 0; w.ps2 = 1;    // 进度 / 曲目 / 播放中
        w.pmsg = PROD_SONGS[0];
    } else if (app == 11) {                 // 迅雷
        w.pmap.assign(4, 0);
        w.pmap[0] = 46; w.pmap[1] = 12; w.pmap[2] = 100; w.pmap[3] = 78;
    } else if (app == 12) {                 // WinRAR
        w.ps0 = 0; w.ps2 = 0;
        w.pmsg = L"选中文件后点“添加”开始压缩。";
    } else if (app == 7 || app == 15) {     // 浩方 / 联众
        w.ps2 = 0;
        w.pmsg = L"选一个房间，点“进入”。";
    }
}

static void ProdHeader(Graphics& g, XpWindow& w, const std::wstring& sub) {
    RECT c = ContentRect(w);
    RectF hr((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)P(26));
    GradV(g, hr, { {0,C(248,250,253)},{1,C(226,233,244)} });
    g.DrawLine(&Pen(C(168, 182, 202), 1), PointF(hr.X, hr.Y + hr.Height), PointF(hr.X + hr.Width, hr.Y + hr.Height));
    Txt(g, STORE_APPS[w.prod].name, fUIB, C(30, 44, 66), RectF(hr.X + P(10), hr.Y, (REAL)P(200), hr.Height), 0, 1);
    Txt(g, sub, fSmall, C(80, 92, 110), RectF(hr.X + P(150), hr.Y, hr.Width - P(160), hr.Height), 2, 1);
}

// ---------- 小工具：带光泽的面板 ----------
static void GlossPanel(Graphics& g, const RectF& r, const Color& top, const Color& bot, const Color& edge) {
    GradV(g, r, { {0, top},{1, bot} });
    g.DrawRectangle(&Pen(edge, 1), RectF(r.X, r.Y, r.Width - 1, r.Height - 1));
    SolidBrush hl(Color(255, 255, 255, 70));
    g.FillRectangle(&hl, RectF(r.X + 1, r.Y + 1, r.Width - 2, r.Height * 0.42f));
}

static void Poly(Graphics& g, const PointF* pts, int n, const Color& c) {
    SolidBrush b(c);
    g.FillPolygon(&b, pts, n);
}

// ---------- QQ 飞车（伪 3D 赛道） ----------
static void RaceCar(Graphics& g, float x, float y, float sc, const Color& body, bool hero) {
    float w = P(108) * sc, h = P(74) * sc;
    Color lo((BYTE)(body.GetR() * 0.46f), (BYTE)(body.GetG() * 0.46f), (BYTE)(body.GetB() * 0.46f));
    Color mid(body.GetR(), body.GetG(), body.GetB());
    Color hi((BYTE)((std::min)(255, (int)body.GetR() + 55)), (BYTE)((std::min)(255, (int)body.GetG() + 55)),
             (BYTE)((std::min)(255, (int)body.GetB() + 55)));
    // 影子
    g.FillEllipse(&SolidBrush(C(0, 0, 0, 90)), RectF(x - w * 0.52f, y + h * 0.30f, w * 1.04f, h * 0.26f));
    // 轮胎（露出车侧）
    SolidBrush tire(C(26, 26, 30));
    g.FillRectangle(&tire, RectF(x - w * 0.56f, y - h * 0.02f, w * 0.15f, h * 0.34f));
    g.FillRectangle(&tire, RectF(x + w * 0.41f, y - h * 0.02f, w * 0.15f, h * 0.34f));
    g.FillRectangle(&SolidBrush(C(60, 60, 66)), RectF(x - w * 0.545f, y + h * 0.05f, w * 0.12f, h * 0.06f));
    g.FillRectangle(&SolidBrush(C(60, 60, 66)), RectF(x + w * 0.425f, y + h * 0.05f, w * 0.12f, h * 0.06f));
    // 车身（下部宽、上部窄的梯形）
    PointF bd[4] = { PointF(x - w * 0.40f, y - h * 0.16f), PointF(x + w * 0.40f, y - h * 0.16f),
                     PointF(x + w * 0.44f, y + h * 0.36f), PointF(x - w * 0.44f, y + h * 0.36f) };
    Poly(g, bd, 4, mid);
    // 侧面明暗
    PointF lf[4] = { PointF(x - w * 0.40f, y - h * 0.16f), PointF(x - w * 0.30f, y - h * 0.16f),
                     PointF(x - w * 0.33f, y + h * 0.36f), PointF(x - w * 0.44f, y + h * 0.36f) };
    Poly(g, lf, 4, lo);
    PointF rt2[4] = { PointF(x + w * 0.30f, y - h * 0.16f), PointF(x + w * 0.40f, y - h * 0.16f),
                      PointF(x + w * 0.44f, y + h * 0.36f), PointF(x + w * 0.33f, y + h * 0.36f) };
    Poly(g, rt2, 4, lo);
    // 后风挡（梯形，上窄）
    PointF rw[4] = { PointF(x - w * 0.24f, y - h * 0.44f), PointF(x + w * 0.24f, y - h * 0.44f),
                     PointF(x + w * 0.29f, y - h * 0.10f), PointF(x - w * 0.29f, y - h * 0.10f) };
    Poly(g, rw, 4, C(52, 74, 104));
    PointF gl[4] = { PointF(x - w * 0.20f, y - h * 0.41f), PointF(x + w * 0.02f, y - h * 0.41f),
                     PointF(x + w * 0.06f, y - h * 0.14f), PointF(x - w * 0.22f, y - h * 0.14f) };
    Poly(g, gl, 4, C(150, 190, 225, 110));
    // 车顶
    PointF rf[4] = { PointF(x - w * 0.25f, y - h * 0.47f), PointF(x + w * 0.25f, y - h * 0.47f),
                     PointF(x + w * 0.25f, y - h * 0.40f), PointF(x - w * 0.25f, y - h * 0.40f) };
    Poly(g, rf, 4, hi);
    // 尾翼
    FillRect(g, RectF(x - w * 0.50f, y - h * 0.60f, w * 1.00f, (REAL)(P(8) * sc)), lo);
    g.DrawRectangle(&Pen(C(16, 16, 20), (REAL)1), RectF(x - w * 0.50f, y - h * 0.60f, w - 1, (REAL)(P(8) * sc) - 1));
    FillRect(g, RectF(x - w * 0.34f, y - h * 0.58f, (REAL)(P(6) * sc), (REAL)(h * 0.14f)), lo);
    FillRect(g, RectF(x + w * 0.30f, y - h * 0.58f, (REAL)(P(6) * sc), (REAL)(h * 0.14f)), lo);
    // 尾灯
    g.FillRectangle(&SolidBrush(C(228, 40, 36)), RectF(x - w * 0.38f, y + h * 0.10f, w * 0.20f, (REAL)(P(9) * sc)));
    g.FillRectangle(&SolidBrush(C(255, 130, 90)), RectF(x - w * 0.36f, y + h * 0.12f, w * 0.16f, (REAL)(P(4) * sc)));
    g.FillRectangle(&SolidBrush(C(228, 40, 36)), RectF(x + w * 0.18f, y + h * 0.10f, w * 0.20f, (REAL)(P(9) * sc)));
    g.FillRectangle(&SolidBrush(C(255, 130, 90)), RectF(x + w * 0.20f, y + h * 0.12f, w * 0.16f, (REAL)(P(4) * sc)));
    // 保险杠 + 牌照
    FillRect(g, RectF(x - w * 0.44f, y + h * 0.26f, w * 0.88f, (REAL)(P(7) * sc)), C(40, 42, 48));
    FillRect(g, RectF(x - w * 0.10f, y + h * 0.15f, w * 0.20f, (REAL)(P(10) * sc)), C(238, 238, 226));
    g.DrawRectangle(&Pen(C(60, 60, 60), 1), RectF(x - w * 0.10f, y + h * 0.15f, w * 0.20f - 1, (REAL)(P(10) * sc) - 1));
    if (hero) {
        g.DrawRectangle(&Pen(C(150, 220, 255, 120), 1), RectF(x - w * 0.44f, y - h * 0.16f, w * 0.88f - 1, h * 0.52f - 1));
    }
}
static void DrawRace(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    int top = c.top, W = c.right - c.left, H = c.bottom - top;
    if (W < 60 || H < 60) return;
    float botY = (float)c.bottom;
    float horizon = (float)top + H * 0.30f;
    float halfTop = W * 0.045f, halfBot = W * 0.62f;
    float baseX = (float)c.left + W / 2.0f;
    double tsec = GetTickCount() / 1000.0;

    auto Yof = [&](float u) { return horizon + (botY - horizon) * u * u; };
    auto Hof = [&](float u) { return halfTop + (halfBot - halfTop) * u * u; };
    // 弯道：远处偏移大，近处收敛
    auto Cxof = [&](float u) {
        float bend = (float)(sin(tsec * 0.35 + u * 2.6) * 0.10 + sin(tsec * 0.13 - 0.6) * 0.06);
        return baseX + bend * W * (1.0f - u) ;
    };
    // 天空
    GradV(g, RectF((REAL)c.left, (REAL)top, (REAL)W, (REAL)(horizon - top + 2)),
          { {0,C(14,36,86)},{0.5f,C(72,140,206)},{0.82f,C(160,206,238)},{1,C(226,240,250)} });
    // 太阳光晕
    {
        float sx = baseX + W * 0.22f, sy = horizon - H * 0.14f;
        for (int i = 6; i >= 1; --i) {
            g.FillEllipse(&SolidBrush(C(255, 250, 210, 12)), RectF(sx - P(30) * i, sy - P(30) * i, (REAL)P(60) * i, (REAL)P(60) * i));
        }
        g.FillEllipse(&SolidBrush(C(255, 252, 224, 210)), RectF(sx - P(18), sy - P(18), (REAL)P(36), (REAL)P(36)));
    }
    // 远山（两层）
    {
        PointF m1[6] = { PointF((REAL)c.left, horizon), PointF(baseX - W * 0.34f, horizon - H * 0.11f),
                         PointF(baseX - W * 0.12f, horizon - H * 0.05f), PointF(baseX + W * 0.10f, horizon - H * 0.13f),
                         PointF(baseX + W * 0.32f, horizon - H * 0.04f), PointF((REAL)c.right, horizon) };
        Poly(g, m1, 6, C(74, 106, 148));
        PointF m2[5] = { PointF((REAL)c.left, horizon), PointF(baseX - W * 0.16f, horizon - H * 0.06f),
                         PointF(baseX + W * 0.06f, horizon - H * 0.03f), PointF(baseX + W * 0.40f, horizon - H * 0.07f),
                         PointF((REAL)c.right, horizon) };
        Poly(g, m2, 5, C(52, 82, 118));
    }
    // 地面
    PointF gnd[4] = { PointF((REAL)c.left, horizon), PointF((REAL)c.right, horizon), PointF((REAL)c.right, botY), PointF((REAL)c.left, botY) };
    Poly(g, gnd, 4, C(62, 112, 52));
    // 路面：分 14 段拼出弯道
    const int BAND = 14;
    for (int i = 0; i < BAND; ++i) {
        float u0 = (float)i / BAND, u1 = (float)(i + 1) / BAND;
        float y0 = Yof(u0), y1 = Yof(u1);
        float h0 = Hof(u0), h1 = Hof(u1);
        float x0 = Cxof(u0), x1 = Cxof(u1);
        PointF q[4] = { PointF(x0 - h0, y0), PointF(x0 + h0, y0), PointF(x1 + h1, y1), PointF(x1 - h1, y1) };
        int shade = 56 + (i % 2) * 6;
        Poly(g, q, 4, C(shade, shade, shade + 8));
        // 路肩
        float rim = (1.5f + 5.0f * u1);
        PointF cl[4] = { PointF(x0 - h0, y0), PointF(x0 - h0 + rim * 2, y0), PointF(x1 - h1 + rim * 2.4f, y1), PointF(x1 - h1, y1) };
        PointF cr2[4] = { PointF(x0 + h0, y0), PointF(x0 + h0 - rim * 2, y0), PointF(x1 + h1 - rim * 2.4f, y1), PointF(x1 + h1, y1) };
        Poly(g, cl, 4, C(230, 228, 220));
        Poly(g, cr2, 4, C(230, 228, 220));
    }
    // 车道虚线（随弯道）
    float phase = (float)((GetTickCount() / 55) % 24) / 24.0f;
    for (int d = -1; d <= 1; d += 2) {
        for (int k = 0; k < 13; ++k) {
            float u0 = (k + phase) / 13.0f, u1 = u0 + 0.055f;
            if (u1 >= 1.0f) continue;
            float y0 = Yof(u0), y1 = Yof(u1);
            float w0 = 1.0f + 7.0f * u0 * u0, w1 = 1.0f + 7.0f * u1 * u1;
            float ox0 = Cxof(u0) + d * 0.30f * Hof(u0), ox1 = Cxof(u1) + d * 0.30f * Hof(u1);
            PointF seg[4] = { PointF(ox0 - w0, y0), PointF(ox0 + w0, y0), PointF(ox1 + w1, y1), PointF(ox1 - w1, y1) };
            Poly(g, seg, 4, C(240, 234, 186));
        }
    }
    // 对手车（按距离差摆位）
    const Color carCols[3] = { C(198, 64, 52), C(232, 184, 58), C(126, 96, 196) };
    for (int i = 0; i < 3 && i < (int)w.pmap.size(); ++i) {
        float gap = (float)(w.pmap[i] - w.rcDist);      // >0 在我前面
        float u = 0.80f - gap / 340.0f;
        if (u < 0.10f) u = 0.10f;
        if (u > 0.97f) u = 0.97f;
        float sc = 0.20f + 0.95f * u * u;
        float x = Cxof(u) + (i - 1) * 0.60f * Hof(u);
        RaceCar(g, x, Yof(u) - P(92) * sc * 0.55f, sc, carCols[i], false);
    }
    // 路面障碍（10 行走廊）
    for (int i = 0; i < 10 && (3 + i) < (int)w.pmap.size(); ++i) {
        int lane = w.pmap[3 + i];
        if (lane < 0) continue;
        float u = (i + 1) / 15.0f;
        float sc = 0.20f + 0.85f * u * u;
        float x = Cxof(u) + (lane - 1) * 0.62f * Hof(u);
        float y = Yof(u) - P(78) * sc * 0.55f;
        RaceCar(g, x, y, sc, C(150, 150, 156), false);
    }
    // 自己的车（漂移时留胎痕）
    float px = Cxof(1.0f) + w.rcLat * halfBot * 0.72f;
    if (w.rcDrift > 0) {
        for (int i = 0; i < 6; ++i) {
            float a = 0.10f * (6 - i);
            g.FillEllipse(&SolidBrush(C(24, 24, 26, (int)(120 * a + 40))),
                          RectF(px - P(46) + i * P(2), botY - P(34) + i * P(4), (REAL)P(92), (REAL)P(10)));
        }
    }
    RaceCar(g, px, botY - P(104), 1.28f, C(48, 122, 232), true);
    // 氮气火焰
    if (w.rcBoost > 0) {
        for (int i = 0; i < 3; ++i) {
            int hh = P(22) + i * P(9) + (int)(rand() % P(10));
            PointF fl[3] = { PointF(px - P(16), botY - P(44)), PointF(px + P(16), botY - P(44)), PointF(px, botY - P(44) + hh) };
            Poly(g, fl, 3, i == 0 ? C(120, 200, 255, 220) : (i == 1 ? C(255, 220, 120, 180) : C(255, 140, 60, 120)));
        }
    }
    // 速度感：两侧飞线
    {
        int spd = (int)(w.rcSpd);
        int n = 4 + spd / 30;
        for (int i = 0; i < n; ++i) {
            int yy = c.bottom - P(120) - (int)((i * 137 + GetTickCount() / 3) % P(320));
            g.DrawLine(&Pen(C(255, 255, 255, 40 + spd / 3), P(2.0f)),
                       PointF((REAL)(c.left + P(8) + (i % 3) * P(14)), (REAL)yy),
                       PointF((REAL)(c.left + P(8) + (i % 3) * P(14)), (REAL)(yy - P(20) - spd / 4)));
            g.DrawLine(&Pen(C(255, 255, 255, 40 + spd / 3), P(2.0f)),
                       PointF((REAL)(c.right - P(20) - (i % 3) * P(14)), (REAL)yy),
                       PointF((REAL)(c.right - P(20) - (i % 3) * P(14)), (REAL)(yy - P(20) - spd / 4)));
        }
    }

    // ---- HUD ----
    // 左上：圈数 / 名次 / 用时
    {
        RectF scp((REAL)(c.left + P(10)), (REAL)(top + P(8)), (REAL)P(178), (REAL)P(66));
        FillRect(g, scp, C(0, 0, 0, 120));
        g.DrawRectangle(&Pen(C(255, 214, 120, 140), 1), RectF(scp.X, scp.Y, scp.Width - 1, scp.Height - 1));
        Txt(g, L"第 " + std::to_wstring(w.rcLap) + L" / 2 圈", fUIB, C(255, 214, 120),
            RectF(scp.X + P(8), scp.Y + P(4), (REAL)P(120), (REAL)P(22)), 0, 0);
        Txt(g, L"名次 " + std::to_wstring(w.rcRank), fUIB, w.rcRank == 1 ? C(255, 230, 120) : C(220, 230, 240),
            RectF(scp.X + scp.Width - P(70), scp.Y + P(4), (REAL)P(62), (REAL)P(22)), 2, 0);
        int ms = (int)w.rcTime;
        wchar_t tb[24];
        swprintf_s(tb, L"%d:%02d.%02d", ms / 60000, (ms / 1000) % 60, (ms / 10) % 100);
        TxtShadow(g, tb, fBig, C(255, 250, 220), RectF(scp.X + P(8), scp.Y + P(26), (REAL)P(160), (REAL)P(30)), 0, 0);
    }
    // 右上小地图
    {
        RectF mm((REAL)(c.right - P(126)), (REAL)(top + P(8)), (REAL)P(116), (REAL)P(86));
        FillRect(g, mm, C(10, 24, 18, 200));
        g.DrawRectangle(&Pen(C(150, 220, 150, 180), 1), RectF(mm.X, mm.Y, mm.Width - 1, mm.Height - 1));
        Txt(g, L"上海 · 外滩", fSmall, C(180, 240, 190), RectF(mm.X, mm.Y + P(2), mm.Width, (REAL)P(14)), 1, 0);
        float prog = (float)(fmod((double)w.rcDist / 3000.0, 1.0));
        float cxm = mm.X + mm.Width / 2, cym = mm.Y + mm.Height / 2 + P(4);
        g.DrawEllipse(&Pen(C(90, 150, 100, 170), P(3.0f)), RectF(cxm - P(38), cym - P(24), (REAL)P(76), (REAL)P(48)));
        for (int i = 0; i < 3; ++i) {
            double a = prog * 6.28318 + i * 0.35;
            g.FillEllipse(&SolidBrush(C(255, 120, 90)), RectF(cxm + (REAL)(cos(a) * P(38)) - P(3), cym + (REAL)(sin(a) * P(24)) - P(3), (REAL)P(6), (REAL)P(6)));
        }
        double pa = prog * 6.28318;
        g.FillEllipse(&SolidBrush(C(120, 220, 255)),
                      RectF(cxm + (REAL)(cos(pa) * P(38)) - P(4), cym + (REAL)(sin(pa) * P(24)) - P(4), (REAL)P(9), (REAL)P(9)));
    }
    // 速度表
    {
        float rx = (float)(c.right - P(60)), ry = (float)(c.bottom - P(60)), r = (float)P(44);
        g.FillEllipse(&SolidBrush(C(0, 0, 0, 130)), RectF(rx - r, ry - r, r * 2, r * 2));
        g.DrawEllipse(&Pen(C(140, 200, 255, 190), P(2.0f)), RectF(rx - r, ry - r, r * 2, r * 2));
        for (int i = 0; i <= 12; ++i) {
            double a = 3.14159 * (1.10 + i * 0.071);
            float x1 = rx + (float)(cos(a) * (r - P(5))), y1 = ry + (float)(sin(a) * (r - P(5)));
            float x2 = rx + (float)(cos(a) * (r - P(13))), y2 = ry + (float)(sin(a) * (r - P(13)));
            g.DrawLine(&Pen(i > 8 ? C(255, 110, 80) : C(200, 224, 246), P(1.5f)), PointF(x1, y1), PointF(x2, y2));
        }
        double na = 3.14159 * (1.10 + 0.852 * (w.rcSpd / 300.0));
        g.DrawLine(&Pen(C(255, 80, 50), P(2.6f)), PointF(rx, ry),
                   PointF(rx + (float)(cos(na) * (r - P(12))), ry + (float)(sin(na) * (r - P(12)))));
        g.FillEllipse(&SolidBrush(C(240, 240, 240)), RectF(rx - P(3), ry - P(3), (REAL)P(6), (REAL)P(6)));
        Txt(g, std::to_wstring((int)(w.rcSpd)), fUIB, C(255, 255, 255), RectF(rx - r, ry - P(18), r * 2, (REAL)P(20)), 1, 0);
        Txt(g, L"km/h", fSmall, C(180, 210, 235), RectF(rx - r, ry + P(2), r * 2, (REAL)P(14)), 1, 0);
    }
    // 左下：氮气条
    {
        RectF nb((REAL)(c.left + P(12)), (REAL)(c.bottom - P(52)), (REAL)P(150), (REAL)P(16));
        FillRect(g, nb, C(12, 20, 34, 210));
        g.DrawRectangle(&Pen(C(150, 200, 255, 160), 1), RectF(nb.X, nb.Y, nb.Width - 1, nb.Height - 1));
        float fill = (float)((w.rcNitro > 100) ? 100 : w.rcNitro) / 100.0f;
        if (fill > 0.005f)
            GradV(g, RectF(nb.X + P(2), nb.Y + P(2), (nb.Width - P(4)) * fill, nb.Height - P(4)),
                  { {0,C(120, 230, 255)},{1,C(40, 130, 235)} });
        Txt(g, L"氮气  Ctrl 使用", fSmall, C(190, 225, 255), RectF(nb.X, nb.Y - P(16), (REAL)P(180), (REAL)P(14)), 0, 0);
    }
    Txt(g, L"↑ 加速   ← → 转向   Shift 漂移集气   Ctrl 放氮气   R 重开", fSmall, C(235, 245, 255),
        RectF((REAL)(c.left + P(12)), (REAL)(c.bottom - P(28)), (REAL)P(560), (REAL)P(16)), 0, 0);

    // 倒计时
    if (w.rcCd > 0 && w.rcFinish == 0) {
        int n = (w.rcCd + 999) / 1000;
        if (n > 3) n = 3;
        const wchar_t* num = n == 3 ? L"3" : (n == 2 ? L"2" : L"1");
        TxtShadow(g, num, fBig, C(255, 240, 140), RectF((REAL)c.left, (REAL)(top + H / 2 - P(70)), (REAL)W, (REAL)P(120)), 1, 0);
        Txt(g, L"准备…", fUIB, C(255, 255, 255), RectF((REAL)c.left, (REAL)(top + H / 2 + P(40)), (REAL)W, (REAL)P(24)), 1, 0);
    }
    // 结算
    if (w.rcFinish) {
        FillRect(g, RectF((REAL)c.left, (REAL)top, (REAL)W, (REAL)H), C(0, 0, 0, 170));
        RectF pan((REAL)(c.left + W / 2 - P(190)), (REAL)(top + H / 2 - P(110)), (REAL)P(380), (REAL)P(210));
        GradV(g, pan, { {0,C(246, 250, 255)},{1,C(210, 224, 244)} });
        g.DrawRectangle(&Pen(C(90, 120, 160), 1), RectF(pan.X, pan.Y, pan.Width - 1, pan.Height - 1));
        FillRect(g, RectF(pan.X, pan.Y, pan.Width, P(34)), C(40, 92, 168));
        Txt(g, L"比赛结束", fUIB, C(255, 255, 255), RectF(pan.X, pan.Y, pan.Width, (REAL)P(34)), 1, 1);
        TxtShadow(g, L"第 " + std::to_wstring(w.rcRank) + L" 名", fBig,
                  w.rcRank == 1 ? C(214, 150, 30) : C(70, 96, 130),
                  RectF(pan.X, pan.Y + P(44), pan.Width, (REAL)P(52)), 1, 0);
        int ms = (int)w.rcTime;
        wchar_t tb[32];
        swprintf_s(tb, L"总用时  %d:%02d.%02d", ms / 60000, (ms / 1000) % 60, (ms / 10) % 100);
        Txt(g, tb, fUIB, C(40, 56, 80), RectF(pan.X, pan.Y + P(104), pan.Width, (REAL)P(24)), 1, 0);
        Txt(g, L"漂移集气 " + std::to_wstring((int)(w.rcNitro)) + L"%", fSmall, C(70, 92, 120),
            RectF(pan.X, pan.Y + P(132), pan.Width, (REAL)P(20)), 1, 0);
        RectF btn(pan.X + pan.Width / 2 - P(70), pan.Y + pan.Height - P(46), (REAL)P(140), (REAL)P(30));
        GradV(g, btn, { {0,C(250, 252, 255)},{1,C(214, 224, 238)} });
        g.DrawRectangle(&Pen(C(90, 120, 160), 1), RectF(btn.X, btn.Y, btn.Width - 1, btn.Height - 1));
        Txt(g, L"再来一局 (R)", fUIB, C(30, 50, 80), btn, 1, 1);
    }
}
// ---------- 泡泡堂 ----------
static void DrawBomb(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    int top = c.top + P(26);
    int W = c.right - c.left, H = c.bottom - top;
    // 顶栏
    GradV(g, RectF((REAL)c.left, (REAL)top, (REAL)W, (REAL)P(24)), { {0,C(120,190,90)},{1,C(58,132,62)} });
    Txt(g, L"泡泡堂 · 小区 1", fUIB, C(255, 255, 255), RectF((REAL)(c.left + P(10)), (REAL)top, (REAL)P(220), (REAL)P(24)), 0, 1);
    Txt(g, L"分数 " + std::to_wstring(w.ps0) + L"    第 " + std::to_wstring(w.ps1) + L" 关    方向键移动 · 空格放泡泡",
        fSmall, C(240, 255, 230), RectF((REAL)(c.left + P(150)), (REAL)top, (REAL)(W - P(160)), (REAL)P(24)), 2, 1);
    int boardTop = top + P(28);
    int cell = (std::min)((int)((W - P(16)) / 9), (int)((c.bottom - boardTop - P(10)) / 9));
    int x0 = c.left + (W - cell * 9) / 2, y0 = boardTop;
    // 底板/边框
    GradV(g, RectF((REAL)(x0 - P(6)), (REAL)(y0 - P(6)), (REAL)(cell * 9 + P(12)), (REAL)(cell * 9 + P(12))),
          { {0,C(96,150,84)},{1,C(52,96,56)} });
    for (int i = 0; i < 81; ++i) {
        int gx = i % 9, gy = i / 9;
        RectF r((REAL)(x0 + gx * cell), (REAL)(y0 + gy * cell), (REAL)cell, (REAL)cell);
        // 草地格子（两种绿交替 + 草叶）
        bool alt = ((gx + gy) % 2) == 0;
        FillRect(g, r, alt ? C(126, 196, 96) : C(112, 182, 86));
        g.DrawRectangle(&Pen(C(92, 158, 74), 1), RectF(r.X, r.Y, r.Width - 1, r.Height - 1));
        if (w.pmap[i] == 2) {
            // 石墙
            GradV(g, r, { {0,C(148,154,162)},{1,C(96,102,112)} });
            g.DrawRectangle(&Pen(C(70, 74, 82), 1), RectF(r.X, r.Y, r.Width - 1, r.Height - 1));
            g.DrawLine(&Pen(C(186, 192, 200), 1), PointF(r.X + 2, r.Y + 2), PointF(r.X + r.Width - 3, r.Y + 2));
            g.DrawLine(&Pen(C(70, 74, 82), 1), PointF(r.X + 2, r.Y + r.Height * 0.5f), PointF(r.X + r.Width - 3, r.Y + r.Height * 0.5f));
        } else if (w.pmap[i] == 1) {
            // 木箱
            GradV(g, RectF(r.X + P(2), r.Y + P(2), r.Width - P(4), r.Height - P(4)), { {0,C(240,196,110)},{1,C(190,130,54)} });
            g.DrawRectangle(&Pen(C(120, 76, 24), 1), RectF(r.X + P(2), r.Y + P(2), r.Width - P(4), r.Height - P(4)));
            g.DrawLine(&Pen(C(120, 76, 24), 1), PointF(r.X + P(4), r.Y + P(4)), PointF(r.X + r.Width - P(4), r.Y + r.Height - P(4)));
            g.DrawLine(&Pen(C(120, 76, 24), 1), PointF(r.X + r.Width - P(4), r.Y + P(4)), PointF(r.X + P(4), r.Y + r.Height - P(4)));
        }
    }
    // 炸弹
    if (w.ps2 > 0) {
        int bx = x0 + w.psx * cell + cell / 2, by = y0 + w.psy * cell + cell / 2;
        bool blink = ((GetTickCount() / 120) % 2) != 0;
        SolidBrush bb(C(30, 30, 36));
        g.FillEllipse(&bb, RectF((REAL)(bx - cell / 3), (REAL)(by - cell / 3 + P(4)), (REAL)(cell * 2 / 3), (REAL)(cell * 2 / 3)));
        g.FillEllipse(&SolidBrush(C(255, 255, 255, 110)), RectF((REAL)(bx - cell / 6), (REAL)(by - cell / 5 + P(4)), (REAL)(cell / 6), (REAL)(cell / 7)));
        g.DrawLine(&Pen(C(180, 160, 120), P(2.0f)), PointF((REAL)bx, (REAL)(by - cell / 3 + P(4))), PointF((REAL)bx + P(6), (REAL)(by - cell / 2)));
        if (blink) g.FillEllipse(&SolidBrush(C(255, 210, 90)), RectF((REAL)(bx + P(4)), (REAL)(by - cell / 2), (REAL)P(6), (REAL)P(6)));
    }
    // 玩家（泡泡堂小水手）
    {
        int px = x0 + w.psx * cell + cell / 2, py = y0 + w.psy * cell + cell / 2;
        g.FillEllipse(&SolidBrush(C(0, 0, 0, 70)), RectF((REAL)(px - cell / 3), (REAL)(py + cell / 4), (REAL)(cell * 2 / 3), (REAL)(cell / 5)));
        RectF body((REAL)(px - cell / 3), (REAL)(py - cell / 6), (REAL)(cell * 2 / 3), (REAL)(cell / 2));
        FillRect(g, RectF(body.X, body.Y + body.Height * 0.50f, body.Width, body.Height * 0.62f), C(56, 108, 218));
        g.FillRectangle(&SolidBrush(C(240, 244, 252)), RectF(body.X + P(2), body.Y + body.Height * 0.52f, body.Width - P(4), P(3)));
        RectF head((REAL)(px - cell / 3), (REAL)(py - cell / 2.2f), (REAL)(cell * 2 / 3), (REAL)(cell * 0.62f));
        g.FillEllipse(&SolidBrush(C(255, 226, 200)), head);
        g.DrawEllipse(&Pen(C(150, 110, 86), 1), head);
        // 帽子
        g.FillRectangle(&SolidBrush(C(248, 248, 255)), RectF(head.X, head.Y - P(1), head.Width, head.Height * 0.30f));
        g.FillEllipse(&SolidBrush(C(30, 30, 36)), RectF(head.X + head.Width * 0.26f, head.Y + head.Height * 0.44f, (REAL)P(5), (REAL)P(6)));
        g.FillEllipse(&SolidBrush(C(30, 30, 36)), RectF(head.X + head.Width * 0.62f, head.Y + head.Height * 0.44f, (REAL)P(5), (REAL)P(6)));
        g.FillEllipse(&SolidBrush(C(240, 150, 140)), RectF(head.X + head.Width * 0.42f, head.Y + head.Height * 0.58f, (REAL)P(7), (REAL)P(4)));
    }
    if (w.pmsg == L"走不过去。") Txt(g, w.pmsg, fSmall, C(255, 255, 255), RectF((REAL)(c.left + P(10)), (REAL)(c.bottom - P(18)), (REAL)P(200), (REAL)P(16)), 0, 0);
}

// ---------- CS 1.6 ----------
static void ShootEnemyBox(const XpWindow& w, float& ex, float& feetY, float& sc, float& bw, float& bh) {
    RECT c = ContentRect(w);
    int W = c.right - c.left;
    int hudH = P(56);
    float top = (float)c.top, bot = (float)(c.bottom - hudH);
    float span = bot - top;
    ex = (float)(c.left + (std::max)((int)P(230), (std::min)(w.psx, (int)(W - P(240)))));
    float depth = (w.psy > 0) ? (float)(std::min)(w.psy, (int)(span * 0.5f)) : 0.0f;
    float k = depth / (span * 0.5f);
    sc = 0.80f + 0.62f * k;
    bw = P(48) * sc;
    bh = P(120) * sc;
    feetY = top + span * (0.76f + 0.18f * k);
}

static void DrawShoot(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    int top = c.top, W = c.right - c.left, H = c.bottom - top;
    int hudH = P(56);
    float bot = (float)(c.bottom - hudH);
    float horizon = (float)top + (bot - top) * 0.56f;

    // ---- 天空 ----
    GradV(g, RectF((REAL)c.left, (REAL)top, (REAL)W, (REAL)(horizon - top)), { {0,C(150,180,206)},{1,C(228,222,198)} });
    // 远处建筑剪影
    {
        int n = 7;
        for (int i = 0; i < n; ++i) {
            float bx = c.left + W * (i * 0.155f) - P(20);
            float bw = W * (0.10f + (i % 3) * 0.035f);
            float bh = P(26) + (i % 4) * P(12);
            FillRect(g, RectF((REAL)bx, (REAL)(horizon - bh), (REAL)bw, (REAL)bh), C(198, 184, 156));
            FillRect(g, RectF((REAL)bx, (REAL)(horizon - bh), (REAL)bw, (REAL)P(4)), C(176, 160, 132));
        }
    }
    // ---- 地面 ----
    GradV(g, RectF((REAL)c.left, (REAL)horizon, (REAL)W, (REAL)(bot - horizon)), { {0,C(214,196,158)},{0.5f,C(202,182,144)},{1,C(178,158,120)} });
    // 地面透视纹（砖缝）
    {
        float vx = (float)c.left + W * 0.5f;
        for (int i = 0; i < 14; ++i) {
            float xb = (float)c.left + W * (i / 13.0f);
            g.DrawLine(&Pen(C(168, 148, 110, 70), 1), PointF(vx, horizon), PointF(xb, bot));
        }
        for (int i = 1; i < 7; ++i) {
            float u = (float)i / 7.0f;
            float y = horizon + (bot - horizon) * u * u;
            g.DrawLine(&Pen(C(168, 148, 110, 55), 1), PointF((REAL)c.left, y), PointF((REAL)c.right, y));
        }
    }
    // ---- 左墙（斜向消失） ----
    {
        PointF lp[4] = { PointF((REAL)c.left, (REAL)(horizon - P(150))), PointF((REAL)(c.left + W * 0.30f), (REAL)(horizon - P(30))),
                         PointF((REAL)(c.left + W * 0.30f), bot), PointF((REAL)c.left, bot) };
        Poly(g, lp, 4, C(206, 186, 146));
        PointF tp[4] = { PointF((REAL)c.left, (REAL)(horizon - P(150))), PointF((REAL)(c.left + W * 0.30f), (REAL)(horizon - P(30))),
                         PointF((REAL)(c.left + W * 0.30f), (REAL)(horizon - P(22))), PointF((REAL)c.left, (REAL)(horizon - P(140))) };
        Poly(g, tp, 4, C(226, 208, 170));
        for (int i = 1; i < 5; ++i) {
            float t = i / 5.0f;
            g.DrawLine(&Pen(C(184, 164, 126, 150), 1),
                       PointF((REAL)c.left, (REAL)((horizon - P(150)) * (1 - t) + bot * t)),
                       PointF((REAL)(c.left + W * 0.30f), (REAL)((horizon - P(30)) * (1 - t) + bot * t)));
        }
    }
    // ---- 右墙 ----
    {
        PointF rp[4] = { PointF((REAL)c.right, (REAL)(horizon - P(170))), PointF((REAL)(c.right - W * 0.26f), (REAL)(horizon - P(26))),
                         PointF((REAL)(c.right - W * 0.26f), bot), PointF((REAL)c.right, bot) };
        Poly(g, rp, 4, C(196, 176, 136));
        PointF tp[4] = { PointF((REAL)c.right, (REAL)(horizon - P(170))), PointF((REAL)(c.right - W * 0.26f), (REAL)(horizon - P(26))),
                         PointF((REAL)(c.right - W * 0.26f), (REAL)(horizon - P(18))), PointF((REAL)c.right, (REAL)(horizon - P(160))) };
        Poly(g, tp, 4, C(220, 202, 164));
    }
    // ---- 墙面砖缝（增加质感） ----
    {
        auto tex = [&](PointF p0, PointF p1, PointF p2, PointF p3, int rows, int cols) {
            auto lerp = [](PointF a, PointF b, float t) { return PointF(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t); };
            for (int r = 1; r < rows; ++r) {
                float t = (float)r / rows;
                PointF a = lerp(p0, p3, t), b = lerp(p1, p2, t);
                g.DrawLine(&Pen(C(176, 156, 118, 110), 1), a, b);
            }
            for (int cIdx = 1; cIdx < cols; ++cIdx) {
                float t = (float)cIdx / cols;
                PointF a = lerp(p0, p1, t), b = lerp(p3, p2, t);
                g.DrawLine(&Pen(C(176, 156, 118, 90), 1), a, b);
            }
        };
        PointF lw[4] = { PointF((REAL)c.left, (REAL)(horizon - P(150))), PointF((REAL)(c.left + W * 0.30f), (REAL)(horizon - P(30))),
                         PointF((REAL)(c.left + W * 0.30f), bot), PointF((REAL)c.left, bot) };
        tex(lw[0], lw[1], lw[2], lw[3], 7, 5);
        PointF rw2[4] = { PointF((REAL)c.right, (REAL)(horizon - P(170))), PointF((REAL)(c.right - W * 0.26f), (REAL)(horizon - P(26))),
                          PointF((REAL)(c.right - W * 0.26f), bot), PointF((REAL)c.right, bot) };
        tex(rw2[0], rw2[1], rw2[2], rw2[3], 7, 4);
        // 墙根阴影
        PointF s1[4] = { PointF((REAL)c.left, (REAL)(bot - P(26))), PointF((REAL)(c.left + W * 0.30f), (REAL)(bot - P(8))),
                         PointF((REAL)(c.left + W * 0.30f), bot), PointF((REAL)c.left, bot) };
        Poly(g, s1, 4, C(150, 128, 92, 70));
        PointF s2[4] = { PointF((REAL)c.right, (REAL)(bot - P(26))), PointF((REAL)(c.right - W * 0.26f), (REAL)(bot - P(8))),
                         PointF((REAL)(c.right - W * 0.26f), bot), PointF((REAL)c.right, bot) };
        Poly(g, s2, 4, C(150, 128, 92, 70));
    }
    // ---- 正前方门洞 ----
    {
        float dx = (float)(c.left + W * 0.30f), dw = W * 0.16f;
        RectF door(dx, horizon - P(96), dw, (REAL)P(96));
        FillRect(g, door, C(56, 48, 40));
        g.DrawRectangle(&Pen(C(150, 132, 100), 2), RectF(door.X, door.Y, door.Width - 1, door.Height - 1));
        FillRect(g, RectF(door.X + P(4), door.Y + P(4), door.Width - P(8), (REAL)P(8)), C(40, 34, 28));
    }
    // ---- 木箱 ----
    auto crate = [&](int x, int y, int s) {
        g.FillEllipse(&SolidBrush(C(0, 0, 0, 60)), RectF((REAL)x, (REAL)(y + s - P(5)), (REAL)s, (REAL)P(9)));
        RectF r((REAL)x, (REAL)y, (REAL)s, (REAL)s);
        GradV(g, r, { {0,C(202,158,92)},{1,C(146,104,54)} });
        g.DrawRectangle(&Pen(C(96, 64, 26), 2), RectF(r.X, r.Y, r.Width - 1, r.Height - 1));
        g.DrawLine(&Pen(C(96, 64, 26), 2), PointF(r.X + P(4), r.Y + P(4)), PointF(r.X + r.Width - P(4), r.Y + r.Height - P(4)));
        g.DrawLine(&Pen(C(96, 64, 26), 2), PointF(r.X + r.Width - P(4), r.Y + P(4)), PointF(r.X + P(4), r.Y + r.Height - P(4)));
    };
    crate(c.right - P(230), c.bottom - hudH - P(140), P(96));
    crate(c.right - P(320), c.bottom - hudH - P(96), P(66));
    crate(c.left + P(60), c.bottom - hudH - P(120), P(80));
    // ---- 油桶 ----
    for (int i = 0; i < 2; ++i) {
        int bx = c.right - P(120) - i * P(46), by = c.bottom - hudH - P(96);
        RectF br((REAL)bx, (REAL)by, (REAL)P(38), (REAL)P(70));
        GradH(g, br, { {0,C(70,80,88)},{0.4f,C(120,132,140)},{1,C(60,68,76)} });
        FillRect(g, RectF(br.X, br.Y + P(10), br.Width, (REAL)P(6)), C(48, 56, 62));
        FillRect(g, RectF(br.X, br.Y + br.Height - P(18), br.Width, (REAL)P(6)), C(48, 56, 62));
        g.FillEllipse(&SolidBrush(C(96, 106, 114)), RectF(br.X, br.Y - P(5), br.Width, (REAL)P(12)));
    }

    // ---- 敌人（T） ----
    if (w.csState == 1 && w.csEnemyHp > 0) {
        float ex = 0, feetY = 0, sc = 1, bw = 0, bh = 0;
        ShootEnemyBox(w, ex, feetY, sc, bw, bh);
        // 影子
        g.FillEllipse(&SolidBrush(C(0, 0, 0, 90)), RectF(ex - bw * 0.7f, feetY - P(8) * sc, bw * 1.4f, P(16) * sc));
        // 腿
        FillRect(g, RectF(ex - bw * 0.42f, feetY - bh * 0.42f, bw * 0.34f, bh * 0.42f), C(58, 62, 48));
        FillRect(g, RectF(ex + bw * 0.08f, feetY - bh * 0.42f, bw * 0.34f, bh * 0.42f), C(58, 62, 48));
        // 靴子
        FillRect(g, RectF(ex - bw * 0.46f, feetY - bh * 0.06f, bw * 0.42f, bh * 0.06f), C(34, 34, 32));
        FillRect(g, RectF(ex + bw * 0.04f, feetY - bh * 0.06f, bw * 0.42f, bh * 0.06f), C(34, 34, 32));
        // 躯干（战术背心）
        RectF torso(ex - bw * 0.5f, feetY - bh * 0.80f, bw, bh * 0.42f);
        GradV(g, torso, { {0,C(74,78,52)},{1,C(46,48,34)} });
        g.DrawRectangle(&Pen(C(26, 28, 20), 1), RectF(torso.X, torso.Y, torso.Width - 1, torso.Height - 1));
        for (int i = 0; i < 3; ++i)
            FillRect(g, RectF(torso.X + torso.Width * 0.18f, torso.Y + torso.Height * (0.18f + i * 0.24f),
                              torso.Width * 0.64f, torso.Height * 0.13f), C(34, 36, 26));
        // 手臂 + 枪
        FillRect(g, RectF(ex - bw * 0.66f, feetY - bh * 0.74f, bw * 0.20f, bh * 0.30f), C(64, 68, 46));
        FillRect(g, RectF(ex + bw * 0.44f, feetY - bh * 0.76f, bw * 0.22f, bh * 0.28f), C(64, 68, 46));
        g.FillRectangle(&SolidBrush(C(34, 34, 36)), RectF(ex - bw * 0.30f, feetY - bh * 0.66f, bw * 0.66f, bh * 0.055f));
        g.FillRectangle(&SolidBrush(C(24, 24, 26)), RectF(ex - bw * 0.36f, feetY - bh * 0.70f, bw * 0.16f, bh * 0.10f));
        // 头（头套 + 护目镜）
        g.FillEllipse(&SolidBrush(C(42, 42, 40)), RectF(ex - bw * 0.30f, feetY - bh * 0.99f, bw * 0.60f, bh * 0.22f));
        g.FillRectangle(&SolidBrush(C(18, 20, 22)), RectF(ex - bw * 0.26f, feetY - bh * 0.92f, bw * 0.52f, bh * 0.055f));
        g.FillEllipse(&SolidBrush(C(120, 150, 160, 200)), RectF(ex - bw * 0.22f, feetY - bh * 0.915f, bw * 0.16f, bh * 0.035f));
        g.FillEllipse(&SolidBrush(C(120, 150, 160, 200)), RectF(ex + bw * 0.06f, feetY - bh * 0.915f, bw * 0.16f, bh * 0.035f));
        // 血条
        float hpw = bw * 1.1f;
        FillRect(g, RectF(ex - hpw / 2, feetY - bh * 1.06f, hpw, (REAL)P(6)), C(50, 20, 18, 210));
        FillRect(g, RectF(ex - hpw / 2, feetY - bh * 1.06f, hpw * (w.csEnemyHp / 100.0f), (REAL)P(6)), C(214, 64, 52));
        Txt(g, L"T", fSmall, C(255, 150, 110), RectF(ex - P(6), feetY - bh * 1.06f - P(16), (REAL)P(16), (REAL)P(14)), 1, 0);
    }

    // ---- 枪械视图模型（右下） ----
    {
        float ax = (float)(c.right - P(46)), ay = (float)(c.bottom - P(8));
        float ux = -0.815f, uy = -0.580f;
        float vx = 0.580f, vy = -0.815f;
        auto L = [&](float d) { return PointF(ax + ux * d, ay + uy * d); };
        auto Q = [&](float d, float w, float d2, float w2, const Color& col) {
            PointF p0 = L(d), p1 = L(d2);
            PointF q[4] = { PointF(p0.X + vx * w, p0.Y + vy * w), PointF(p0.X - vx * w, p0.Y - vy * w),
                            PointF(p1.X - vx * w2, p1.Y - vy * w2), PointF(p1.X + vx * w2, p1.Y + vy * w2) };
            Poly(g, q, 4, col);
        };
        Color dark = C(32, 34, 38), mid = C(56, 58, 64), lite = C(112, 114, 120);
        // 整体投影
        Q(P(6), P(15), P(260), P(6), C(0, 0, 0, 42));
        // 枪托
        Q(P(0), P(28), P(52), P(24), dark);
        // 机匣
        Q(P(46), P(25), P(178), P(23), mid);
        Q(P(46), P(7), P(178), P(6), C(84, 86, 92));
        // 弹匣
        {
            PointF s = L(P(96));
            PointF m[4] = { PointF(s.X + vx * P(20), s.Y + vy * P(20)), PointF(s.X - vx * P(20), s.Y - vy * P(20)),
                            PointF(s.X - vx * P(18) + vx * P(58) - ux * P(10), s.Y - vy * P(18) + vy * P(58) - uy * P(10)),
                            PointF(s.X + vx * P(20) + vx * P(54) - ux * P(8), s.Y + vy * P(20) + vy * P(54) - uy * P(8)) };
            Poly(g, m, 4, C(44, 46, 50));
        }
        // 护木
        Q(P(176), P(19), P(268), P(15), C(48, 50, 54));
        Q(P(176), P(6), P(268), P(5), C(74, 76, 82));
        // 提把
        Q(P(60), P(6), P(206), P(6), lite);
        Q(P(96), P(11), P(112), P(11), mid);
        // 枪管
        Q(P(266), P(9), P(322), P(7), C(28, 30, 34));
        Q(P(304), P(13), P(316), P(12), dark);
        // 右前臂（袖子）与手套
        {
            PointF g0 = L(P(60));
            PointF slv[4] = { PointF(g0.X + vx * P(24), g0.Y + vy * P(24)), PointF(g0.X - vx * P(24), g0.Y - vy * P(24)),
                              PointF(g0.X - vx * P(30) - ux * P(150), g0.Y - vy * P(30) - uy * P(150)),
                              PointF(g0.X + vx * P(34) - ux * P(150), g0.Y + vy * P(34) - uy * P(150)) };
            Poly(g, slv, 4, C(44, 50, 58));
            GradV(g, RectF(g0.X - P(26), g0.Y - P(26), (REAL)P(52), (REAL)P(52)), { {0,C(52,54,58)},{1,C(30,32,36)} });
            g.FillEllipse(&SolidBrush(C(46, 48, 52)), RectF(g0.X - P(25), g0.Y - P(24), (REAL)P(50), (REAL)P(46)));
            g.DrawEllipse(&Pen(C(22, 24, 26), 1), RectF(g0.X - P(25), g0.Y - P(24), (REAL)P(50), (REAL)P(46)));
        }
        // 左手（握护木）+ 袖
        {
            PointF g1 = L(P(214));
            PointF slv[4] = { PointF(g1.X + vx * P(22), g1.Y + vy * P(22)), PointF(g1.X - vx * P(22), g1.Y - vy * P(22)),
                              PointF(g1.X - vx * P(28) - ux * P(120), g1.Y - vy * P(28) - uy * P(120)),
                              PointF(g1.X + vx * P(30) - ux * P(120), g1.Y + vy * P(30) - uy * P(120)) };
            Poly(g, slv, 4, C(44, 50, 58));
            g.FillEllipse(&SolidBrush(C(46, 48, 52)), RectF(g1.X - P(23), g1.Y - P(22), (REAL)P(46), (REAL)P(42)));
            g.DrawEllipse(&Pen(C(22, 24, 26), 1), RectF(g1.X - P(23), g1.Y - P(22), (REAL)P(46), (REAL)P(42)));
        }
        // 枪口火焰
        if (w.csFlash > 0) {
            PointF mz = L(P(324));
            for (int i = 0; i < 3; ++i) {
                float r = P(16) + i * P(9);
                g.FillEllipse(&SolidBrush(C(255, 226 - i * 46, 130, 210 - i * 55)), RectF(mz.X - r, mz.Y - r, r * 2, r * 2));
            }
            PointF f1[3] = { PointF(mz.X, mz.Y), PointF(mz.X + ux * P(42) + vx * P(14), mz.Y + uy * P(42) + vy * P(14)),
                             PointF(mz.X + ux * P(64), mz.Y + uy * P(64)) };
            Poly(g, f1, 3, C(255, 236, 170, 200));
        }
    }
    // ---- 准星 ----
    {
        int mx = g_mx, my = g_my;
        int gap = P(7) + (w.csAmmo < 10 ? P(3) : 0);
        Pen cs(C(90, 255, 110), P(1.5f));
        cs.SetStartCap(LineCapFlat); cs.SetEndCap(LineCapFlat);
        g.DrawLine(&cs, PointF((REAL)(mx - P(16)), (REAL)my), PointF((REAL)(mx - gap), (REAL)my));
        g.DrawLine(&cs, PointF((REAL)(mx + gap), (REAL)my), PointF((REAL)(mx + P(16)), (REAL)my));
        g.DrawLine(&cs, PointF((REAL)mx, (REAL)(my - P(16))), PointF((REAL)mx, (REAL)(my - gap)));
        g.DrawLine(&cs, PointF((REAL)mx, (REAL)(my + gap)), PointF((REAL)mx, (REAL)(my + P(16))));
    }
    // ---- 雷达 ----
    {
        float rx = (float)(c.left + P(58)), ry = (float)(top + P(58)), r = (float)P(42);
        g.FillEllipse(&SolidBrush(C(0, 0, 0, 120)), RectF(rx - r, ry - r, r * 2, r * 2));
        g.DrawEllipse(&Pen(C(120, 210, 130, 180), P(1.5f)), RectF(rx - r, ry - r, r * 2, r * 2));
        g.DrawLine(&Pen(C(120, 210, 130, 110), 1), PointF(rx - r * 0.7f, ry), PointF(rx + r * 0.7f, ry));
        g.DrawLine(&Pen(C(120, 210, 130, 110), 1), PointF(rx, ry - r * 0.7f), PointF(rx, ry + r * 0.7f));
        g.FillEllipse(&SolidBrush(C(120, 255, 140)), RectF(rx - P(4), ry - P(4), (REAL)P(8), (REAL)P(8)));
        for (int i = 0; i < 3; ++i)
            g.FillEllipse(&SolidBrush(C(255, 80, 70)), RectF(rx + P(6) + i * P(13), ry - P(18) + i * P(10), (REAL)P(7), (REAL)P(7)));
    }
    // ---- 比分 / 时间 ----
    {
        RectF sc((REAL)(c.left + W / 2 - P(150)), (REAL)(top + P(6)), (REAL)P(300), (REAL)P(32));
        FillRect(g, sc, C(0, 0, 0, 130));
        g.DrawRectangle(&Pen(C(200, 200, 200, 90), 1), RectF(sc.X, sc.Y, sc.Width - 1, sc.Height - 1));
        Txt(g, L"CT " + std::to_wstring(w.csCT), fUIB, C(120, 190, 255), RectF(sc.X + P(10), sc.Y, (REAL)P(90), sc.Height), 0, 1);
        Txt(g, L"T " + std::to_wstring(w.csT), fUIB, C(255, 160, 110), RectF(sc.X + sc.Width - P(100), sc.Y, (REAL)P(90), sc.Height), 2, 1);
        wchar_t tm[16];
        swprintf_s(tm, L"%d:%02d", w.csTimer / 60, w.csTimer % 60);
        Txt(g, tm, fUIB, w.csTimer <= 20 ? C(255, 90, 70) : C(255, 255, 255), RectF(sc.X + P(100), sc.Y, (REAL)P(100), sc.Height), 1, 1);
    }
    // ---- 击杀提示 ----
    if (!w.csFeed.empty()) {
        FillRect(g, RectF((REAL)(c.left + W / 2 - P(210)), (REAL)(top + P(46)), (REAL)P(420), (REAL)P(22)), C(0, 0, 0, 90));
        Txt(g, w.csFeed, fUIB, C(255, 236, 150), RectF((REAL)(c.left + W / 2 - P(200)), (REAL)(top + P(46)), (REAL)P(400), (REAL)P(22)), 1, 1);
    }
    // ---- HUD ----
    {
        RectF hud((REAL)c.left, (REAL)(c.bottom - hudH), (REAL)W, (REAL)hudH);
        GradV(g, hud, { {0,C(28,30,34)},{1,C(12,14,16)} });
        g.DrawLine(&Pen(C(84, 88, 94), 1), PointF(hud.X, hud.Y), PointF(hud.X + hud.Width, hud.Y));
        // 生命
        g.FillRectangle(&SolidBrush(C(240, 240, 240)), RectF(hud.X + P(20), hud.Y + P(14), (REAL)P(16), (REAL)P(5)));
        g.FillRectangle(&SolidBrush(C(240, 240, 240)), RectF(hud.X + P(26), hud.Y + P(6), (REAL)P(4), (REAL)P(22)));
        Txt(g, std::to_wstring(w.csHp), fBig, w.csHp > 30 ? C(240, 244, 240) : C(255, 90, 80),
            RectF(hud.X + P(40), hud.Y + P(4), (REAL)P(90), (REAL)P(30)), 0, 0);
        // 护甲
        g.FillRectangle(&SolidBrush(C(120, 190, 240)), RectF(hud.X + P(20), hud.Y + P(38), (REAL)P(16), (REAL)P(5)));
        Txt(g, std::to_wstring(w.csArmor), fSmall, C(150, 196, 232), RectF(hud.X + P(40), hud.Y + P(28), (REAL)P(60), (REAL)P(20)), 0, 0);
        Txt(g, L"回合 " + std::to_wstring(w.csKills) + L"/" + std::to_wstring(w.csNeed), fSmall, C(226, 222, 196),
            RectF(hud.X + P(150), hud.Y, (REAL)P(220), hud.Height), 0, 1);
        Txt(g, L"de_dust2  ·  $" + std::to_wstring(w.csMoney), fSmall, C(196, 220, 196),
            RectF(hud.X + P(330), hud.Y, (REAL)P(240), hud.Height), 0, 1);
        Txt(g, std::to_wstring(w.csAmmo) + L" / " + std::to_wstring(w.csMag), fBig,
            w.csAmmo > 0 ? C(232, 214, 120) : C(255, 80, 60),
            RectF(hud.X + hud.Width - P(170), hud.Y + P(8), (REAL)P(110), (REAL)P(30)), 2, 0);
        Txt(g, w.csWeapon == 2 ? L"Knife" : (w.csWeapon == 0 ? L"USP" : L"M4A1"), fSmall, C(178, 178, 178),
            RectF(hud.X + hud.Width - P(70), hud.Y + P(30), (REAL)P(60), (REAL)P(16)), 2, 0);
    }

    // ---- 冻结 / 买枪 / 回合结束 ----
    if (w.csState == 0) {
        FillRect(g, RectF((REAL)c.left, (REAL)top, (REAL)W, (REAL)H), C(0, 0, 0, 90));
        RectF buy((REAL)(c.left + W / 2 - P(190)), (REAL)(top + H / 2 - P(108)), (REAL)P(380), (REAL)P(216));
        FillRect(g, buy, C(22, 24, 28, 240));
        g.DrawRectangle(&Pen(C(200, 200, 200, 130), 1), RectF(buy.X, buy.Y, buy.Width - 1, buy.Height - 1));
        FillRect(g, RectF(buy.X, buy.Y, buy.Width, (REAL)P(26)), C(40, 60, 88));
        Txt(g, L"购买菜单 · 按数字键", fUIB, C(255, 236, 160), RectF(buy.X + P(12), buy.Y, buy.Width - P(24), (REAL)P(26)), 0, 1);
        Txt(g, std::to_wstring(w.csFreeze) + L" 秒", fSmall, C(255, 210, 140),
            RectF(buy.X + buy.Width - P(70), buy.Y, (REAL)P(58), (REAL)P(26)), 2, 1);
        Txt(g, L"资金 $" + std::to_wstring(w.csMoney), fSmall, C(180, 226, 180),
            RectF(buy.X + P(12), buy.Y + P(30), buy.Width - P(24), (REAL)P(18)), 0, 0);
        const wchar_t* items[4] = { L"1   USP 手枪                $400", L"2   M4A1 步枪              $3100",
                                    L"3   防弹衣 + 头盔        $650", L"4   拆弹器（CT）          $200" };
        for (int i = 0; i < 4; ++i)
            Txt(g, items[i], fUIB, C(240, 240, 240), RectF(buy.X + P(16), buy.Y + P(56) + i * P(28), buy.Width - P(32), (REAL)P(24)), 0, 0);
        Txt(g, L"按 R 跳过购买，直接开始", fSmall, C(160, 176, 190),
            RectF(buy.X + P(12), buy.Y + buy.Height - P(26), buy.Width - P(24), (REAL)P(20)), 0, 0);
    } else if (w.csState == 2) {
        FillRect(g, RectF((REAL)c.left, (REAL)top, (REAL)W, (REAL)H), C(0, 0, 0, 170));
        bool ct = (w.pmsg == L"CT");
        TxtShadow(g, ct ? L"反恐精英获胜" : L"恐怖分子获胜", fBig, ct ? C(120, 200, 255) : C(255, 150, 100),
                  RectF((REAL)c.left, (REAL)(top + H / 2 - P(50)), (REAL)W, (REAL)P(44)), 1, 0);
        Txt(g, L"下一回合即将开始…", fUIB, C(230, 230, 230), RectF((REAL)c.left, (REAL)(top + H / 2 + P(4)), (REAL)W, (REAL)P(24)), 1, 0);
    }
}

// ---------- 炫舞 / 劲舞团 ----------
static void DrawRhythm(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    int top = c.top + P(26);
    int W = c.right - c.left, H = c.bottom - top;
    // 舞台背景
    {
        LinearGradientBrush bg(RectF((REAL)c.left, (REAL)top, (REAL)W, (REAL)H), C(36, 14, 70), C(122, 26, 118), LinearGradientModeForwardDiagonal);
        g.FillRectangle(&bg, RectF((REAL)c.left, (REAL)top, (REAL)W, (REAL)H));
    }
    // 灯光
    for (int i = 0; i < 5; ++i) {
        float sx = (float)(c.left + W * (0.1 + i * 0.2));
        PointF cone[3] = { PointF(sx, (REAL)top), PointF(sx - W * 0.12f, (REAL)c.bottom), PointF(sx + W * 0.12f, (REAL)c.bottom) };
        Poly(g, cone, 3, C(255, 255, 255, 16));
    }
    g.FillEllipse(&SolidBrush(C(255, 200, 255, 40)), RectF((REAL)(c.left + W / 2 - P(220)), (REAL)(c.bottom - P(190)), (REAL)P(440), (REAL)P(150)));
    // 四轨
    int laneW = (W - P(28)) / 4;
    int hitY = c.bottom - P(78);
    const wchar_t* keys[4] = { L"D", L"F", L"J", L"K" };
    for (int i = 0; i < 4; ++i) {
        int lx = c.left + P(14) + i * laneW;
        RectF lane((REAL)lx, (REAL)(top + P(8)), (REAL)(laneW - P(4)), (REAL)(c.bottom - top - P(16)));
        FillRect(g, lane, C(255, 255, 255, 22));
        g.DrawRectangle(&Pen(C(255, 255, 255, 60), 1), RectF(lane.X, lane.Y, lane.Width - 1, lane.Height - 1));
        Txt(g, keys[i], fUIB, C(255, 255, 255, 210), RectF((REAL)lx, (REAL)(hitY + P(8)), (REAL)(laneW - P(4)), (REAL)P(24)), 1, 0);
        if (i < (int)w.pmap.size() && w.pmap[i] >= 0) {
            RectF note((REAL)(lx + laneW / 2 - P(20)), (REAL)w.pmap[i], (REAL)P(36), (REAL)P(30));
            GradV(g, note, { {0,C(255,255,230)},{0.5f,C(255,214,80)},{1,C(230,150,30)} });
            StrokeRound(g, note, P(6), C(255, 255, 255, 220), 1.3f);
            Txt(g, keys[i], fSmall, C(120, 60, 0), note, 1, 1);
        }
    }
    // 判定线
    Pen glow(C(120, 240, 255), P(3.0f));
    g.DrawLine(&glow, PointF((REAL)(c.left + P(14)), (REAL)hitY), PointF((REAL)(c.right - P(14)), (REAL)hitY));
    // 连击
    TxtShadow(g, std::to_wstring(w.ps1), fBig, C(120, 250, 255), RectF((REAL)(c.left + P(20)), (REAL)(top + P(30)), (REAL)P(140), (REAL)P(60)), 1, 0);
    Txt(g, L"COMBO", fSmall, C(190, 240, 255), RectF((REAL)(c.left + P(20)), (REAL)(top + P(86)), (REAL)P(140), (REAL)P(18)), 1, 0);
    TxtShadow(g, L"SCORE " + std::to_wstring(w.ps0), fUIB, C(255, 255, 255),
              RectF((REAL)(c.right - P(280)), (REAL)(top + P(12)), (REAL)P(260), (REAL)P(24)), 2, 0);
    Txt(g, L"《不得不爱》 · 简单", fSmall, C(255, 220, 255),
        RectF((REAL)(c.right - P(280)), (REAL)(top + P(36)), (REAL)P(260), (REAL)P(18)), 2, 0);
    if (!w.pmsg.empty()) {
        Color jc = (w.pmsg == L"PERFECT") ? C(255, 240, 120) : (w.pmsg == L"GOOD" ? C(150, 255, 190) : C(255, 120, 120));
        TxtShadow(g, w.pmsg, fBig, jc, RectF((REAL)(c.left + W / 2 - P(180)), (REAL)(hitY - P(56)), (REAL)P(360), (REAL)P(34)), 1, 0);
    }
}

// ---------- 传奇 / 梦幻 ----------
static void DrawRPG(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    int top = c.top + P(26);
    bool chuanqi = (w.prod == 3);
    // 地面
    GradV(g, RectF((REAL)c.left, (REAL)top, (REAL)(c.right - c.left), (REAL)(c.bottom - top)),
          chuanqi ? std::vector<Stop>{ {0,C(58,48,38)},{1,C(28,24,20)} }
                  : std::vector<Stop>{ {0,C(58,86,54)},{1,C(26,44,30)} });
    // 地砖
    for (int y = top; y < c.bottom; y += P(42)) {
        for (int x = c.left; x < c.right; x += P(42)) {
            g.DrawRectangle(&Pen(C(255, 255, 255, 14), 1), RectF((REAL)x, (REAL)y, (REAL)P(42), (REAL)P(42)));
        }
    }
    // 火把
    auto torch = [&](int x, int y) {
        g.FillRectangle(&SolidBrush(C(70, 50, 30)), RectF((REAL)x, (REAL)y, (REAL)P(6), (REAL)P(26)));
        g.FillEllipse(&SolidBrush(C(255, 170, 60, 90)), RectF((REAL)(x - P(22)), (REAL)(y - P(30)), (REAL)P(50), (REAL)P(50)));
        g.FillEllipse(&SolidBrush(C(255, 220, 120)), RectF((REAL)(x - P(7)), (REAL)(y - P(16)), (REAL)P(20), (REAL)P(24)));
    };
    torch(c.left + P(30), top + P(60));
    torch(c.right - P(50), top + P(90));
    // 怪物
    {
        int mx = c.left + (c.right - c.left) / 2, my = top + (c.bottom - top) / 2;
        g.FillEllipse(&SolidBrush(C(0, 0, 0, 90)), RectF((REAL)(mx - P(60)), (REAL)(my + P(52)), (REAL)P(120), (REAL)P(26)));
        Color mb = chuanqi ? C(150, 62, 52) : C(96, 62, 150);
        g.FillEllipse(&SolidBrush(mb), RectF((REAL)(mx - P(58)), (REAL)(my - P(46)), (REAL)P(116), (REAL)P(112)));
        g.FillEllipse(&SolidBrush(C((BYTE)(mb.GetR() + 40), (BYTE)(mb.GetG() + 30), (BYTE)(mb.GetB() + 30))),
                      RectF((REAL)(mx - P(40)), (REAL)(my - P(36)), (REAL)P(80), (REAL)P(58)));
        // 眼睛
        g.FillEllipse(&SolidBrush(C(255, 240, 120)), RectF((REAL)(mx - P(30)), (REAL)(my - P(18)), (REAL)P(20), (REAL)P(14)));
        g.FillEllipse(&SolidBrush(C(255, 240, 120)), RectF((REAL)(mx + P(10)), (REAL)(my - P(18)), (REAL)P(20), (REAL)P(14)));
        g.FillEllipse(&SolidBrush(C(20, 20, 20)), RectF((REAL)(mx - P(24)), (REAL)(my - P(14)), (REAL)P(8), (REAL)P(8)));
        g.FillEllipse(&SolidBrush(C(20, 20, 20)), RectF((REAL)(mx + P(16)), (REAL)(my - P(14)), (REAL)P(8), (REAL)P(8)));
        // 角
        if (chuanqi) {
            PointF hornL[3] = { PointF((REAL)(mx - P(40)), (REAL)(my - P(40))), PointF((REAL)(mx - P(18)), (REAL)(my - P(86))), PointF((REAL)(mx - P(6)), (REAL)(my - P(40))) };
            PointF hornR[3] = { PointF((REAL)(mx + P(40)), (REAL)(my - P(40))), PointF((REAL)(mx + P(18)), (REAL)(my - P(86))), PointF((REAL)(mx + P(6)), (REAL)(my - P(40))) };
            Poly(g, hornL, 3, C(220, 210, 180));
            Poly(g, hornR, 3, C(220, 210, 180));
        }
        // 血条
        int hp = (std::max)(0, w.ps2);
        FillRect(g, RectF((REAL)(mx - P(58)), (REAL)(my - P(66)), (REAL)P(116), (REAL)P(9)), C(50, 20, 20));
        FillRect(g, RectF((REAL)(mx - P(58)), (REAL)(my - P(66)), (REAL)(P(116) * hp / 100.0f), (REAL)P(9)), C(210, 56, 44));
        Txt(g, chuanqi ? L"半兽勇士" : L"大海龟", fUIB, C(255, 236, 200), RectF((REAL)(mx - P(80)), (REAL)(my - P(88)), (REAL)P(160), (REAL)P(18)), 1, 0);
    }
    // 角色
    {
        int hx = c.left + P(90), hy = c.bottom - P(110);
        g.FillEllipse(&SolidBrush(C(0, 0, 0, 80)), RectF((REAL)(hx - P(26)), (REAL)(hy + P(30)), (REAL)P(56), (REAL)P(14)));
        g.FillRectangle(&SolidBrush(C(60, 90, 160)), RectF((REAL)(hx - P(18)), (REAL)(hy - P(6)), (REAL)P(36), (REAL)P(40)));
        g.FillEllipse(&SolidBrush(C(255, 224, 190)), RectF((REAL)(hx - P(18)), (REAL)(hy - P(34)), (REAL)P(36), (REAL)P(34)));
        g.FillEllipse(&SolidBrush(C(50, 40, 30)), RectF((REAL)(hx - P(19)), (REAL)(hy - P(38)), (REAL)P(38), (REAL)P(18)));
    }
    // 左上：等级/血蓝
    RectF info((REAL)(c.left + P(10)), (REAL)(top + P(10)), (REAL)P(210), (REAL)P(56));
    FillRect(g, info, C(0, 0, 0, 110));
    g.DrawRectangle(&Pen(C(180, 150, 90, 160), 1), RectF(info.X, info.Y, info.Width - 1, info.Height - 1));
    Txt(g, L"Lv " + std::to_wstring(w.ps0) + L"  " + (chuanqi ? L"战士" : L"剑侠客"), fUIB, C(255, 226, 150),
        RectF(info.X + P(8), info.Y + P(4), info.Width - P(16), (REAL)P(18)), 0, 0);
    FillRect(g, RectF(info.X + P(8), info.Y + P(26), info.Width - P(16), (REAL)P(9)), C(70, 20, 20));
    FillRect(g, RectF(info.X + P(8), info.Y + P(26), (info.Width - P(16)) * 0.78f, (REAL)P(9)), C(206, 52, 44));
    FillRect(g, RectF(info.X + P(8), info.Y + P(39), info.Width - P(16), (REAL)P(9)), C(20, 30, 70));
    FillRect(g, RectF(info.X + P(8), info.Y + P(39), (info.Width - P(16)) * 0.55f, (REAL)P(9)), C(60, 120, 220));
    // 聊天/系统消息
    RectF chat((REAL)(c.left + P(10)), (REAL)(c.bottom - P(84)), (REAL)P(420), (REAL)P(74));
    FillRect(g, chat, C(0, 0, 0, 120));
    g.DrawRectangle(&Pen(C(120, 110, 90), 1), RectF(chat.X, chat.Y, chat.Width - 1, chat.Height - 1));
    Txt(g, L"【系统】" + w.pmsg, fSmall, C(255, 226, 140),
        RectF(chat.X + P(6), chat.Y + P(4), chat.Width - P(12), chat.Height - P(8)), 0, 0, false, true);
    // 技能栏
    for (int i = 0; i < 6; ++i) {
        RectF sk((REAL)(c.right - P(300) + i * P(48)), (REAL)(c.bottom - P(56)), (REAL)P(42), (REAL)P(42));
        FillRect(g, sk, C(40, 36, 30));
        g.DrawRectangle(&Pen(C(160, 140, 100), 1), RectF(sk.X, sk.Y, sk.Width - 1, sk.Height - 1));
        FillRect(g, RectF(sk.X + P(4), sk.Y + P(4), sk.Width - P(8), sk.Height - P(8)),
                 i == 0 ? C(180, 60, 50) : (i == 1 ? C(60, 120, 200) : C(80, 90, 70)));
        Txt(g, std::to_wstring(i + 1), fSmall, C(255, 255, 255), RectF(sk.X + P(2), sk.Y + P(24), (REAL)P(14), (REAL)P(14)), 0, 0);
    }
    // 攻击按钮
    RECT btn = MkRect(c.right - P(130), c.bottom - P(112), P(110), P(46));
    RectF br((REAL)btn.left, (REAL)btn.top, (REAL)(btn.right - btn.left), (REAL)(btn.bottom - btn.top));
    GradV(g, br, { {0,C(226,96,64)},{1,C(150,44,30)} });
    StrokeRound(g, br, P(6), C(90, 24, 16), 1.4f);
    Txt(g, L"攻 击", fUIB, C(255, 246, 230), br, 1, 1);
}

// ---------- 播放器（千千静听 / 酷狗 / 暴风） ----------
static const wchar_t* PROD_LYRICS[5][4] = {
    { L"我像老鼠爱大米", L"不管有多少风雨", L"我都会依然陪着你", L"这样的爱你" },
    { L"我和你缠缠绵绵翩翩飞", L"飞越这红尘永相随", L"追逐你一生", L"爱恋我千回" },
    { L"我愿变成童话里", L"你爱的那个天使", L"张开双手", L"变成翅膀守护你" },
    { L"雨下整夜 我的爱溢出就像雨水", L"院子落叶 跟我的思念厚厚一叠", L"几句是非 也无法将我的热情冷却", L"你出现在我诗的每一页" },
    { L"2002 年的第一场雪", L"比以往时候来得更晚一些", L"停靠在八楼的二路汽车", L"带走了最后一片飘落的黄叶" }
};

static void DrawPlayer(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    bool video = (w.prod == 10);
    bool kugou = (w.prod == 8);
    // 千千静听：黑灰金属皮肤；酷狗：蓝灰；暴风：深黑
    Color c1 = video ? C(26, 26, 30) : (kugou ? C(38, 52, 74) : C(42, 46, 52));
    Color c2 = video ? C(10, 10, 12) : (kugou ? C(18, 26, 42) : C(20, 22, 26));
    GradV(g, RectF((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top)), { {0,c1},{1,c2} });
    int app = w.prod;
    // —— 显示屏 ——
    RectF lcd((REAL)(c.left + P(12)), (REAL)(c.top + P(12)), (REAL)(c.right - c.left - P(24)), (REAL)P(104));
    GradV(g, lcd, { {0,C(10,14,16)},{1,C(24,30,30)} });
    g.DrawRectangle(&Pen(C(90, 96, 104), 1), RectF(lcd.X, lcd.Y, lcd.Width - 1, lcd.Height - 1));
    if (video) {
        // 暴风：视频区
        RectF vid((REAL)(c.left + P(16)), (REAL)(c.top + P(16)), (REAL)(c.right - c.left - P(32)), (REAL)(c.bottom - c.top - P(150)));
        GradV(g, vid, { {0,C(30,44,66)},{1,C(8,12,20)} });
        int t = (int)((GetTickCount() / 1200 + w.ps0) % 8);
        Txt(g, L"【视频画面】", fUIB, C(90, 120, 160), RectF(vid.X, vid.Y + vid.Height / 2 - P(40), vid.Width, (REAL)P(24)), 1, 0);
        Txt(g, t % 2 ? L"字幕：这就是传说中的 rmvb 画质……" : L"字幕：缓冲中，请稍候……", fUIB, C(255, 240, 130),
            RectF(vid.X, vid.Y + vid.Height - P(46), vid.Width, (REAL)P(22)), 1, 0);
        FillRect(g, RectF(vid.X, vid.Y, vid.Width, (REAL)P(18)), C(0, 0, 0, 120));
        Txt(g, L"暴风影音 5.1  ·  " + std::wstring(PROD_SONGS[w.ps1 % PROD_SONG_COUNT]), fSmall, C(200, 220, 240),
            RectF(vid.X + P(6), vid.Y, vid.Width - P(120), (REAL)P(18)), 0, 1);
    } else {
        // 曲名 / 时间 / 频谱
        Txt(g, PROD_SONGS[w.ps1 % PROD_SONG_COUNT], fUIB, C(120, 240, 170),
            RectF(lcd.X + P(10), lcd.Y + P(6), lcd.Width - P(20), (REAL)P(22)), 0, 0, true);
        Txt(g, L"千千静听 4.6  ·  MP3 128kbps  ·  44kHz", fSmall, C(120, 170, 140),
            RectF(lcd.X + P(10), lcd.Y + P(26), lcd.Width - P(20), (REAL)P(16)), 0, 0);
        int secs = w.ps0 / 10;
        wchar_t tb[32]; swprintf_s(tb, L"%02d:%02d", secs / 60, secs % 60);
        Txt(g, tb, fBig, C(140, 250, 180), RectF(lcd.X + P(10), lcd.Y + P(44), (REAL)P(110), (REAL)P(34)), 0, 0);
        Txt(g, L"/ 04:12", fSmall, C(110, 160, 130), RectF(lcd.X + P(74), lcd.Y + P(58), (REAL)P(80), (REAL)P(18)), 0, 0);
        for (int i = 0; i < 26; ++i) {
            int hh = (int)(P(6) + P(52) * (((i * 37 + (GetTickCount() / 110)) % 19) / 19.0f));
            FillRect(g, RectF(lcd.X + lcd.Width - P(240) + i * P(8), lcd.Y + lcd.Height - P(12) - hh, (REAL)P(5), (REAL)hh),
                     (i % 3 == 0) ? C(90, 230, 150) : C(60, 170, 120));
        }
    }
    // —— 播放列表 ——
    int listTop = (video ? (int)lcd.Y : (int)(lcd.Y + lcd.Height + P(8)));
    int listH = video ? P(84) : P(112);
    RectF listr((REAL)(c.left + P(12)), (REAL)listTop, (REAL)(c.right - c.left - P(24)), (REAL)listH);
    FillRect(g, listr, C(16, 18, 22));
    g.DrawRectangle(&Pen(C(80, 88, 96), 1), RectF(listr.X, listr.Y, listr.Width - 1, listr.Height - 1));
    for (int i = 0; i < PROD_SONG_COUNT; ++i) {
        int y = (int)listr.Y + P(2) + i * P(20);
        bool cur = (i == (w.ps1 % PROD_SONG_COUNT));
        FillRect(g, RectF(listr.X + 1, (REAL)y, listr.Width - 2, (REAL)P(20)), cur ? C(38, 96, 150) : C(16, 18, 22));
        Txt(g, PROD_SONGS[i], fSmall, cur ? C(210, 240, 255) : C(180, 190, 200),
            RectF(listr.X + P(8), (REAL)y, listr.Width - P(60), (REAL)P(20)), 0, 1, true);
        if (cur) Txt(g, L"▶", fSmall, C(120, 240, 170), RectF(listr.X + listr.Width - P(40), (REAL)y, (REAL)P(30), (REAL)P(20)), 2, 1);
    }
    // —— 歌词面板 ——
    if (!video) {
        int ly = (int)(listr.Y + listr.Height + P(6));
        RectF lyr((REAL)(c.left + P(12)), (REAL)ly, (REAL)(c.right - c.left - P(24)), (REAL)(c.bottom - P(96) - ly));
        if (lyr.Height > P(20)) {
            FillRect(g, lyr, C(14, 16, 18));
            g.DrawRectangle(&Pen(C(70, 76, 84), 1), RectF(lyr.X, lyr.Y, lyr.Width - 1, lyr.Height - 1));
            int cur = (int)((w.ps0 / 26) % 4);
            for (int i = 0; i < 4; ++i) {
                bool on = (i == cur);
                Txt(g, PROD_LYRICS[w.ps1 % PROD_SONG_COUNT][i], on ? fUIB : fSmall,
                    on ? C(140, 250, 180) : C(120, 132, 140),
                    RectF(lyr.X + P(10), lyr.Y + P(8) + i * P(22), lyr.Width - P(20), (REAL)P(22)), 1, 0);
            }
        }
    }
    // —— 进度条 ——
    int by = c.bottom - P(64);
    RectF bar((REAL)(c.left + P(14)), (REAL)by, (REAL)(c.right - c.left - P(28)), (REAL)P(8));
    FillRect(g, bar, C(50, 56, 62));
    FillRect(g, RectF(bar.X, bar.Y, bar.Width * ((w.ps0 % 100) / 100.0f), bar.Height), C(70, 200, 140));
    g.DrawRectangle(&Pen(C(30, 34, 38), 1), RectF(bar.X, bar.Y, bar.Width - 1, bar.Height - 1));
    // —— 控制按钮 ——
    const wchar_t* bl[4] = { L"", L"", L"", L"" };
    int bx0 = c.left + 14;
    for (int i = 0; i < 4; ++i) {
        RECT b = MkRect(bx0 + i * P(40), c.bottom - P(50), P(34), P(34));
        RectF br((REAL)b.left, (REAL)b.top, (REAL)(b.right - b.left), (REAL)(b.bottom - b.top));
        GradV(g, br, { {0,C(126,134,142)},{1,C(48,54,60)} });
        g.FillEllipse(&SolidBrush(C(96, 104, 112)), br);
        g.DrawEllipse(&Pen(C(30, 34, 38), 1), br);
        float mx2 = br.X + br.Width / 2, my2 = br.Y + br.Height / 2;
        float s2 = br.Width * 0.20f;
        if (i == 0) {
            PointF t1[3] = { PointF(mx2 - s2 * 1.5f, my2), PointF(mx2 - s2 * 0.2f, my2 - s2), PointF(mx2 - s2 * 0.2f, my2 + s2) };
            PointF t2[3] = { PointF(mx2 + s2 * 0.2f, my2), PointF(mx2 + s2 * 1.5f, my2 - s2), PointF(mx2 + s2 * 1.5f, my2 + s2) };
            Poly(g, t1, 3, C(235, 240, 245)); Poly(g, t2, 3, C(235, 240, 245));
        } else if (i == 1) {
            if (w.ps2) {
                FillRect(g, RectF(mx2 - s2, my2 - s2, s2 * 0.75f, s2 * 2), C(235, 240, 245));
                FillRect(g, RectF(mx2 + s2 * 0.3f, my2 - s2, s2 * 0.75f, s2 * 2), C(235, 240, 245));
            } else {
                PointF t1[3] = { PointF(mx2 - s2 * 0.8f, my2 - s2 * 1.2f), PointF(mx2 + s2 * 1.3f, my2), PointF(mx2 - s2 * 0.8f, my2 + s2 * 1.2f) };
                Poly(g, t1, 3, C(120, 240, 170));
            }
        } else if (i == 2) {
            PointF t1[3] = { PointF(mx2 + s2 * 1.5f, my2), PointF(mx2 + s2 * 0.2f, my2 - s2), PointF(mx2 + s2 * 0.2f, my2 + s2) };
            PointF t2[3] = { PointF(mx2 - s2 * 0.2f, my2), PointF(mx2 - s2 * 1.5f, my2 - s2), PointF(mx2 - s2 * 1.5f, my2 + s2) };
            Poly(g, t1, 3, C(235, 240, 245)); Poly(g, t2, 3, C(235, 240, 245));
        } else {
            FillRect(g, RectF(mx2 - s2, my2 - s2, s2 * 2, s2 * 2), C(235, 240, 245));
        }
    }
    (void)bl;
    Txt(g, L"音量 80%", fSmall, C(150, 160, 170),
        RectF((REAL)(bx0 + 4 * P(40) + P(10)), (REAL)(c.bottom - P(44)), (REAL)P(110), (REAL)P(20)), 0, 0);
    Txt(g, w.ps2 ? L"正在播放" : L"已暂停", fSmall, C(110, 220, 160),
        RectF((REAL)(c.right - P(150)), (REAL)(c.bottom - P(44)), (REAL)P(136), (REAL)P(20)), 2, 0);
    (void)app;
}

// ---------- 迅雷 5 ----------
static void DrawThunder(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    // 工具栏
    RectF tb((REAL)c.left, (REAL)(c.top + P(26)), (REAL)(c.right - c.left), (REAL)P(34));
    GradV(g, tb, { {0,C(250,252,254)},{1,C(214,224,238)} });
    g.DrawLine(&Pen(C(160, 172, 190), 1), PointF(tb.X, tb.Y + tb.Height), PointF(tb.X + tb.Width, tb.Y + tb.Height));
    const wchar_t* acts[4] = { L"新建", L"开始", L"暂停", L"删除" };
    for (int i = 0; i < 4; ++i) {
        float bx = tb.X + P(8) + i * P(62);
        FillRect(g, RectF(bx, tb.Y + P(4), (REAL)P(24), (REAL)P(24)), C(70, 130, 200));
        Txt(g, acts[i], fSmall, C(40, 48, 60), RectF(bx + P(28), tb.Y, (REAL)P(40), tb.Height), 0, 1);
    }
    // 表头
    RectF hd((REAL)c.left, (REAL)(tb.Y + tb.Height + 1), (REAL)(c.right - c.left), (REAL)P(24));
    FillRect(g, hd, C(232, 238, 246));
    Txt(g, L"状态", fSmall, C(60, 70, 84), RectF(hd.X + P(8), hd.Y, (REAL)P(48), hd.Height), 0, 1);
    Txt(g, L"文件名", fSmall, C(60, 70, 84), RectF(hd.X + P(60), hd.Y, (REAL)P(300), hd.Height), 0, 1);
    Txt(g, L"大小", fSmall, C(60, 70, 84), RectF(hd.X + P(360), hd.Y, (REAL)P(80), hd.Height), 0, 1);
    Txt(g, L"进度", fSmall, C(60, 70, 84), RectF(hd.X + P(440), hd.Y, (REAL)P(150), hd.Height), 0, 1);
    Txt(g, L"速度", fSmall, C(60, 70, 84), RectF(hd.X + P(596), hd.Y, (REAL)P(80), hd.Height), 0, 1);
    Txt(g, L"剩余时间", fSmall, C(60, 70, 84), RectF(hd.X + P(676), hd.Y, (REAL)P(80), hd.Height), 0, 1);
    for (int i = 0; i < (int)w.pmap.size(); ++i) {
        int y = (int)(hd.Y + hd.Height + 1) + i * P(28);
        if (y + P(28) > c.bottom - P(24)) break;
        FillRect(g, RectF((REAL)c.left, (REAL)y, (REAL)(c.right - c.left), (REAL)P(28)), i % 2 ? C(248, 250, 253) : C(255, 255, 255));
        // 状态图标
        int p = w.pmap[i];
        FillRect(g, RectF((REAL)(c.left + P(10)), (REAL)(y + P(6)), (REAL)P(16), (REAL)P(16)),
                 p >= 100 ? C(70, 170, 90) : (p > 0 ? C(60, 130, 210) : C(160, 160, 160)));
        Txt(g, p >= 100 ? L"完成" : (p > 0 ? L"下载" : L"等待"), fSmall, C(60, 70, 84),
            RectF((REAL)(c.left + P(30)), (REAL)y, (REAL)P(34), (REAL)P(28)), 0, 1);
        Txt(g, PROD_TASKS[i % 4], fSmall, C(26, 30, 36), RectF((REAL)(c.left + P(60)), (REAL)y, (REAL)P(296), (REAL)P(28)), 0, 1, true);
        const wchar_t* sz[4] = { L"8.2 MB", L"612 MB", L"178 MB", L"6.4 MB" };
        Txt(g, sz[i % 4], fSmall, C(90, 98, 110), RectF((REAL)(c.left + P(360)), (REAL)y, (REAL)P(76), (REAL)P(28)), 0, 1);
        RectF pb((REAL)(c.left + P(440)), (REAL)(y + P(10)), (REAL)P(120), (REAL)P(9));
        FillRect(g, pb, C(226, 230, 236));
        FillRect(g, RectF(pb.X, pb.Y, pb.Width * (p / 100.0f), pb.Height), p >= 100 ? C(80, 180, 100) : C(60, 130, 210));
        g.DrawRectangle(&Pen(C(160, 168, 180), 1), RectF(pb.X, pb.Y, pb.Width - 1, pb.Height - 1));
        Txt(g, std::to_wstring(p) + L"%", fSmall, C(70, 78, 90), RectF(pb.X + pb.Width + P(6), (REAL)y, (REAL)P(48), (REAL)P(28)), 0, 1);
        Txt(g, p >= 100 ? L"" : (std::to_wstring(40 + (i * 37) % 160) + L" KB/s"), fSmall, C(70, 78, 90),
            RectF((REAL)(c.left + P(596)), (REAL)y, (REAL)P(80), (REAL)P(28)), 0, 1);
        Txt(g, p >= 100 ? L"" : (std::to_wstring(2 + (i * 3) % 40) + L" 分钟"), fSmall, C(70, 78, 90),
            RectF((REAL)(c.left + P(676)), (REAL)y, (REAL)P(80), (REAL)P(28)), 0, 1);
    }
    // 状态栏
    RectF sb((REAL)c.left, (REAL)(c.bottom - P(24)), (REAL)(c.right - c.left), (REAL)P(24));
    GradV(g, sb, { {0,C(240,244,250)},{1,C(222,230,240)} });
    g.DrawLine(&Pen(C(170, 182, 198), 1), PointF(sb.X, sb.Y), PointF(sb.X + sb.Width, sb.Y));
    Txt(g, w.pmsg.empty() ? L"正在下载 2 个任务" : w.pmsg, fSmall, C(50, 60, 74),
        RectF(sb.X + P(8), sb.Y, (REAL)P(360), sb.Height), 0, 1, true);
    Txt(g, L"下载: 152 KB/s    上传: 12 KB/s    连接数: 48", fSmall, C(50, 60, 74),
        RectF(sb.X + sb.Width - P(340), sb.Y, (REAL)P(332), sb.Height), 2, 1);
}

// ---------- WinRAR ----------
static void DrawRar(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    const wchar_t* btns[5] = { L"添加", L"解压到", L"测试", L"查看", L"删除" };
    RectF tb((REAL)c.left, (REAL)(c.top + P(26)), (REAL)(c.right - c.left), (REAL)P(48));
    GradV(g, tb, { {0,C(252,252,250)},{1,C(232,230,224)} });
    g.DrawLine(&Pen(C(180, 176, 168), 1), PointF(tb.X, tb.Y + tb.Height), PointF(tb.X + tb.Width, tb.Y + tb.Height));
    for (int i = 0; i < 5; ++i) {
        float bx = tb.X + P(6) + i * P(72);
        RectF ib(bx, tb.Y + P(6), (REAL)P(28), (REAL)P(34));
        FillRect(g, ib, i == 0 ? C(120, 90, 190) : (i == 1 ? C(90, 150, 80) : C(120, 130, 146)));
        Txt(g, btns[i], fSmall, C(30, 30, 34), RectF(bx + P(30), tb.Y, (REAL)P(42), tb.Height), 0, 1);
    }
    // 地址栏
    RectF ab((REAL)c.left, (REAL)(tb.Y + tb.Height + 2), (REAL)(c.right - c.left), (REAL)P(24));
    FillRect(g, ab, C(255, 255, 255));
    g.DrawRectangle(&Pen(C(170, 170, 166), 1), RectF(ab.X + P(4), ab.Y + P(3), ab.Width - P(8), ab.Height - P(6)));
    Txt(g, L"C:\\Documents and Settings\\Administrator\\桌面", fSmall, C(30, 30, 34),
        RectF(ab.X + P(10), ab.Y, ab.Width - P(20), ab.Height), 0, 1);
    // 列表
    int ly = (int)ab.Y + (int)ab.Height + 2;
    RectF hd((REAL)c.left, (REAL)ly, (REAL)(c.right - c.left), (REAL)P(22));
    FillRect(g, hd, C(238, 236, 230));
    Txt(g, L"名称", fSmall, C(50, 46, 40), RectF(hd.X + P(10), hd.Y, (REAL)P(280), hd.Height), 0, 1);
    Txt(g, L"大小", fSmall, C(50, 46, 40), RectF(hd.X + P(300), hd.Y, (REAL)P(90), hd.Height), 0, 1);
    Txt(g, L"类型", fSmall, C(50, 46, 40), RectF(hd.X + P(400), hd.Y, (REAL)P(120), hd.Height), 0, 1);
    Txt(g, L"修改时间", fSmall, C(50, 46, 40), RectF(hd.X + P(530), hd.Y, (REAL)P(140), hd.Height), 0, 1);
    const wchar_t* nm[4] = { L"..", L"火影忍者 第 128 集.rmvb", L"QQ2004 正式版.exe", L"照片 2005 暑假" };
    const wchar_t* sz[4] = { L"", L"178,233,344", L"8,589,934", L"" };
    const wchar_t* tp[4] = { L"上级目录", L"RMVB 视频", L"应用程序", L"文件夹" };
    const wchar_t* dt[4] = { L"", L"2005-08-12 21:04", L"2005-07-30 09:22", L"2005-06-18 15:40" };
    for (int i = 0; i < 4; ++i) {
        int y = ly + P(24) + i * P(24);
        bool sel = (i == w.psy);
        FillRect(g, RectF((REAL)c.left, (REAL)y, (REAL)(c.right - c.left), (REAL)P(24)), sel ? C(49, 106, 197) : (i % 2 ? C(252, 250, 246) : C(255, 255, 255)));
        Color tc = sel ? C(255, 255, 255) : C(40, 36, 30);
        // 图标
        RectF ic((REAL)(c.left + P(8)), (REAL)(y + P(4)), (REAL)P(16), (REAL)P(16));
        if (i == 3) { FillRect(g, ic, sel ? C(255, 240, 180) : C(240, 200, 90)); }
        else if (i == 0) { FillRect(g, ic, sel ? C(220, 230, 250) : C(200, 205, 215)); }
        else { FillRect(g, ic, sel ? C(210, 230, 250) : C(150, 190, 230)); }
        Txt(g, nm[i], fSmall, tc, RectF((REAL)(c.left + P(30)), (REAL)y, (REAL)P(266), (REAL)P(24)), 0, 1, true);
        Txt(g, sz[i], fSmall, tc, RectF((REAL)(c.left + P(300)), (REAL)y, (REAL)P(96), (REAL)P(24)), 2, 1);
        Txt(g, tp[i], fSmall, tc, RectF((REAL)(c.left + P(400)), (REAL)y, (REAL)P(126), (REAL)P(24)), 0, 1);
        Txt(g, dt[i], fSmall, tc, RectF((REAL)(c.left + P(530)), (REAL)y, (REAL)P(140), (REAL)P(24)), 0, 1);
    }
    // 进度 + 状态栏
    RectF pg((REAL)(c.left + P(8)), (REAL)(c.bottom - P(52)), (REAL)(c.right - c.left - P(16)), (REAL)P(12));
    FillRect(g, pg, C(230, 226, 218));
    FillRect(g, RectF(pg.X, pg.Y, pg.Width * (w.ps0 / 100.0f), pg.Height), C(120, 90, 190));
    g.DrawRectangle(&Pen(C(150, 146, 138), 1), RectF(pg.X, pg.Y, pg.Width - 1, pg.Height - 1));
    Txt(g, w.ps2 == 0 ? L"就绪" : (w.ps2 == 1 ? L"正在压缩…" : L"完成"), fSmall, C(70, 66, 60),
        RectF((REAL)(c.left + P(8)), (REAL)(c.bottom - P(36)), (REAL)P(90), (REAL)P(18)), 0, 0);
    Txt(g, w.pmsg, fSmall, C(70, 66, 60), RectF((REAL)(c.left + P(100)), (REAL)(c.bottom - P(36)), (REAL)(c.right - c.left - P(300)), (REAL)P(18)), 0, 0, true);
    Txt(g, L"3 个对象, 178 MB", fSmall, C(70, 66, 60),
        RectF((REAL)(c.right - P(190)), (REAL)(c.bottom - P(36)), (REAL)P(180), (REAL)P(18)), 2, 0);
}

// ---------- 浩方 / 联众 ----------
static void DrawLobby(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    bool hf = (w.prod == 7);
    GradV(g, RectF((REAL)c.left, (REAL)(c.top + P(26)), (REAL)(c.right - c.left), (REAL)(c.bottom - c.top - P(26))),
          hf ? std::vector<Stop>{ {0,C(22,30,42)},{1,C(10,14,20)} }
             : std::vector<Stop>{ {0,C(24,54,96)},{1,C(10,24,46)} });
    // 标签栏
    RectF tabs((REAL)c.left, (REAL)(c.top + P(26)), (REAL)(c.right - c.left), (REAL)P(26));
    FillRect(g, tabs, C(0, 0, 0, 90));
    const wchar_t* tb[3] = { L"对战大厅", L"我的好友", L"设置" };
    for (int i = 0; i < 3; ++i) {
        RectF t((REAL)(c.left + P(8) + i * P(96)), (REAL)tabs.Y, (REAL)P(88), tabs.Height);
        if (i == 0) GradV(g, t, { {0,C(60,120,190)},{1,C(30,70,130)} });
        Txt(g, tb[i], fSmall, i == 0 ? C(255, 255, 255) : C(170, 185, 200), t, 1, 1);
    }
    // 房间列表
    RectF lr((REAL)(c.left + P(8)), (REAL)(tabs.Y + tabs.Height + P(6)), (REAL)P(430), (REAL)(c.bottom - tabs.Y - tabs.Height - P(60)));
    FillRect(g, lr, C(18, 24, 32));
    g.DrawRectangle(&Pen(C(70, 90, 110), 1), RectF(lr.X, lr.Y, lr.Width - 1, lr.Height - 1));
    FillRect(g, RectF(lr.X + 1, lr.Y + 1, lr.Width - 2, (REAL)P(20)), C(36, 46, 58));
    Txt(g, L"房间名称", fSmall, C(150, 175, 195), RectF(lr.X + P(8), lr.Y + 1, (REAL)P(240), (REAL)P(20)), 0, 1);
    Txt(g, L"人数", fSmall, C(150, 175, 195), RectF(lr.X + P(280), lr.Y + 1, (REAL)P(60), (REAL)P(20)), 0, 1);
    Txt(g, L"延迟", fSmall, C(150, 175, 195), RectF(lr.X + P(350), lr.Y + 1, (REAL)P(60), (REAL)P(20)), 0, 1);
    const wchar_t* rooms[6] = { L"[上海电信] 菜鸟乐园 01", L"[上海电信] 高手区 03", L"[北京网通] 半夜不睡 07",
                                L"[广东电信] 仅限女生 02", L"[成都电信] 联机对战 11", L"[杭州电信] 新手练习 09" };
    for (int i = 0; i < 6; ++i) {
        int y = (int)lr.Y + P(24) + i * P(26);
        bool sel = (i == w.ps2);
        FillRect(g, RectF(lr.X + 1, (REAL)y, lr.Width - 2, (REAL)P(26)), sel ? C(40, 90, 150) : (i % 2 ? C(22, 28, 36) : C(18, 24, 32)));
        Txt(g, rooms[i], fSmall, sel ? C(255, 255, 255) : C(180, 195, 210),
            RectF(lr.X + P(8), (REAL)y, (REAL)P(270), (REAL)P(26)), 0, 1);
        Txt(g, (i % 3 == 0) ? L"满" : std::to_wstring(12 + i * 7) + L"/16", fSmall, sel ? C(220, 235, 255) : C(150, 165, 180),
            RectF(lr.X + P(280), (REAL)y, (REAL)P(60), (REAL)P(26)), 0, 1);
        Color pc = (i % 3 == 0) ? C(230, 90, 80) : C(120, 210, 140);
        Txt(g, std::to_wstring(18 + i * 13) + L"ms", fSmall, pc,
            RectF(lr.X + P(350), (REAL)y, (REAL)P(60), (REAL)P(26)), 0, 1);
    }
    // 右侧信息
    RectF side((REAL)(lr.X + lr.Width + P(8)), (REAL)lr.Y, (REAL)(c.right - P(8) - (lr.X + lr.Width + P(8))), (REAL)lr.Height);
    FillRect(g, side, C(16, 22, 30));
    g.DrawRectangle(&Pen(C(70, 90, 110), 1), RectF(side.X, side.Y, side.Width - 1, side.Height - 1));
    Txt(g, hf ? L"浩方对战平台 3.0" : L"联众世界 3.0", fUIB, C(120, 200, 255),
        RectF(side.X + P(10), side.Y + P(8), side.Width - P(20), (REAL)P(22)), 0, 0);
    Txt(g, hf ? L"CS 1.6  已安装\n游戏路径：D:\\Games\\CS1.6\n\n服务器：上海电信 01\n版本：47 协议 3647" 
              : L"游戏：斗地主 / 升级 / 保皇\n在线人数：128,431\n\n房间：新手场\n规则：三局两胜",
        fSmall, C(160, 180, 196), RectF(side.X + P(10), side.Y + P(36), side.Width - P(20), side.Height - P(80)), 0, 0, false, true);
    // 进入按钮
    RECT btn = MkRect(c.left + P(8), c.bottom - P(40), P(100), P(28));
    RectF br((REAL)btn.left, (REAL)btn.top, (REAL)(btn.right - btn.left), (REAL)(btn.bottom - btn.top));
    GradV(g, br, { {0,C(110,200,120)},{1,C(36,120,60)} });
    StrokeRound(g, br, P(4), C(20, 70, 34), 1.2f);
    Txt(g, L"进入房间", fUIB, C(255, 255, 255), br, 1, 1);
    Txt(g, w.pmsg, fSmall, C(150, 180, 200),
        RectF((REAL)(c.left + P(120)), (REAL)(c.bottom - P(34)), (REAL)P(480), (REAL)P(20)), 0, 0);
}

static void DrawProduct(Graphics& g, XpWindow& w) {
    RECT c = ContentRect(w);
    FillRect(g, RectF((REAL)c.left, (REAL)c.top, (REAL)(c.right - c.left), (REAL)(c.bottom - c.top)), C(236, 233, 216));
    switch (w.prod) {
    case 0: DrawRace(g, w); break;
    case 1: ProdHeader(g, w, L"节奏模式 · D F J K"); DrawRhythm(g, w); break;
    case 2: ProdHeader(g, w, L"小区 1 · 第 " + std::to_wstring(w.ps1) + L" 关"); DrawBomb(g, w); break;
    case 3: ProdHeader(g, w, L"沙巴克城外的荒野"); DrawRPG(g, w); break;
    case 4: ProdHeader(g, w, L"de_dust2 · 单人训练"); DrawShoot(g, w); break;
    case 5: ProdHeader(g, w, L"长安城外"); DrawRPG(g, w); break;
    case 6: ProdHeader(g, w, L"八键模式 · D F J K"); DrawRhythm(g, w); break;
    case 7: ProdHeader(g, w, L"对战大厅"); DrawLobby(g, w); break;
    case 8: ProdHeader(g, w, L"酷狗音乐 4.0"); DrawPlayer(g, w); break;
    case 9: ProdHeader(g, w, L"千千静听 4.6"); DrawPlayer(g, w); break;
    case 10: ProdHeader(g, w, L"暴风影音 5.1"); DrawPlayer(g, w); break;
    case 11: ProdHeader(g, w, L"迅雷 5.0"); DrawThunder(g, w); break;
    case 12: ProdHeader(g, w, L"WinRAR 3.50"); DrawRar(g, w); break;
    default: ProdHeader(g, w, L""); break;
    }
}

static void ProductTick(XpWindow& w) {
    DWORD now = GetTickCount();
    if (now - w.ptick < 90) return;
    w.ptick = now;
    int app = w.prod;
    if (app == 0) {
        if (w.rcFinish) return;
        if (w.rcCd > 0) {
            w.rcCd -= 90;
            if (w.rcCd <= 0) { w.rcCd = 0; w.rcTime = 0; Snd(L"race_go.wav"); }
            return;
        }
        bool up = (GetAsyncKeyState(VK_UP) & 0x8000) != 0;
        { static int autoRace = -1; if (autoRace < 0) { char b[8] = {0}; autoRace = (GetEnvironmentVariableA("XPRACE", b, 8) > 0) ? 1 : 0; } if (autoRace) up = true; }
        bool dwn = (GetAsyncKeyState(VK_DOWN) & 0x8000) != 0;
        bool lf = (GetAsyncKeyState(VK_LEFT) & 0x8000) != 0;
        bool rt = (GetAsyncKeyState(VK_RIGHT) & 0x8000) != 0;
        bool sh = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        bool ct = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        w.rcTime += 90;
        // 转向（平滑，回正）
        float steer = (rt ? 1.0f : 0.0f) - (lf ? 1.0f : 0.0f);
        w.rcLat += (steer - w.rcLat) * 0.32f;
        // 漂移：高速 + 打方向 + Shift
        bool drifting = sh && w.rcSpd > 110 && (lf || rt);
        w.rcDrift = drifting ? 1 : 0;
        if (drifting) {
            w.rcNitro += 3.2f + w.rcSpd / 90.0f;
            if (w.rcNitro > 100) w.rcNitro = 100;
            w.rcSpd -= 1.2f;
        }
        // 放氮气
        if (ct && w.rcNitro > 25 && w.rcBoost <= 0) {
            w.rcBoost = 1600;
            w.rcNitro -= 25;
            Snd(L"race_boost.wav");
        }
        if (w.rcBoost > 0) w.rcBoost -= 90;
        // 速度
        float cap = (w.rcBoost > 0) ? 300.0f : 232.0f;
        if (up) w.rcSpd += (w.rcBoost > 0) ? 9.0f : 6.2f;
        else if (dwn) w.rcSpd -= 7.0f;
        else w.rcSpd -= 2.0f;
        if (drifting) cap = 250.0f;
        if (w.rcSpd > cap) w.rcSpd = cap;
        if (w.rcSpd < 0) w.rcSpd = 0;
        // 距离：90ms 内 rcSpd(km/h) → 米
        w.rcDist += (int)(w.rcSpd * 0.09 / 3.6 * 6.0);
        // 障碍滚动（4 拍一次换行）
        if ((w.rcTime / 90) % 4 == 0) {
            for (int i = 9; i > 0; --i) w.pmap[3 + i] = w.pmap[3 + i - 1];
            w.pmap[3] = (rand() % 3 == 0) ? -1 : (int)(rand() % 3);
        }
        // 撞到最前排的障碍（按车道判定）
        int myLane = (int)((w.rcLat + 1.0f) * 1.5f);
        if (myLane < 0) myLane = 0;
        if (myLane > 2) myLane = 2;
        if (w.pmap[12] == myLane) {
            w.rcSpd *= 0.35f;
            w.pmap[12] = -1;
            w.pmsg = L"撞到障碍！";
            Snd(L"race_crash.wav");
        } else {
            w.pmsg = L"";
        }
        // 对手 AI
        for (int i = 0; i < 3; ++i) {
            w.pmap[i] += 14 + rand() % 5 + ((i == 2) ? 3 : 0);
        }
        // 圈数与名次
        w.rcLap = 1 + w.rcDist / 3000;
        if (w.rcLap > 2) w.rcLap = 2;
        int ahead = 0;
        for (int i = 0; i < 3; ++i) if (w.pmap[i] > w.rcDist) ++ahead;
        w.rcRank = ahead + 1;
        if (w.rcDist >= 6000) {
            w.rcFinish = 1;
            w.rcLap = 2;
            Snd(L"race_finish.wav");
        }
    } else if (app == 4) {
        if (w.csFlash > 0) w.csFlash -= 90;
        w.csMs += 90;
        bool sec = false;
        if (w.csMs >= 1000) { w.csMs -= 1000; sec = true; }
        if (w.csState == 0) {
            if (sec) {
                w.csFreeze -= 1;
                if (w.csFreeze <= 0) { w.csState = 1; w.csTimer = 115; w.csKills = 0; w.csFeed.clear(); }
            }
        } else if (w.csState == 1) {
            if (sec) {
                if (--w.csTimer <= 0) {
                    w.csState = 2;
                    w.csT++;
                    w.pmsg = L"T";
                    w.csFeed = L"时间到 · 恐怖分子获胜";
                    Snd(L"cs_lose.wav");
                }
            }
        } else {
            if (sec) {
                w.csState = 0;
                w.csFreeze = 5;
                w.csMs = 0;
                w.csHp = 100;
                w.csAmmo = w.csWeapon == 0 ? 12 : 30;
                if (w.csWeapon != 0) w.csMag = 90;
                w.csMoney += 1400;
                w.csEnemyHp = 100;
                w.psx = 0; w.psy = 0;
                w.csFeed.clear();
            }
        }
    } else if (app == 1 || app == 6) {
        for (int i = 0; i < 4; ++i) {
            if (w.pmap[i] < 0) continue;
            w.pmap[i] += P(9);
            if (w.pmap[i] > ContentRect(w).bottom - P(40)) { w.pmap[i] = -1; w.ps1 = 0; w.pmsg = L"MISS"; }
        }
        if (rand() % 3 == 0) {
            int lane = rand() % 4;
            if (w.pmap[lane] < 0) w.pmap[lane] = ContentRect(w).top + P(30);
        }
    } else if (app == 2 && w.ps2 > 0) {
        if (--w.ps2 == 0) {
            // 爆炸：十字 2 格
            int px = w.psx, py = w.psy;
            for (int d = -2; d <= 2; ++d) {
                int ax = px + d, ay = py;
                if (ax >= 0 && ax < 9 && ay >= 0 && ay < 9) {
                    int id = ay * 9 + ax;
                    if (w.pmap[id] == 1) { w.pmap[id] = 0; w.ps0 += 10; }
                }
                int bx = px, by = py + d;
                if (bx >= 0 && bx < 9 && by >= 0 && by < 9) {
                    int id = by * 9 + bx;
                    if (w.pmap[id] == 1) { w.pmap[id] = 0; w.ps0 += 10; }
                }
            }
            Snd(L"bomb.wav");
        }
    } else if ((app == 8 || app == 9 || app == 10) && w.ps2) {
        w.ps0++;
        if (w.ps0 % 100 == 0) { w.ps1 = (w.ps1 + 1) % PROD_SONG_COUNT; w.pmsg = PROD_SONGS[w.ps1]; }
    } else if (app == 11) {
        static int tlTick = 0;
        if (++tlTick % 3) return;
        for (auto& p : w.pmap) if (p > 0 && p < 100) { p += 1 + rand() % 3; if (p > 100) p = 100; }
    } else if (app == 12 && w.ps2 == 1) {
        w.ps0 += 3;
        if (w.ps0 >= 100) {
            w.ps0 = 100; w.ps2 = 2;
            w.pmsg = L"已生成 “火影忍者 第 128 集.rar”（压缩后 121 MB）";
        }
    }
}

static void ProductKey(XpWindow& w, WPARAM vk) {
    int app = w.prod;
    int cwx = ContentRect(w).right - ContentRect(w).left;
    if (app == 0) {
        if (vk == 'R') ProdInit(w);
        else if (vk == VK_RETURN && w.rcFinish) ProdInit(w);
    } else if (app == 2) {
        if (vk == VK_LEFT && w.psx > 0 && w.pmap[w.psy * 9 + w.psx - 1] != 2) w.psx--;
        else if (vk == VK_RIGHT && w.psx < 8 && w.pmap[w.psy * 9 + w.psx + 1] != 2) w.psx++;
        else if (vk == VK_UP && w.psy > 0 && w.pmap[(w.psy - 1) * 9 + w.psx] != 2) w.psy--;
        else if (vk == VK_DOWN && w.psy < 8 && w.pmap[(w.psy + 1) * 9 + w.psx] != 2) w.psy++;
        else if (vk == VK_SPACE && w.ps2 == 0) { w.ps2 = 12; Snd(L"blip.wav"); }
        else if (vk == 'R') ProdInit(w);
    } else if (app == 1 || app == 6) {
        int lane = -1;
        if (vk == 'D') lane = 0; else if (vk == 'F') lane = 1;
        else if (vk == 'J') lane = 2; else if (vk == 'K') lane = 3;
        int hitY = ContentRect(w).bottom - P(70);
        if (lane >= 0 && lane < (int)w.pmap.size() && w.pmap[lane] >= 0) {
            int d = abs((int)w.pmap[lane] - hitY);
            if (d < P(60)) { w.ps0 += (d < P(24)) ? 100 : 50; w.ps1++; w.pmsg = (d < P(24)) ? L"PERFECT" : L"GOOD"; Snd(L"note.wav"); }
            else { w.ps1 = 0; w.pmsg = L"MISS"; }
            w.pmap[lane] = -1;
        }
    } else if (app == 3 || app == 5) {
        if (vk == VK_SPACE) {
            w.ps2 -= 12 + (int)(rand() % 10);
            if (w.ps2 <= 0) {
                w.ps2 = 100; w.ps1 += 30; w.ps0++;
                w.pmsg = L"怪物被击杀，获得经验 30，掉落一件装备。";
                Snd(L"ding.wav");
            } else w.pmsg = L"你砍了一刀，怪物掉了点血。";
        }
        if (vk == 'R') ProdInit(w);
    } else if (app == 4) {
        if (w.csState == 1) {
            if (vk == 'R' && w.csAmmo < w.csMag) { w.csAmmo = w.csMag; w.pmsg = L"换弹匣完成。"; Snd(L"cs_reload.wav"); }
            else if (vk == '1' && w.csWeapon != 0) { w.csWeapon = 0; w.csAmmo = 12; w.csMag = 12; }
            else if (vk == '2' && w.csWeapon == 1) { w.csWeapon = 2; w.csAmmo = 0; w.csMag = 0; }
        } else if (w.csState == 0) {
            // 买枪
            if (vk == '1' && w.csMoney >= 400) { w.csMoney -= 400; w.csWeapon = 0; w.csAmmo = 12; w.csMag = 12; Snd(L"cs_buy.wav"); }
            else if (vk == '2' && w.csMoney >= 3100) { w.csMoney -= 3100; w.csWeapon = 1; w.csAmmo = 30; w.csMag = 90; Snd(L"cs_buy.wav"); }
            else if (vk == '3' && w.csMoney >= 650) { w.csMoney -= 650; w.csArmor = 100; Snd(L"cs_buy.wav"); }
            else if (vk == '4' && w.csMoney >= 200 && w.csArmor < 100) { }
            else if (vk == 'R') { w.csState = 1; w.csTimer = 115; w.csKills = 0; }
        }
    } else if (app == 8 || app == 9 || app == 10) {
        if (vk == VK_SPACE) { w.ps2 = !w.ps2; }
    }
    (void)cwx;
}

static void ProductClick(XpWindow& w, int b, int idx) {
    (void)idx;
    int app = w.prod;
    RECT c = ContentRect(w);
    if (b == 10) {                              // 画面区
        if (app == 4) {                         // CS 开枪
            if (w.csState != 1) { Snd(L"cs_empty.wav"); return; }
            if (w.csAmmo <= 0) { w.pmsg = L"弹匣空了，按 R 换弹。"; Snd(L"cs_empty.wav"); return; }
            w.csAmmo--;
            w.csFlash = 120;
            Snd(L"shot.wav");
            float ex = 0, feetY = 0, sc = 1, bw = 0, bh = 0;
            ShootEnemyBox(w, ex, feetY, sc, bw, bh);
            bool hit = (g_mx > ex - bw * 0.70f && g_mx < ex + bw * 0.70f &&
                        g_my > feetY - bh && g_my < feetY + P(4));
            bool head = (g_my > feetY - bh && g_my < feetY - bh * 0.78f);
            if (hit) {
                int dmg = (w.csWeapon == 1) ? (26 + (int)(rand() % 12)) : (16 + (int)(rand() % 8));
                if (head) dmg = (int)(dmg * 2.6f);
                w.csEnemyHp -= dmg;
                w.csFeed = (head ? L"你 [爆头] 击中恐怖分子  -" : L"你 击中恐怖分子  -") + std::to_wstring(dmg);
                Snd(head ? L"cs_head.wav" : L"cs_hit.wav");
                if (w.csEnemyHp <= 0) {
                    w.csKills++;
                    w.csMoney += 300;
                    w.csFeed = L"你 击杀了 恐怖分子  +$300";
                    w.csEnemyHp = 100;
                    w.psx = P(230) + (int)(rand() % (std::max)(1, (int)((c.right - c.left) - P(470))));
                    w.psy = (int)(rand() % P(110));
                    if (w.csKills >= w.csNeed) {
                        w.csState = 2;
                        w.csCT++;
                        w.pmsg = L"CT";
                        w.csFeed = L"反恐精英获胜 · 目标清除";
                        Snd(L"cs_win.wav");
                    }
                }
            } else {
                w.pmsg = L"打偏了。";
                // 敌人还击
                if (rand() % 5 == 0) {
                    int dmg = 8 + (int)(rand() % 12);
                    if (w.csArmor > 0) { w.csArmor -= dmg / 2; dmg /= 2; if (w.csArmor < 0) w.csArmor = 0; }
                    w.csHp -= dmg;
                    w.csFeed = L"恐怖分子 击中你  -" + std::to_wstring(dmg);
                    Snd(L"cs_pain.wav");
                    if (w.csHp <= 0) {
                        w.csState = 2;
                        w.csT++;
                        w.pmsg = L"T";
                        w.csHp = 0;
                        w.csFeed = L"你阵亡了 · 恐怖分子获胜";
                    }
                }
            }
            return;
        }
        if (app == 2) {                         // 泡泡堂移动
            int cell = (std::min)((c.right - c.left) / 9, (c.bottom - c.top - P(34)) / 9);
            int x0 = c.left + ((c.right - c.left) - cell * 9) / 2, y0 = c.top + P(32);
            int gx = (g_mx - x0) / cell, gy = (g_my - y0) / cell;
            if (gx >= 0 && gx < 9 && gy >= 0 && gy < 9) {
                int d = abs(gx - w.psx) + abs(gy - w.psy);
                if (d <= 2 && w.pmap[gy * 9 + gx] == 0) { w.psx = gx; w.psy = gy; Snd(L"blip.wav"); }
                else w.pmsg = L"走不过去。";
            }
            return;
        }
        Snd(L"blip.wav");
        return;
    }
    if (app == 3 || app == 5) {                 // 攻击
        w.ps2 -= 14 + (int)(rand() % 9);
        if (w.ps2 <= 0) {
            w.ps2 = 100; w.ps1 += 30;
            if (w.ps1 >= 100) { w.ps1 -= 100; w.ps0++; }
            w.pmsg = L"怪物被击杀，获得经验 30，掉落一件装备。";
            Snd(L"hit.wav");
        } else w.pmsg = L"你砍了一刀，怪物掉了点血。";
        return;
    }
    if (app == 11) {                            // 迅雷新建任务
        if (w.pmap.size() < 8) w.pmap.push_back(0);
        w.pmsg = L"已添加一个新任务，开始排队下载…";
        Snd(L"blip.wav");
        return;
    }
    if (app == 12) {                            // WinRAR 开始压缩
        w.ps0 = 0; w.ps2 = 1;
        w.pmsg = L"正在压缩…（老赛扬跑得慢，忍一下）";
        Snd(L"click.wav");
        return;
    }
    if (app == 7 || app == 15) {                // 大厅
        if (b == 0) { w.pmsg = L"已进入 " + std::wstring(w.prod == 7 ? L"浩方对战平台 · 上海电信 01 房" : L"联众世界 · 斗地主 新手场"); Snd(L"blip.wav"); }
        else if (b >= 20 && b < 26) { w.ps2 = b - 20; w.pmsg = L"已选中房间，点“进入房间”。"; Snd(L"blip.wav"); }
        return;
    }
    if (app == 8 || app == 9 || app == 10) {    // 播放器
        if (b == 0) { w.ps1 = (w.ps1 + PROD_SONG_COUNT - 1) % PROD_SONG_COUNT; w.ps0 = 0; w.pmsg = PROD_SONGS[w.ps1]; }
        else if (b == 1) { w.ps2 = !w.ps2; }
        else if (b == 2) { w.ps1 = (w.ps1 + 1) % PROD_SONG_COUNT; w.ps0 = 0; w.pmsg = PROD_SONGS[w.ps1]; }
        else if (b == 3) { w.pmsg = w.ps2 ? L"音量 80%（声卡是 AC97）" : L"静音"; }
        else if (b >= 30 && b < 30 + PROD_SONG_COUNT) { w.ps1 = b - 30; w.ps0 = 0; w.ps2 = 1; w.pmsg = PROD_SONGS[w.ps1]; }
        Snd(L"click.wav");
        return;
    }
    if (b >= 40 && b < 43) { w.psy = b - 40; Snd(L"click.wav"); return; }
    Snd(L"click.wav");
}

static void OpenProduct(int app) {
    if (app < 0 || app >= STORE_COUNT) return;
    if (app == 13) {   // QQ 空间：用 IE 打开腾讯
        OpenApp(APP_IE);
        if (XpWindow* aw = ActiveWin()) if (aw->app == APP_IE) {
            aw->ieKind = 1; aw->ieSite = 10; aw->ieUrl = SITES[10].host;
            aw->ieStatus = L"正在打开 QQ 空间…";
            aw->title = L"QQ 空间 - Windows Internet Explorer";
        }
        return;
    }
    if (app == 14) {   // 4399：用 IE 打开好123
        OpenApp(APP_IE);
        if (XpWindow* aw = ActiveWin()) if (aw->app == APP_IE) {
            aw->ieKind = 8; aw->ieSite = -1; aw->ieUrl = L"http://www.hao123.com";
            aw->ieStatus = L"好123 小游戏";
            aw->title = L"4399 小游戏 - Windows Internet Explorer";
        }
        return;
    }
    CreateWindowOf(APP_PRODUCT, STORE_APPS[app].name);
    XpWindow* w = ActiveWin();
    if (!w) return;
    w->prod = app;
    w->title = STORE_APPS[app].name;
    w->icon = STORE_APPS[app].icon;
    // 每个程序自己的窗口大小
    int cw2 = P(860), ch2 = P(560);
    switch (app) {
    case 0: cw2 = P(960); ch2 = P(620); break;
    case 1: case 6: cw2 = P(860); ch2 = P(600); break;
    case 2: cw2 = P(720); ch2 = P(640); break;
    case 3: case 5: cw2 = P(900); ch2 = P(600); break;
    case 4: cw2 = P(960); ch2 = P(640); break;
    case 7: case 15: cw2 = P(780); ch2 = P(520); break;
    case 8: case 9: cw2 = P(580); ch2 = P(500); break;
    case 10: cw2 = P(780); ch2 = P(600); break;
    case 11: cw2 = P(880); ch2 = P(400); break;
    case 12: cw2 = P(820); ch2 = P(520); break;
    default: break;
    }
    {
        int ex = BorderW() * 2;
        int ey = BorderW() * 2 + TitleH() + (HasMenuBar(APP_PRODUCT) ? MenuBarH() : 0);
        w->rc.right = w->rc.left + cw2 + ex;
        w->rc.bottom = w->rc.top + ch2 + ey;
        if (w->rc.right > g_W) { w->rc.left = (std::max)(0, g_W - (cw2 + ex)); w->rc.right = w->rc.left + cw2 + ex; }
        if (w->rc.bottom > g_H - P(30)) { w->rc.top = (std::max)(0, g_H - P(30) - (ch2 + ey)); w->rc.bottom = w->rc.top + ch2 + ey; }
        w->rcNormal = w->rc;
    }
    ProdInit(*w);
    Snd(L"open.wav");
    if (g_hwnd) SetTimer(g_hwnd, 5, 90, nullptr);
    InvalidateAll();
}

// ================= 命中测试 =================
static RECT AllProgramsHitRc() {
    RECT ap = SMAllProgramsRc();
    RECT lp = SMLeftPaneRc();
    ap.top = lp.bottom - P(30);
    ap.bottom = lp.bottom - P(3);
    return ap;
}

// ---------------- IE6 站内浏览 / 应用商店 ----------------
static void IELower(std::wstring& s) { for (auto& c : s) if (c >= L'A' && c <= L'Z') c = (wchar_t)(c + 32); }

static void IEGO(XpWindow& w) {
    if (!g_online) {
        // 还没拨号：经典“无法显示该网页”
        w.ieKind = 7; w.ieSite = -1; w.ieFlash = false;
        w.ieStatus = L"无法显示该网页";
        Snd(L"error.wav");
        return;
    }
    std::wstring u = ConTrim(w.ieUrl);
    if (u.empty()) { w.ieStatus = L"请输入网址"; return; }
    std::wstring lu = u; IELower(lu);
    // 去掉协议
    size_t ps = lu.find(L"://");
    if (ps != std::wstring::npos) { lu = lu.substr(ps + 3); u = u.substr(ps + 3); }
    // 百度搜索
    size_t q = lu.find(L"wd=");
    if (lu.find(L"baidu.com/s") != std::wstring::npos && q != std::wstring::npos) {
        std::wstring kw = u.substr(q + 3);
        size_t amp = kw.find(L'&'); if (amp != std::wstring::npos) kw = kw.substr(0, amp);
        w.ieQuery = kw; w.ieSite = 1; w.ieKind = 2;
        w.ieStatus = L"百度搜索：" + kw;
        Snd(L"click.wav"); return;
    }
    // 微软 IE7 主页 / 好123 两个特殊地址
    if (lu.find(L"microsoft.com") != std::wstring::npos && lu.find(L"/ie") != std::wstring::npos) {
        w.ieKind = 0; w.ieSite = -1; w.ieTabSel = 0;
        w.ieUrl = L"http://www.microsoft.com/windows/ie/default.mspx";
        w.ieStatus = L"完成";
        w.title = L"Internet Explorer 7: Home - Windows Internet Explorer";
        Snd(L"open.wav"); return;
    }
    // 站内站点匹配
    int hit = -1;
    for (int i = 0; i < SITE_COUNT; ++i) {
        std::wstring h = SITES[i].host; IELower(h);
        std::wstring h2 = h;
        if (h2.rfind(L"www.", 0) == 0) h2 = h2.substr(4);
        if (lu.find(h) != std::wstring::npos || lu.find(h2) != std::wstring::npos) { hit = i; break; }
    }
    if (hit >= 0) {
        w.ieSite = hit; w.ieKind = (hit == 7 ? 3 : 1);
        if (hit == 4) w.ieKind = 8;   // 好123 走老首页
        w.ieInbox = false;
        w.ieStatus = L"正在打开 " + std::wstring(SITES[hit].title) + L" …";
        w.title = std::wstring(SITES[hit].title) + L" - Windows Internet Explorer";
        Snd(L"open.wav");
        return;
    }
    // 不是网址而是搜索词
    if (lu.find(L'.') == std::wstring::npos) {
        w.ieQuery = u; w.ieSite = 1; w.ieKind = 2;
        w.ieStatus = L"百度搜索：" + u;
        Snd(L"click.wav"); return;
    }
    w.ieKind = 6; w.ieSite = -1;
    w.ieHost = lu;
    w.ieStatus = L"完成";
    w.title = lu + L" - Windows Internet Explorer";
    Snd(L"open.wav");
}

static void StoreInstall(XpWindow& w, int app) {
    if (app < 0 || app >= STORE_COUNT) return;
    if (app < (int)g_storeInst.size() && g_storeInst[app]) {
        w.storeMsg = L"“" + STORE_APPS[app].name + L"”已经安装过了，桌面上可以直接打开。";
        Snd(L"ding.wav"); return;
    }
    w.storeApp = app;
    w.storeProg = 0;
    w.storeMsg = L"正在下载“" + STORE_APPS[app].name + L"”（" + STORE_APPS[app].size + L"）…";
    Snd(L"click.wav");
}


static Hover HitTest(int x, int y) {
    Hover h{ 0,-1,-1 };
    if (g_shutting || g_boot) return h;
    if (g_welcome) {
        if (InRect(x, y, WelcomeTileRect())) { h.kind = 20; h.a = 0; return h; }
        if (InRect(x, y, WelcomePowerRect())) { h.kind = 32; return h; }
        return h;
    }
    if (g_startOpen) {
        if (InRect(x, y, g_smRect)) return h;   // 由开始菜单专用逻辑处理
        return h;
    }
    // 任务栏优先
    if (y >= TaskbarRect().top) {
        if (InRect(x, y, g_rcStart)) { h.kind = 1; return h; }
        int qx = g_rcStart.right + P(8), qy = TaskbarRect().top + P(5);
        if (InRect(x, y, MkRect(qx, qy, P(22), P(22)))) { h.kind = 2; h.a = 0; return h; }
        if (InRect(x, y, MkRect(qx + P(24), qy, P(22), P(22)))) { h.kind = 2; h.a = 1; return h; }
        if (InRect(x, y, g_rcClock)) { h.kind = 5; return h; }
        if (InRect(x, y, g_rcTray)) { h.kind = 5; return h; }
        for (auto& pr : g_taskBtns) if (InRect(x, y, pr.second)) { h.kind = 4; h.a = pr.first; return h; }
        return h;
    }
    // 窗口（按 z 从上到下）
    std::vector<int> order;
    for (auto& w : g_wins) if (w.state != 1) order.push_back(w.id);
    std::sort(order.begin(), order.end(), [](int a, int b) {
        XpWindow* wa = FindWin(a); XpWindow* wb = FindWin(b);
        return (wa ? wa->z : 0) > (wb ? wb->z : 0);
    });
    for (int id : order) {
        XpWindow* w = FindWin(id);
        if (!w || !InRect(x, y, w->rc)) continue;
        // 缩放边框
        if (w->state == 0 && (w->app == APP_NOTEPAD || w->app == APP_EXPLORER)) {
            int bw = P(7);
            bool l = x < w->rc.left + bw, r = x >= w->rc.right - bw;
            bool t = y < w->rc.top + P(4), b = y >= w->rc.bottom - bw;
            int edge = 0;
            if (t && l) edge = 5; else if (t && r) edge = 6;
            else if (b && l) edge = 7; else if (b && r) edge = 8;
            else if (l) edge = 1; else if (r) edge = 2;
            else if (b) edge = 4;
            if (edge) { h.kind = 25; h.a = id; h.b = edge; return h; }
        }
        RECT br[3]; TitleButtonRects(*w, br);
        for (int i = 0; i < 3; ++i) if (InRect(x, y, br[i])) { h.kind = 6; h.a = id; h.b = i; return h; }
        RECT ca = ClientAreaRc(*w);
        if (y >= ca.top && y < ca.top + TitleH()) { h.kind = 26; h.a = id; return h; }
        int mi = MenuBarIndexAt(*w, x, y);
        if (mi >= 0) { h.kind = 7; h.a = id; h.b = mi; return h; }
        RECT cr = ContentRect(*w);
        if (!InRect(x, y, cr)) return h;
        switch (w->app) {
        case APP_NOTEPAD: {
            if (InRect(x, y, NotepadScrollRc(*w))) { h.kind = 12; h.a = id; return h; }
            h.kind = 22; h.a = id; return h;
        }
        case APP_EXPLORER: {
            ExLayout L = ExplorerLayout(*w);
            if (InRect(x, y, L.search)) { h.kind = 13; h.a = id; h.b = 0; return h; }
            if (InRect(x, y, L.folders)) { h.kind = 13; h.a = id; h.b = 1; return h; }
            if (InRect(x, y, L.addr)) { h.kind = 24; h.a = id; return h; }
            std::vector<ExGroup> groups = ExplorerGroups(*w);
            int flat = 0;
            for (auto& grp : groups) for (auto& it : grp.items) {
                if (InRect(x, y, it.rc)) { h.kind = 14; h.a = id; h.b = flat; return h; }
                ++flat;
            }
            h.kind = 21; h.a = id; return h;
        }
        case APP_MINES: {
            RECT fr = MinesFaceRc(*w);
            if (InRect(x, y, fr)) { h.kind = 16; h.a = id; h.b = 0; return h; }
            for (int r = 0; r < w->rows; ++r) for (int c = 0; c < w->cols; ++c) {
                if (InRect(x, y, MinesCellRc(*w, r, c))) { h.kind = 15; h.a = id; h.b = r * w->cols + c; return h; }
            }
            h.kind = 21; h.a = id; return h;
        }
        case APP_ABOUT:
            if (InRect(x, y, AboutOkRect(*w))) { h.kind = 17; h.a = id; h.b = 0; return h; }
            h.kind = 21; h.a = id; return h;
        case APP_RUN:
            for (int i = 0; i < 3; ++i) if (InRect(x, y, RunBtnRect(*w, i))) { h.kind = 17; h.a = id; h.b = i; return h; }
            if (y >= ContentRect(*w).top + P(62) && y < ContentRect(*w).top + P(86)) { h.kind = 23; h.a = id; return h; }
            h.kind = 21; h.a = id; return h;
        case APP_SHUTDOWN:
            for (int i = 0; i < 3; ++i) if (InRect(x, y, ShutdownCircleRect(*w, i))) { h.kind = 18; h.a = id; h.b = i; return h; }
            if (InRect(x, y, ShutdownCancelRect(*w))) { h.kind = 18; h.a = id; h.b = 3; return h; }
            h.kind = 21; h.a = id; return h;
        case APP_QQ:
            for (int i = 1; i <= QQ_FRIEND_COUNT; ++i) if (InRect(x, y, QQRowRect(*w, i))) { h.kind = 19; h.a = id; h.b = i; return h; }
            if (InRect(x, y, QQRowRect(*w, QQ_FRIEND_COUNT + 2))) { h.kind = 19; h.a = id; h.b = QQ_FRIEND_COUNT + 2; return h; }
            h.kind = 21; h.a = id; return h;
        case APP_QQCHAT:
            if (InRect(x, y, QQChatSendRect(*w))) { h.kind = 17; h.a = id; h.b = 0; return h; }
            if (InRect(x, y, QQChatCloseRect(*w))) { h.kind = 17; h.a = id; h.b = 1; return h; }
            if (InRect(x, y, QQChatInputRect(*w))) { h.kind = 23; h.a = id; return h; }
            h.kind = 21; h.a = id; return h;
        case APP_QQLOGIN:
            for (int i = 0; i < 4; ++i) if (InRect(x, y, QQLoginBtnRect(*w, i))) { h.kind = 17; h.a = id; h.b = i; return h; }
            for (int i = 0; i < 3; ++i) if (InRect(x, y, QLTabRect(*w, i))) { h.kind = 29; h.a = id; h.b = i; return h; }
            if (InRect(x, y, QQLoginNumRect(*w))) { h.kind = 27; h.a = id; return h; }
            if (InRect(x, y, QQLoginPassRect(*w))) { h.kind = 28; h.a = id; return h; }
            h.kind = 21; h.a = id; return h;
        case APP_IE: {
            RECT pg = EdgePageRect(*w);
            if (w->ieFlash) {
                RECT d = MkRect(pg.left + (pg.right - pg.left - P(360)) / 2, pg.top + P(120), P(360), P(140));
                if (InRect(x, y, MkRect(d.right - P(190), d.bottom - P(36), P(80), P(24))) ||
                    InRect(x, y, MkRect(d.right - P(100), d.bottom - P(36), P(80), P(24))) ||
                    InRect(x, y, d)) { h.kind = 45; h.a = id; return h; }
            }
            if (InRect(x, y, EdgeAddressRect(*w))) { h.kind = 33; h.a = id; return h; }
            for (int i = 0; i < 4; ++i) if (InRect(x, y, EdgeBtnRect(*w, i))) { h.kind = 34; h.a = id; h.b = i; return h; }
            if (InRect(x, y, EdgeGoRect(*w))) { h.kind = 34; h.a = id; h.b = 4; return h; }
            if (InRect(x, y, EdgeNewTabRect(*w))) { h.kind = 47; h.a = id; return h; }
            for (int i = 0; i < 4; ++i) if (InRect(x, y, EdgeCmdBtnRect(*w, i))) { h.kind = 48; h.a = id; h.b = i; return h; }
            if (w->ieKind == 0) {
                if (InRect(x, y, IEHomeHaoRect(*w))) { h.kind = 49; h.a = id; h.b = 100; return h; }
                for (int i = 0; i < IE7_NAV_COUNT; ++i) if (InRect(x, y, IEHomeNavRect(*w, i))) { h.kind = 49; h.a = id; h.b = i; return h; }
                for (int i = 0; i < 3; ++i) if (InRect(x, y, IEHomeTopLinkRect(*w, i))) { h.kind = 49; h.a = id; h.b = 200 + i; return h; }
                for (int i = 0; i < IE7_PILL_COUNT; ++i) if (InRect(x, y, IEHomePillRect(*w, i))) { h.kind = 50; h.a = id; h.b = i; return h; }
            } else if (w->ieKind == 8) {
                for (int i = 0; i < EdgeQuickCount(*w); ++i) if (InRect(x, y, EdgeQuickRect(*w, i))) { h.kind = 35; h.a = id; h.b = i; return h; }
            } else if (w->ieKind == 1 || w->ieKind == 4) {
                RECT bar = MkRect(pg.left, pg.top, pg.right - pg.left, P(34));
                if (InRect(x, y, MkRect(bar.right - P(88), bar.top + P(12), P(70), P(22)))) { h.kind = 41; h.a = id; return h; }
                if (w->ieKind == 1) {
                    RECT box = MkRect(pg.left + P(12), pg.top + P(76), pg.right - pg.left - P(260), pg.bottom - pg.top - P(112));
                    for (int i = 0; i < 6; ++i)
                        if (InRect(x, y, MkRect(box.left + P(6), box.top + P(30) + i * P(34), box.right - box.left - P(12), P(30)))) { h.kind = 42; h.a = id; h.b = i; return h; }
                }
            }
            h.kind = 39; h.a = id; return h;
        }
        case APP_STORE:
            for (int i = 0; i < 4; ++i) if (InRect(x, y, StoreCatRect(*w, i))) { h.kind = 36; h.a = id; h.b = i; return h; }
            for (int k = 0; k < StoreVisibleCount(*w); ++k) {
                RECT cr = StoreCardRect(*w, k);
                if (InRect(x, y, cr)) {
                    RECT br = MkRect(cr.right - P(66), cr.bottom - P(30), P(56), P(22));
                    int app = StoreCardApp(k, w->storeCat);
                    if (app >= 0 && InRect(x, y, br)) { h.kind = 38; h.a = id; h.b = k; return h; }
                    h.kind = 37; h.a = id; h.b = k; return h;
                }
            }
            h.kind = 40; h.a = id; return h;
        case APP_DIALUP:
            if (w->bbState == 0) {
                if (InRect(x, y, BBUserRect(*w))) { h.kind = 27; h.a = id; return h; }
                if (InRect(x, y, BBPassRect(*w))) { h.kind = 28; h.a = id; return h; }
            }
            for (int i = 0; i < 3; ++i) if (InRect(x, y, BBBtnRect(*w, i))) { h.kind = 17; h.a = id; h.b = i; return h; }
            h.kind = 21; h.a = id; return h;
        case APP_PRODUCT: {
            h.kind = 17; h.a = id; h.b = 10;      // 10 = 画面区，其余见下
            RECT c = ContentRect(*w);
            int app = w->prod;
            if (app == 3 || app == 5) {
                if (InRect(x, y, MkRect(c.right - P(120), c.bottom - P(34), P(104), P(26)))) h.b = 0;
            } else if (app == 11) {
                if (InRect(x, y, MkRect(c.left + P(12), c.bottom - P(36), P(104), P(26)))) h.b = 0;
            } else if (app == 12) {
                if (InRect(x, y, MkRect(c.left + P(12), c.bottom - P(32), P(88), P(26)))) h.b = 0;
                else for (int i = 0; i < 3; ++i)
                    if (InRect(x, y, MkRect(c.left, c.top + P(56) + i * P(24), c.right - c.left, P(24)))) h.b = 40 + i;
            } else if (app == 7 || app == 15) {
                if (InRect(x, y, MkRect(c.left + P(10), c.bottom - P(32), P(96), P(26)))) h.b = 0;
                else for (int i = 0; i < 6; ++i)
                    if (InRect(x, y, MkRect(c.left + P(10), c.top + P(34) + P(3) + i * P(26), P(420), P(26)))) h.b = 20 + i;
            } else if (app == 8 || app == 9 || app == 10) {
                for (int i = 0; i < 4; ++i)
                    if (InRect(x, y, MkRect(c.left + P(12) + i * P(74), c.bottom - P(32), P(68), P(24)))) h.b = i;
                int ly = c.top + P(34);
                int lx = (app == 10) ? c.left + P(12) : c.left + P(232);
                for (int i = 0; i < PROD_SONG_COUNT; ++i)
                    if (InRect(x, y, MkRect(lx, ly + P(3) + i * P(17), P(200), P(17)))) h.b = 30 + i;
            }
            return h;
        }
        }
        h.kind = 21; h.a = id; return h;
    }
    // 桌面图标（“显示桌面图标”关掉之后就没得点了）
    if (!g_deskIconsHidden) {
        for (int i = 0; i < DESK_ICON_COUNT; ++i)
            if (InRect(x, y, DeskIconRect(i))) { h.kind = 3; h.a = i; return h; }
        for (int k = 0; k < (int)g_deskApps.size(); ++k)
            if (InRect(x, y, DeskExtraRect(k))) { h.kind = 43; h.a = k; return h; }
    }
    return h;
}

static bool SameHover(const Hover& a, const Hover& b) { return a.kind == b.kind && a.a == b.a && a.b == b.b; }

static void UpdateHover(int x, int y) {
    g_mx = x; g_my = y;
    if (g_menuOpen) {
        g_menuHover = -1; g_menuSubHover = -1;
        RECT sr = SubMenuRect();
        std::vector<MItem> sub = SubItems();
        int hitSub = -1;
        if (g_menuSub >= 0 && InRect(x, y, sr)) {
            int cy = sr.top + P(3);
            for (int i = 0; i < (int)sub.size(); ++i) {
                int ih = sub[i].sep ? P(9) : MenuItemH();
                if (y >= cy && y < cy + ih) { if (!sub[i].sep && !sub[i].disabled) hitSub = i; break; }
                cy += ih;
            }
        }
        if (hitSub >= 0) { g_menuSubHover = hitSub; g_menuHover = g_menuSub; }
        else if (InRect(x, y, MkRect(g_menuX, g_menuY, g_menuW, PopupMenuHeight(g_menuItems)))) {
            int cy = g_menuY + P(3);
            for (int i = 0; i < (int)g_menuItems.size(); ++i) {
                int ih = g_menuItems[i].sep ? P(9) : MenuItemH();
                if (y >= cy && y < cy + ih) {
                    if (!g_menuItems[i].sep && !g_menuItems[i].disabled) {
                        g_menuHover = i;
                        g_menuSub = g_menuItems[i].sub.empty() ? -1 : i;
                    }
                    break;
                }
                cy += ih;
            }
        } else {
            g_menuSub = -1;
        }
    } else if (g_startOpen) {
        g_smHover = -1;
        // 所有程序面板
        RECT panel = AllProgramsPanelRc();
        if (g_smSubOpen && InRect(x, y, panel)) {
            for (int i = 0; i < ALL_PROG_COUNT; ++i)
                if (InRect(x, y, AllProgramsItemRc(i))) { g_smHover = ALL_PROG_ITEMS[i].id; g_smSub = ALL_PROG_ITEMS[i].id; }
        } else {
            g_smSub = -1;
            RECT lp = SMLeftPaneRc();
            if (InRect(x, y, lp)) {
                for (int i = 0; i < SM_LEFT_COUNT - 1; ++i)
                    if (InRect(x, y, SMLeftItemRc(i))) { g_smHover = SM_LEFT_ITEMS[i].id; }
                if (InRect(x, y, AllProgramsHitRc())) g_smHover = 7;
                if (InRect(x, y, SMAllProgramsRc())) g_smHover = 7;
            }
            RECT rp = SMRightPaneRc();
            if (InRect(x, y, rp)) {
                for (int i = 0; i < SM_RIGHT_COUNT; ++i)
                    if (InRect(x, y, SMRightItemRc(i))) { g_smHover = SM_RIGHT_ITEMS[i].id; }
            }
            if (InRect(x, y, SMLogoffRc())) g_smHover = 30;
            if (InRect(x, y, SMPowerRc())) g_smHover = 31;
            if (g_smHover == 7) g_smSubOpen = 1;
        }
        // 注意：鼠标移出开始菜单不自动收起（与真实 XP 一致，只有点击别处才关闭）
        g_hover = Hover{ 0,-1,-1 };
        InvalidateAll();
        return;
    }
    Hover h = HitTest(x, y);
    if (!SameHover(h, g_hover)) {
        g_hoverOld = g_hover;
        g_hover = h;
        InvalidateAll();
    } else {
        g_hover = h;
    }
}

// ================= 输入辅助 =================
static void NotepadClampCaret(XpWindow& w) { w.caret = ClampI(w.caret, 0, (int)w.text.size()); }
static void NotepadEnsureVisible(XpWindow& w) {
    std::vector<std::pair<int, int>> lines = NotepadVisualLines(w);
    int visible = (std::max)(1, (int)((NotepadEditRect(w).bottom - NotepadEditRect(w).top - P(2)) / MonoLineH()));
    int line = 0;
    for (int i = 0; i < (int)lines.size(); ++i) if (w.caret >= lines[i].first && w.caret <= lines[i].second) { line = i; break; }
    if (line < w.scroll) w.scroll = line;
    if (line >= w.scroll + visible) w.scroll = line - visible + 1;
    if (w.scroll < 0) w.scroll = 0;
}
// ---- 记事本选区 / 剪贴板 / 撤销 ----
static bool NpHasSel(const XpWindow& w) { return w.selStart >= 0 && w.selStart != w.selEnd; }
static int  NpSelLo(const XpWindow& w) { return w.selStart < 0 ? -1 : (std::min)(w.selStart, w.selEnd); }
static int  NpSelHi(const XpWindow& w) { return w.selStart < 0 ? -1 : (std::max)(w.selStart, w.selEnd); }
static void NpClearSel(XpWindow& w) { w.selStart = -1; w.selEnd = -1; }
static void NotepadUndoPush(XpWindow& w) {
    w.undoText = w.text;
    w.undoCaret = w.caret;
}
static void CopyToClipboard(const std::wstring& s) {
    if (!OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t));
    if (h) {
        void* p = GlobalLock(h);
        if (p) {
            memcpy(p, s.c_str(), (s.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(h);
            SetClipboardData(CF_UNICODETEXT, h);
        }
    }
    CloseClipboard();
}
static std::wstring PasteFromClipboard() {
    std::wstring out;
    if (!OpenClipboard(g_hwnd)) return out;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* p = (const wchar_t*)GlobalLock(h);
        if (p) { out = p; GlobalUnlock(h); }
    }
    CloseClipboard();
    return out;
}
static void NotepadDeleteSel(XpWindow& w) {
    if (!NpHasSel(w)) return;
    NotepadUndoPush(w);
    int a = NpSelLo(w), b = NpSelHi(w);
    w.text.erase(a, b - a);
    w.caret = a;
    NpClearSel(w);
    NotepadEnsureVisible(w);
}
static void NotepadSelectAll(XpWindow& w) {
    w.selStart = 0;
    w.selEnd = (int)w.text.size();
    w.caret = (int)w.text.size();
}
static void NotepadCopy(XpWindow& w, bool cut) {
    if (!NpHasSel(w)) return;
    int a = NpSelLo(w), b = NpSelHi(w);
    CopyToClipboard(w.text.substr(a, b - a));
    if (cut) {
        NotepadUndoPush(w);
        w.text.erase(a, b - a);
        w.caret = a;
        NpClearSel(w);
        NotepadEnsureVisible(w);
    }
}
static void NotepadPaste(XpWindow& w) {
    std::wstring s = PasteFromClipboard();
    if (s.empty()) return;
    NotepadUndoPush(w);
    if (NpHasSel(w)) {
        int a = NpSelLo(w), b = NpSelHi(w);
        w.text.erase(a, b - a);
        w.caret = a;
        NpClearSel(w);
    }
    std::wstring t;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\r') {
            if (i + 1 < s.size() && s[i + 1] == L'\n') continue;
            t += L'\n';
        } else if (s[i] == L'\n') {
            t += L'\n';
        } else if (s[i] == L'\t') {
            t += L'\t';
        } else if (s[i] >= 32) {
            t += s[i];
        }
    }
    w.text.insert(w.caret, t);
    w.caret += (int)t.size();
    NotepadEnsureVisible(w);
    g_caretOn = true; g_lastCaret = GetTickCount();
}
static void NotepadInsert(XpWindow& w, const std::wstring& s) {
    NotepadUndoPush(w);
    if (NpHasSel(w)) {
        int a = NpSelLo(w), b = NpSelHi(w);
        w.text.erase(a, b - a);
        w.caret = a;
        NpClearSel(w);
    }
    w.text.insert(w.caret, s);
    w.caret += (int)s.size();
    NotepadEnsureVisible(w);
    g_caretOn = true; g_lastCaret = GetTickCount();
}
static void NotepadKey(XpWindow& w, WPARAM vk) {
    if ((vk == VK_BACK || vk == VK_DELETE) && NpHasSel(w)) {
        NotepadDeleteSel(w);
        return;
    }
    std::vector<std::pair<int, int>> lines = NotepadVisualLines(w);
    auto locate = [&](int& line, int& col) {
        for (int i = 0; i < (int)lines.size(); ++i)
            if (w.caret >= lines[i].first && w.caret <= lines[i].second) { line = i; col = w.caret - lines[i].first; return; }
        line = (int)lines.size() - 1; col = lines.back().second - lines.back().first;
    };
    int line = 0, col = 0;
    locate(line, col);
    switch (vk) {
    case VK_BACK:
        if (w.caret > 0) { w.text.erase(w.caret - 1, 1); --w.caret; }
        break;
    case VK_DELETE:
        if (w.caret < (int)w.text.size()) w.text.erase(w.caret, 1);
        break;
    case VK_LEFT: if (w.caret > 0) --w.caret; break;
    case VK_RIGHT: if (w.caret < (int)w.text.size()) ++w.caret; break;
    case VK_UP:
        if (line > 0) w.caret = (std::min)(lines[line - 1].second, lines[line - 1].first + col);
        break;
    case VK_DOWN:
        if (line + 1 < (int)lines.size()) w.caret = (std::min)(lines[line + 1].second, lines[line + 1].first + col);
        break;
    case VK_HOME: w.caret = lines[line].first; break;
    case VK_END: w.caret = lines[line].second; break;
    }
    NotepadClampCaret(w);
    NotepadEnsureVisible(w);
    g_caretOn = true; g_lastCaret = GetTickCount();
}
static void RunExecute(XpWindow& w) {
    std::wstring s = w.input;
    std::wstring low;
    for (auto c : s) low += towlower(c);
    while (!low.empty() && low.front() == L' ') low.erase(low.begin());
    while (!low.empty() && low.back() == L' ') low.pop_back();
    if (low.empty()) return;
    CloseWin(w.id);
    if (low == L"notepad" || low.find(L"记事本") != std::wstring::npos) OpenApp(APP_NOTEPAD);
    else if (low == L"mines" || low == L"winmine" || low.find(L"扫雷") != std::wstring::npos) OpenApp(APP_MINES);
    else if (low == L"explorer" || low.find(L"资源管理器") != std::wstring::npos) OpenApp(APP_EXPLORER, L"我的电脑");
    else if (low == L"winver" || low.find(L"关于") != std::wstring::npos) OpenApp(APP_ABOUT);
    else if (low == L"cmd" || low == L"command" || low.find(L"命令提示符") != std::wstring::npos) OpenApp(APP_CONSOLE);
    else if (low == L"powershell" || low == L"ps" || low == L"pwsh") OpenApp(APP_POWERSHELL);
    else if (low == L"qq" || low.find(L"qq2004") != std::wstring::npos) OpenApp(APP_QQ);
    else if (low.find(L"control") != std::wstring::npos || low.find(L"控制面板") != std::wstring::npos) OpenApp(APP_EXPLORER, L"控制面板");
    else {
        Snd(L"error.wav");
        MessageBeep(MB_ICONERROR);
        OpenApp(APP_EXPLORER, L"我的电脑");
    }
}

static void MinesRestartFace(XpWindow& w) { StartMines(w); }

static void ClickWindowButton(XpWindow* w, int btn) {
    Snd(L"click.wav");
    if (btn == 0) { w->state = 1; if (g_active == w->id) { g_active = 0; int bz = -1; for (auto& o : g_wins) if (o.state != 1 && o.z > bz) { bz = o.z; g_active = o.id; } } }
    else if (btn == 1) {
        if (w->state == 2) { w->state = 0; w->rc = w->rcNormal; }
        else { w->state = 2; w->rcNormal = w->rc; w->rc = MkRect(0, 0, g_W, g_H - TaskbarH()); }
    } else CloseWin(w->id);
    InvalidateAll();
}

static void HandleLeftDown(int x, int y) {
    if (g_shutting || g_boot) return;
    if (g_welcome) {
        Hover h = HitTest(x, y);
        if (h.kind == 20) {
            g_welcome = 0;
            ShowExitTip();
            Snd(L"startup.wav");
            InvalidateAll();
        } else if (h.kind == 32) {
            g_welcome = 0;
            Snd(L"click.wav");
            OpenApp(APP_SHUTDOWN);
        }
        return;
    }
    // 弹出菜单
    if (g_menuOpen) {
        RECT sr = SubMenuRect();
        std::vector<MItem> sub = SubItems();
        if (g_menuSub >= 0 && InRect(x, y, sr)) {
            for (int i = 0; i < (int)sub.size(); ++i) {
                if (InRect(x, y, SubItemRect(i))) {
                    if (sub[i].sep || sub[i].disabled) return;
                    auto fn = sub[i].act;
                    DoMenuCommand(fn);
                    return;
                }
            }
        }
        RECT mr = MkRect(g_menuX, g_menuY, g_menuW, PopupMenuHeight(g_menuItems));
        if (InRect(x, y, mr)) {
            for (int i = 0; i < (int)g_menuItems.size(); ++i) {
                if (InRect(x, y, PopupItemRect(i))) {
                    if (g_menuItems[i].sep || g_menuItems[i].disabled) return;
                    auto fn = g_menuItems[i].act;
                    DoMenuCommand(fn);
                    return;
                }
            }
        }
        CloseMenu();
        InvalidateAll();
        return;
    }
    // 开始菜单
    if (g_startOpen) {
        RECT panel = AllProgramsPanelRc();
        if (g_smSubOpen && InRect(x, y, panel)) {
            for (int i = 0; i < ALL_PROG_COUNT; ++i) {
                if (InRect(x, y, AllProgramsItemRc(i))) {
                    g_startOpen = false; g_smSubOpen = 0; g_smHover = -1;
                    StartMenuCommand(ALL_PROG_ITEMS[i].id);
                    InvalidateAll();
                    return;
                }
            }
        }
        if (InRect(x, y, g_smRect)) {
            for (int i = 0; i < SM_LEFT_COUNT - 1; ++i)
                if (InRect(x, y, SMLeftItemRc(i))) { g_startOpen = false; g_smHover = -1; StartMenuCommand(SM_LEFT_ITEMS[i].id); InvalidateAll(); return; }
            if (InRect(x, y, AllProgramsHitRc()) || InRect(x, y, SMAllProgramsRc())) {
                g_smSubOpen = 1; InvalidateAll(); return;
            }
            for (int i = 0; i < SM_RIGHT_COUNT; ++i)
                if (InRect(x, y, SMRightItemRc(i))) { g_startOpen = false; g_smHover = -1; StartMenuCommand(SM_RIGHT_ITEMS[i].id); InvalidateAll(); return; }
            if (InRect(x, y, SMLogoffRc())) { g_startOpen = false; g_smHover = -1; StartMenuCommand(30); InvalidateAll(); return; }
            if (InRect(x, y, SMPowerRc())) { g_startOpen = false; g_smHover = -1; StartMenuCommand(31); InvalidateAll(); return; }
            return;
        }
        g_startOpen = false; g_smHover = -1; g_smSubOpen = 0;
    }
    // 任务栏
    if (y >= TaskbarRect().top) {
        LayoutTaskbar();
        if (InRect(x, y, g_rcStart)) {
            g_startOpen = !g_startOpen;
            g_smHover = -1; g_smSubOpen = 0;
            
            InvalidateAll();
            return;
        }
        int qx = g_rcStart.right + P(8), qy = TaskbarRect().top + P(5);
        if (InRect(x, y, MkRect(qx, qy, P(22), P(22)))) { OpenApp(APP_EXPLORER, L"Internet Explorer"); return; }
        if (InRect(x, y, MkRect(qx + P(24), qy, P(22), P(22)))) {
            Snd(L"click.wav");
            for (auto& w : g_wins) w.state = 1;
            g_active = 0; InvalidateAll(); return;
        }
        for (auto& pr : g_taskBtns) {
            if (InRect(x, y, pr.second)) {
                XpWindow* w = FindWin(pr.first);
                if (!w) return;
                Snd(L"click.wav");
                if (g_active == w->id && w->state != 1) { w->state = 1; g_active = 0; }
                else { w->state = 0; ActivateWin(w->id); }
                InvalidateAll();
                return;
            }
        }
        return;
    }
    // 窗口
    Hover h = HitTest(x, y);
    if (h.kind == 6) {
        XpWindow* w = FindWin(h.a);
        if (w) { ActivateWin(w->id); ClickWindowButton(w, h.b); }
        return;
    }
    if (h.kind == 25) {
        XpWindow* w = FindWin(h.a);
        if (w) {
            ActivateWin(w->id);
            g_resizeEdge = h.b; g_resizeStartRc = w->rc; g_resizeStartPt = POINT{ x,y };
            SetCapture(g_hwnd); g_lbutton = true;
        }
        return;
    }
    if (h.kind == 26) {
        XpWindow* w = FindWin(h.a);
        if (w) {
            ActivateWin(w->id);
            g_dragWin = w->id;
            g_dragOff = POINT{ x - w->rc.left + P(2), y - w->rc.top };
            SetCapture(g_hwnd); g_lbutton = true;
            InvalidateAll();
        }
        return;
    }
    if (h.kind == 7) {
        XpWindow* w = FindWin(h.a);
        if (w) {
            ActivateWin(w->id);
            w->menuHover = h.b;
            std::vector<std::wstring> labs = MenuLabels(w->app);
            std::vector<int> widths = MenuWidths(*w);
            int mx = ClientAreaRc(*w).left + P(2);
            for (int i = 0; i < h.b; ++i) mx += widths[i];
            OpenMenu(BuildMenu(*w, h.b), mx, ClientAreaRc(*w).top + MenuBarH() - P(1), w->id);
        }
        return;
    }
    if (h.kind >= 12 && h.a > 0) {
        XpWindow* w = FindWin(h.a);
        if (w) ActivateWin(w->id);
        if ((h.kind == 27 || h.kind == 28) && w && w->app == APP_QQLOGIN) {
            w->qqField = (h.kind == 27) ? 0 : 1;
            w->qqErr.clear();
            g_caretOn = true; g_lastCaret = GetTickCount();
            InvalidateAll();
            return;
        }
        if ((h.kind == 27 || h.kind == 28) && w && w->app == APP_DIALUP) {
            w->bbField = (h.kind == 27) ? 0 : 1;
            w->bbErr.clear();
            g_caretOn = true; g_lastCaret = GetTickCount();
            InvalidateAll();
            return;
        }
        if (h.kind == 29 && w && w->app == APP_QQLOGIN) {
            w->qqTab = (h.b >= 0 && h.b <= 2) ? h.b : 0;
            w->qqField = 0;
            w->qqErr.clear();
            if (w->qqNum.empty()) w->qqNumCaret = 0;
            Snd(L"click.wav");
            g_caretOn = true; g_lastCaret = GetTickCount();
            InvalidateAll();
            return;
        }
        if (h.kind == 13 && w) {
            if (h.b == 0) OpenApp(APP_EXPLORER, L"搜索结果");
            else OpenApp(APP_EXPLORER, L"我的电脑");
            return;
        }
        if (h.kind == 14 && w) {
            std::vector<ExGroup> groups = ExplorerGroups(*w);
            int flat = 0;
            for (auto& grp : groups) for (auto& it : grp.items) {
                if (flat == h.b) {
                    if (it.target == L"C:" || it.target == L"A:" || it.target == L"D:") OpenApp(APP_EXPLORER, it.target);
                    else OpenApp(APP_EXPLORER, it.target);
                    return;
                }
                ++flat;
            }
        }
        if (h.kind == 15 && w) {
            int r = h.b / w->cols, c = h.b % w->cols;
            MinesClick(*w, r, c, false);
            InvalidateAll();
            return;
        }
        if (h.kind == 16 && w) { MinesRestartFace(*w); InvalidateAll(); return; }
        if (h.kind == 17 && w) {
            if (w->app == APP_ABOUT) CloseWin(w->id);
            else if (w->app == APP_RUN) {
                if (h.b == 0) RunExecute(*w);
                else if (h.b == 1) CloseWin(w->id);
                else OpenApp(APP_EXPLORER, L"我的电脑");
            } else if (w->app == APP_QQCHAT) {
                if (h.b == 0) QQSend(*w);
                else CloseWin(w->id);
            } else if (w->app == APP_QQLOGIN) {
                if (h.b == 1) QQLogin(*w);
                else if (h.b == 2) { Snd(L"click.wav"); CloseWin(w->id); }
                else { Snd(L"blip.wav"); }
            } else if (w->app == APP_DIALUP) {
                BBButton(*w, h.b);
            } else if (w->app == APP_PRODUCT) {
                ProductClick(*w, h.b, 0);
            }
            InvalidateAll();
            return;
        }
        if (h.kind == 19 && w && w->app == APP_QQ) {
            if (h.b >= 1 && h.b <= QQ_FRIEND_COUNT) QQStartChat(h.b - 1);
            else if (h.b == QQ_FRIEND_COUNT + 2) QQStartChat(QQ_STRANGER_IDX);
            InvalidateAll();
            return;
        }
        if ((h.kind == 33 || h.kind == 34 || h.kind == 35 || h.kind == 39 ||
             h.kind == 41 || h.kind == 42 || h.kind == 45 || h.kind == 47 ||
             h.kind == 48 || h.kind == 49 || h.kind == 50) && w && w->app == APP_IE) {
            auto goHome = [&]() {
                w->ieUrl = L"http://www.microsoft.com/windows/ie/default.mspx";
                w->ieSite = -1; w->ieKind = 0; w->ieStatus = L"完成";
                w->ieTabSel = 0;
                w->title = L"Internet Explorer 7: Home - Windows Internet Explorer";
            };
            if (h.kind == 45) { w->ieFlash = false; w->ieStatus = L"已取消安装 Flash 插件"; Snd(L"click.wav"); }
            else if (h.kind == 33) { w->ieUrlFocus = true; w->ieField = 0; w->ieCaret = (int)w->ieUrl.size(); }
            else if (h.kind == 34) {
                if (h.b == 0) {
                    if (w->ieKind == 0) { w->ieStatus = L"没有可以后退的页面"; Snd(L"click.wav"); }
                    else { goHome(); w->ieStatus = L"后退到 Internet Explorer 7 主页"; Snd(L"click.wav"); }
                }
                else if (h.b == 1) { w->ieStatus = L"没有可以前进的页面"; Snd(L"click.wav"); }
                else if (h.b == 2) {
                    w->ieStatus = L"正在刷新…";
                    if (w->ieKind == 1) w->ieFlash = true;
                    Snd(L"click.wav");
                }
                else if (h.b == 3) { w->ieStatus = L"已停止"; Snd(L"click.wav"); }
                else if (h.b == 4) IEGO(*w);
            }
            else if (h.kind == 47) {
                // 新建标签页 → 好123
                w->ieUrl = L"http://www.hao123.com"; w->ieSite = -1; w->ieKind = 8; w->ieTabSel = 1;
                w->ieStatus = L"好123 网址大全"; w->title = L"好123 网址大全 - Windows Internet Explorer";
                Snd(L"click.wav");
            }
            else if (h.kind == 48) {
                const wchar_t* msg[4] = { L"收藏中心：好123、华军软件园、天空软件站、猫扑、天涯社区",
                                          L"已添加到收藏夹（本机收藏夹里就这些）",
                                          L"页面：另存为 / 打印 / 查看源文件（未启用）",
                                          L"工具：弹出窗口阻止程序已开启 · 管理加载项" };
                w->ieStatus = msg[h.b < 0 || h.b > 3 ? 0 : h.b];
                Snd(L"click.wav");
            }
            else if (h.kind == 35) {
                if (!g_online) {
                    w->ieKind = 7; w->ieSite = -1; w->ieFlash = false;
                    w->ieStatus = L"无法显示该网页";
                    Snd(L"error.wav");
                    InvalidateAll();
                    return;
                }
                w->ieUrl = SITES[h.b].host;
                w->ieCaret = (int)w->ieUrl.size();
                w->ieSite = h.b; w->ieKind = 1;
                w->ieFlash = true;
                w->ieStatus = L"正在打开 " + std::wstring(SITES[h.b].title) + L" …";
                w->title = std::wstring(SITES[h.b].title) + L" - Windows Internet Explorer";
                Snd(L"open.wav");
            }
            else if (h.kind == 41) {
                goHome(); Snd(L"click.wav");
            }
            else if (h.kind == 49) {
                if (h.b == 100) {
                    w->ieUrl = L"http://www.hao123.com"; w->ieSite = -1; w->ieKind = 8; w->ieTabSel = 1;
                    w->ieStatus = L"好123 网址大全"; w->title = L"好123 网址大全 - Windows Internet Explorer";
                    Snd(L"open.wav");
                } else if (h.b >= 0 && h.b < IE7_NAV_COUNT) {
                    w->ieArticle = IE7_NAV[h.b];
                    w->ieBody = std::wstring(L"　　") + IE7_NAV[h.b] + L"\r\n\r\n"
                        L"　　Windows Internet Explorer 7 是微软在 2006 年底发布的新版浏览器。相比 IE6，它把菜单栏收进了“工具”按钮，把地址栏和搜索框并排放到最上面，"
                        L"并且第一次带来了标签式浏览、RSS 订阅、反钓鱼过滤和页面缩放。\r\n\r\n"
                        L"　　在 2005 年前后，多数人装机后第一次联网，用的还是 IE6——拨号、打开好123、再去华军软件园下一个软件，一晚上就这么过去了。\r\n\r\n"
                        L"　　这一页只是把当年的官方介绍页按原样摆了出来，点左上角的“好123”可以回到网址大全。";
                    w->ieKind = 9; w->ieStatus = L"完成"; w->ieTabSel = 0;
                    w->title = std::wstring(IE7_NAV[h.b]) + L" - Windows Internet Explorer";
                    Snd(L"click.wav");
                } else if (h.b >= 200 && h.b < 203) {
                    w->ieStatus = h.b == 200 ? L"下载 Internet Explorer 7（18.6 MB）…" :
                                   (h.b == 201 ? L"正在打开功能导览…" : L"正在打开“有哪些改变”…");
                    Snd(L"click.wav");
                }
            }
            else if (h.kind == 50) {
                static const wchar_t* pillBody[6] = {
                    L"新外观\r\n\r\n　　菜单栏不见了，取而代之的是一个“工具”按钮；地址栏加宽，搜索框直接放在右上角，想搜什么不用先开搜索引擎首页。\r\n　　标签栏默认收起来，用 Ctrl+Tab 切换。",
                    L"标签页\r\n\r\n　　IE7 终于支持标签式浏览：一个窗口里开多个网页，中键点链接就在新标签里打开。\r\n　　当年被人津津乐道的“快速标签”，可以把所有标签缩略图铺满一屏。",
                    L"打印\r\n\r\n　　IE7 会自动缩放网页以适应纸张宽度，不会再出现右侧被裁掉一截的情况。打印预览里还能直接调整页边距。",
                    L"RSS 源\r\n\r\n　　地址栏右边的橙色图标亮起来，说明这个站点提供了 RSS。点一下就能订阅，新文章直接进收藏中心。\r\n　　2005 年那阵子，博客和论坛都爱挂一个 RSS 小图标。",
                    L"搜索\r\n\r\n　　搜索框可以自己选搜索引擎：百度、Google、雅虎，装上哪个用哪个，不用再先打开搜索首页。",
                    L"安全\r\n\r\n　　反钓鱼过滤器会在你访问可疑站点时把地址栏变黄或变红；ActiveX 加载项可以单独禁用；还有跨域脚本防护。\r\n　　那个年代弹窗和流氓插件横行，这些功能确实救了很多人。"
                };
                int idx = (h.b < 0 || h.b > 5) ? 0 : h.b;
                w->ieArticle = IE7_PILLS[idx];
                w->ieBody = pillBody[idx];
                w->ieKind = 9; w->ieStatus = L"完成"; w->ieTabSel = 0;
                w->title = std::wstring(IE7_PILLS[idx]) + L" - Windows Internet Explorer";
                Snd(L"click.wav");
            }
            else if (h.kind == 42) {
                if (w->ieSite >= 0 && w->ieSite < SITE_COUNT && h.b >= 0 && h.b < 6) {
                    w->ieArticle = SITES[w->ieSite].items[h.b];
                    w->ieVisited.push_back(w->ieSite * 10 + h.b);
                    w->ieKind = 4;
                    w->ieStatus = L"打开：" + w->ieArticle;
                    Snd(L"click.wav");
                }
            }
            else if (h.kind == 39) {
                w->ieUrlFocus = false; w->ieField = 0;
                if (w->ieKind == 7) { Snd(L"click.wav"); OpenApp(APP_DIALUP); }
            }
            InvalidateAll();
            return;
        }
        if (h.kind == 43) {
            int k = h.a;
            if (k >= 0 && k < (int)g_deskApps.size()) {
                // 单击只是选中，双击才打开（真机就是这样）
                int idx = DESK_ICON_COUNT + k;
                bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                if (shift || ctrl) {
                    if (g_deskSel.count(idx)) g_deskSel.erase(idx); else g_deskSel.insert(idx);
                } else if (!g_deskSel.count(idx)) {
                    g_deskSel.clear();
                    g_deskSel.insert(idx);
                }
                g_deskDragArmed = true; g_deskDrag = false;
                g_deskDragStart = POINT{ x, y };
                g_deskDragOrig.clear();
                for (int i : g_deskSel) { RECT rr = DeskIconRect(i); g_deskDragOrig[i] = POINT{ rr.left, rr.top }; }
                SetCapture(g_hwnd); g_lbutton = true;
                Snd(L"click.wav");
                InvalidateAll();
            }
            return;
        }
        if ((h.kind == 36 || h.kind == 37 || h.kind == 38 || h.kind == 40) && w && w->app == APP_STORE) {
            if (h.kind == 36) { w->storeCat = h.b; w->storeSel = 0; Snd(L"click.wav"); }
            else if (h.kind == 37) { int a = StoreCardApp(h.b, w->storeCat); if (a >= 0) w->storeSel = a; Snd(L"click.wav"); }
            else if (h.kind == 38) { int a = StoreCardApp(h.b, w->storeCat); if (a >= 0) StoreInstall(*w, a); }
            InvalidateAll();
            return;
        }
        if (h.kind == 18 && w) {
            if (h.b == 3) CloseWin(w->id);
            else if (h.b == 2) CloseWin(w->id);
            else if (h.b == 1) {
                CloseWin(w->id);
                Snd(L"shutdown.wav");
                g_shutting = true; g_shutTick = GetTickCount();
            } else CloseWin(w->id); // 待机 = 关闭对话框
            InvalidateAll();
            return;
        }
        if (h.kind == 23 && w) {
            CloseMenu();
            InvalidateAll();
            return;
        }
        if (h.kind == 22 && w) {
            // 点击记事本定位光标
            RECT e = NotepadEditRect(*w);
            std::vector<std::pair<int, int>> lines = NotepadVisualLines(*w);
            int lh = MonoLineH(), cw = MonoCharW();
            int li = (y - e.top - P(1)) / lh + w->scroll;
            if (li >= 0 && li < (int)lines.size()) {
                int col = (x - e.left - P(2)) / cw;
                int en = lines[li].second - lines[li].first;
                w->caret = lines[li].first + ClampI(col, 0, en);
                g_caretOn = true; g_lastCaret = GetTickCount();
            }
            InvalidateAll();
            return;
        }
        if (w) InvalidateAll();
        return;
    }
    if (h.kind == 21 && h.a > 0) {
        ActivateWin(h.a);
        InvalidateAll();
        return;
    }
    if (h.kind == 3) {
        // 桌面图标：单击选中（Ctrl/Shift 多选），按住可拖走，双击打开（在 WM_LBUTTONDBLCLK 里）
        int idx = h.a;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (shift || ctrl) {
            if (g_deskSel.count(idx)) g_deskSel.erase(idx); else g_deskSel.insert(idx);
        } else if (!g_deskSel.count(idx)) {
            g_deskSel.clear();
            g_deskSel.insert(idx);
        }
        g_deskDragArmed = true; g_deskDrag = false;
        g_deskDragStart = POINT{ x, y };
        g_deskDragOrig.clear();
        for (int i : g_deskSel) { RECT rr = DeskIconRect(i); g_deskDragOrig[i] = POINT{ rr.left, rr.top }; }
        SetCapture(g_hwnd); g_lbutton = true;
        Snd(L"click.wav");
        InvalidateAll();
        return;
    }
    g_startOpen = false;
    CloseMenu();
    // 点空白处：先清掉选中（按着 Ctrl 就累加），然后开始拉框选
    bool ctrlKey = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (y < TaskbarRect().top) {
        if (!ctrlKey) g_deskSel.clear();
        g_deskMarquee = true;
        g_marqA = POINT{ x, y };
        g_marqB = POINT{ x, y };
        SetCapture(g_hwnd); g_lbutton = true;
    } else {
        g_deskSel.clear();
    }
    g_active = g_active;
    InvalidateAll();
}

static void HandleDoubleClick(int x, int y) {
    if (g_welcome || g_shutting || g_boot) return;
    Hover h = HitTest(x, y);
    if (h.kind == 26) {
        XpWindow* w = FindWin(h.a);
        if (w) {
            if (w->state == 2) { w->state = 0; w->rc = w->rcNormal; }
            else { w->state = 2; w->rcNormal = w->rc; w->rc = MkRect(0, 0, g_W, g_H - TaskbarH()); }
            InvalidateAll();
        }
        return;
    }
    if (h.kind == 14) {
        XpWindow* w = FindWin(h.a);
        if (w) {
            std::vector<ExGroup> groups = ExplorerGroups(*w);
            int flat = 0;
            for (auto& grp : groups) for (auto& it : grp.items) {
                if (flat == h.b) { OpenApp(APP_EXPLORER, it.target); return; }
                ++flat;
            }
        }
        return;
    }
    if (h.kind == 37) {
        XpWindow* w = FindWin(h.a);
        if (w && w->app == APP_STORE) {
            int a = StoreCardApp(h.b, w->storeCat);
            if (a >= 0) { w->storeSel = a; StoreInstall(*w, a); InvalidateAll(); }
        }
        return;
    }
    if (h.kind == 43) {
        int k = h.a;
        if (k >= 0 && k < (int)g_deskApps.size()) {
            Snd(L"open.wav");
            OpenProduct(g_deskApps[k]);
        }
        return;
    }
    if (h.kind == 3) {
        int idx = h.a;
        if (idx < 0 || idx >= DESK_ICON_COUNT) return;
        switch (DESK_ICONS[idx].action) {
        case 1: OpenApp(APP_EXPLORER, L"回收站"); break;
        case 2: OpenApp(APP_EXPLORER, L"我的电脑"); break;
        case 3: OpenApp(APP_EXPLORER, L"我的文档"); break;
        case 4: OpenApp(APP_EXPLORER, L"Internet Explorer"); break;
        case 5: OpenApp(APP_EXPLORER, L"网上邻居"); break;
        case 6: OpenApp(APP_QQLOGIN); break;
        case 7: OpenApp(APP_IE); break;
        case 8: OpenApp(APP_DIALUP); break;
        }
        return;
    }
}

// ================= 右键 =================
static void HandleRightDown(int x, int y) {
    if (g_welcome || g_shutting) return;
    // 正在拉框选时按右键：真机是把框收掉，不弹菜单
    if (g_deskMarquee) {
        g_deskMarquee = false; g_deskDragArmed = false;
        if (GetCapture() == g_hwnd) ReleaseCapture();
        g_lbutton = false;
        InvalidateAll();
        return;
    }
    if (g_menuOpen) { CloseMenu(); InvalidateAll(); return; }
    if (g_startOpen) { g_startOpen = false; g_smHover = -1; InvalidateAll(); return; }
    // 扫雷插旗
    Hover h = HitTest(x, y);
    if (h.kind == 15) {
        XpWindow* w = FindWin(h.a);
        if (w) {
            ActivateWin(w->id);
            int r = h.b / w->cols, c = h.b % w->cols;
            MinesClick(*w, r, c, true);
            InvalidateAll();
        }
        return;
    }
    // 桌面图标上右键：跟真机一样给一份文件菜单（打开 / 剪切 / 复制 / 删除 / 重命名 / 属性）
    if (h.kind == 3 || h.kind == 43) {
        int idx = (h.kind == 3) ? h.a : DESK_ICON_COUNT + h.a;
        if (!g_deskSel.count(idx)) {
            g_deskSel.clear();
            g_deskSel.insert(idx);
        }
        std::vector<MItem> m;
        MItem open = MI(L"打开"); open.bold = true;
        if (h.kind == 3) {
            int act = DESK_ICONS[h.a].action;
            open.act = [act]() {
                switch (act) {
                case 1: OpenApp(APP_EXPLORER, L"回收站"); break;
                case 2: OpenApp(APP_EXPLORER, L"我的电脑"); break;
                case 3: OpenApp(APP_EXPLORER, L"我的文档"); break;
                case 4: OpenApp(APP_EXPLORER, L"Internet Explorer"); break;
                case 5: OpenApp(APP_EXPLORER, L"网上邻居"); break;
                case 6: OpenApp(APP_QQLOGIN); break;
                case 7: OpenApp(APP_IE); break;
                case 8: OpenApp(APP_DIALUP); break;
                }
            };
        } else {
            int k = h.a;
            open.act = [k]() {
                if (k >= 0 && k < (int)g_deskApps.size()) OpenProduct(g_deskApps[k]);
            };
        }
        m.push_back(open);
        m.push_back(MISep());
        MItem cut = MIk(L"剪切", 'T'); cut.disabled = true; m.push_back(cut);
        MItem cp = MIk(L"复制", 'C'); cp.disabled = true; m.push_back(cp);
        MItem del = MIk(L"删除", 'D'); del.disabled = true; m.push_back(del);
        MItem ren = MIk(L"重命名", 'M'); ren.disabled = true; m.push_back(ren);
        m.push_back(MISep());
        MItem prop = MI(L"属性"); prop.disabled = true; m.push_back(prop);
        OpenMenu(m, x, y, 0);
        InvalidateAll();
        return;
    }
    if (y < TaskbarRect().top && h.kind == 0) {
        Snd(L"click.wav");
        // 没点中图标就右键：先取消选中，再弹桌面菜单
        g_deskSel.clear();
        std::vector<MItem> m;

        MItem arrange = MI(L"排列图标");
        {
            MItem byName = MI(L"名称");
            byName.act = []() { g_deskPos.clear(); g_autoArrange = true; InvalidateAll(); };
            MItem bySize = MI(L"大小");
            bySize.act = []() { g_deskPos.clear(); g_autoArrange = true; InvalidateAll(); };
            MItem byType = MI(L"类型");
            byType.act = []() { g_deskPos.clear(); g_autoArrange = true; InvalidateAll(); };
            MItem byDate = MI(L"修改时间");
            byDate.act = []() { g_deskPos.clear(); g_autoArrange = true; InvalidateAll(); };
            arrange.sub.push_back(byName);
            arrange.sub.push_back(bySize);
            arrange.sub.push_back(byType);
            arrange.sub.push_back(byDate);
            arrange.sub.push_back(MISep());
            MItem byGroup = MIk(L"按组排列", 'G');
            byGroup.disabled = true;
            arrange.sub.push_back(byGroup);
            MItem autoArr = MI(L"自动排列");
            autoArr.checked = g_autoArrange;
            autoArr.act = []() { g_autoArrange = !g_autoArrange; if (g_autoArrange) g_deskPos.clear(); InvalidateAll(); };
            arrange.sub.push_back(autoArr);
            MItem align = MIk(L"对齐到网格", 'L');
            align.checked = g_alignGrid;
            align.act = []() { g_alignGrid = !g_alignGrid; InvalidateAll(); };
            arrange.sub.push_back(align);
            arrange.sub.push_back(MISep());
            MItem showIcons = MI(L"显示桌面图标");
            showIcons.checked = !g_deskIconsHidden;
            showIcons.act = []() { g_deskIconsHidden = !g_deskIconsHidden; if (g_deskIconsHidden) g_deskSel.clear(); InvalidateAll(); };
            arrange.sub.push_back(showIcons);
        }
        m.push_back(arrange);

        MItem refresh = MIk(L"刷新", 'E');
        refresh.act = []() { g_deskSel.clear(); InvalidateAll(); };
        m.push_back(refresh);
        m.push_back(MISep());

        MItem paste = MI(L"粘贴"); paste.disabled = true; m.push_back(paste);
        MItem pasteLnk = MI(L"粘贴快捷方式"); pasteLnk.disabled = true; m.push_back(pasteLnk);
        MItem undoMove = MIk(L"撤销移动", 'U'); undoMove.disabled = true; m.push_back(undoMove);
        m.push_back(MISep());

        MItem newMenu = MIk(L"新建", 'W');
        {
            MItem nf = MI(L"文件夹"); nf.disabled = true; newMenu.sub.push_back(nf);
            MItem ns = MI(L"快捷方式"); ns.disabled = true; newMenu.sub.push_back(ns);
            newMenu.sub.push_back(MISep());
            MItem nt = MI(L"文本文档");
            nt.act = []() { OpenApp(APP_NOTEPAD, L"新建 文本文档.txt"); };
            newMenu.sub.push_back(nt);
        }
        m.push_back(newMenu);
        m.push_back(MISep());

        MItem prop = MI(L"属性");
        prop.act = []() { ShowAboutDialog(); };
        m.push_back(prop);

        OpenMenu(m, x, y, 0);
        return;
    }
    if (h.kind == 14) {
        XpWindow* w = FindWin(h.a);
        if (w) {
            std::vector<MItem> m;
            MItem open = MI(L"打开"); open.bold = true;
            open.act = [h, w]() {
                std::vector<ExGroup> groups = ExplorerGroups(*w);
                int flat = 0;
                for (auto& grp : groups) for (auto& it : grp.items) {
                    if (flat == h.b) { OpenApp(APP_EXPLORER, it.target); return; }
                    ++flat;
                }
            };
            m.push_back(open);
            MItem cp = MI(L"复制"); cp.disabled = true; m.push_back(cp);
            MItem del = MI(L"删除"); del.disabled = true; m.push_back(del);
            m.push_back(MISep());
            MItem prop = MI(L"属性"); prop.disabled = true; m.push_back(prop);
            OpenMenu(m, x, y, w->id);
        }
        return;
    }
    if (h.kind == 21 || h.kind == 22) {
        XpWindow* w = FindWin(h.a);
        if (w) {
            std::vector<MItem> m;
            MItem to = MI(L"剪切"); to.disabled = true; m.push_back(to);
            MItem cp = MI(L"复制"); cp.disabled = true; m.push_back(cp);
            MItem ps = MI(L"粘贴"); ps.disabled = true; m.push_back(ps);
            m.push_back(MISep());
            MItem sel = MI(L"全选"); sel.disabled = true; m.push_back(sel);
            OpenMenu(m, x, y, w->id);
        }
    }
}

// ================= 窗口尺寸 / 重绘 =================
static void EnsureBackbuffer() {
    if (g_memDC && g_memBmp) {
        BITMAP bm; GetObject(g_memBmp, sizeof(bm), &bm);
        if (bm.bmWidth == g_W && bm.bmHeight == g_H) return;
    }
    if (g_memDC) {
        if (g_oldBmp) SelectObject(g_memDC, g_oldBmp);
        DeleteDC(g_memDC); g_memDC = nullptr;
        if (g_memBmp) DeleteObject(g_memBmp); g_memBmp = nullptr;
    }
    HDC dc = GetDC(g_hwnd);
    g_memDC = CreateCompatibleDC(dc);
    g_memBmp = CreateCompatibleBitmap(dc, g_W, g_H);
    ReleaseDC(g_hwnd, dc);
    g_oldBmp = (HBITMAP)SelectObject(g_memDC, g_memBmp);
    SetBkMode(g_memDC, TRANSPARENT);
}
static void InvalidateAll() { if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE); }

static void Paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    EnsureBackbuffer();
    if (g_memDC) {
        Graphics g(g_memDC);
        DrawAll(g);
    }
    BitBlt(dc, 0, 0, g_W, g_H, g_memDC, 0, 0, SRCCOPY);
    EndPaint(hwnd, &ps);
}

// ================= 主窗口过程 =================
static void UpdateClock() {
    GetLocalTime(&g_st);
    g_clockStr = NowTimeStr();
    g_dateStr = DateStr();
}

// ================= 低级键盘钩子（只在本程序处于前台时拦截 Win 键组合） =================
static bool g_winHeld = false;
static LRESULT CALLBACK LowLevelKbProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode == HC_ACTION && g_hwnd && GetForegroundWindow() == g_hwnd) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        bool down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN);
        if (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) {
            g_winHeld = down;
            if (down) g_winUsed = false;
            PostMessage(g_hwnd, WM_APP + 1, 0, down ? 1 : 0);
            return 1;   // 吞掉，不让系统弹自己的开始菜单
        }
        if (g_winHeld) {
            int ch = (int)k->vkCode;
            bool combo = (ch == 'E' || ch == 'R' || ch == 'D' || ch == 'F' ||
                          ch == 'M' || ch == 'L' || ch == VK_PAUSE);
            if (combo) {
                if (down) { g_winUsed = true; PostMessage(g_hwnd, WM_APP + 2, (WPARAM)ch, 0); }
                return 1;   // 按下和抬起都吞掉
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wp, lp);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        // 保留默认 IME 上下文：这里不调用 ImmAssociateContext/ImmDisableIME，
        // 否则中文输入法会被整个屏蔽（WM_IME_CHAR 永远收不到）。
        // 安装键盘钩子（Win+E/R/D/F/M/L 才会有反应）
        g_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKbProc, GetModuleHandleW(nullptr), 0);
        return 0;
    case WM_IME_STARTCOMPOSITION: {
        // 把输入法的组合窗 / 候选窗放到当前文字光标处，不然会跑到屏幕左上角
        HIMC himc = ImmGetContext(hwnd);
        if (himc) {
            POINT cp{ g_imeX >= 0 ? g_imeX : g_mx, g_imeY >= 0 ? g_imeY : g_my };
            if (cp.x < 0) cp.x = 0;
            if (cp.y < 0) cp.y = 0;
            COMPOSITIONFORM cf{};
            cf.dwStyle = CFS_POINT;
            cf.ptCurrentPos = cp;
            ImmSetCompositionWindow(himc, &cf);
            CANDIDATEFORM cdf{};
            cdf.dwIndex = 0;
            cdf.dwStyle = CFS_CANDIDATEPOS;
            cdf.ptCurrentPos = cp;
            ImmSetCandidateWindow(himc, &cdf);
            ImmReleaseContext(hwnd, himc);
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    case WM_APP + 1: {                  // Win 键按下/抬起
        int isDown = (int)lp;
        if (!isDown && !g_winUsed) {
            g_startOpen = !g_startOpen;
            g_smHover = -1; g_smSubOpen = 0;
            InvalidateAll();
        }
        return 0;
    }
    case WM_APP + 2: {                  // Win + 字母
        switch ((int)wp) {
        case 'E': OpenApp(APP_EXPLORER, L"我的电脑"); break;
        case 'R': OpenApp(APP_RUN, L""); break;
        case 'D': case 'M':
            for (auto& w : g_wins) w.state = 1;
            g_active = 0; InvalidateAll(); break;
        case 'F': OpenApp(APP_EXPLORER, L"搜索结果"); break;
        case 'L': StartMenuCommand(30); break;       // 注销 -> 欢迎屏
        case VK_PAUSE: ShowAboutDialog(); break;      // Win+Pause/Break -> 系统属性
        }
        return 0;
    }
    case WM_PAINT:
        Paint(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        g_W = LOWORD(lp); g_H = HIWORD(lp);
        InvalidateAll();
        return 0;
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        // 桌面框选
        if (g_deskMarquee) {
            g_marqB = POINT{ x, y };
            InvalidateAll();
            return 0;
        }
        // 桌面图标拖动
        if (g_deskDragArmed && !g_deskDrag) {
            if (abs(x - g_deskDragStart.x) > P(3) || abs(y - g_deskDragStart.y) > P(3)) {
                g_deskDrag = true;
                if (g_autoArrange) {          // 手动拖的时候先把“自动排列”让开，否则拖了也白拖
                    g_autoArrange = false;
                    g_deskPos.clear();
                }
            }
        }
        if (g_deskDrag) {
            int dx = x - g_deskDragStart.x, dy = y - g_deskDragStart.y;
            int cw = P(76), chh = P(80);
            for (auto& pr : g_deskDragOrig) {
                int nx = pr.second.x + dx, ny = pr.second.y + dy;
                nx = ClampI(nx, 0, g_W - cw);
                ny = ClampI(ny, 0, TaskbarRect().top - chh);
                g_deskPos[pr.first] = POINT{ nx, ny };
            }
            InvalidateAll();
            return 0;
        }
        if (g_dragWin) {
            XpWindow* w = FindWin(g_dragWin);
            if (w) {
                int nx = x - g_dragOff.x + P(2);
                int ny = y - g_dragOff.y + BorderW();
                w->rc = MkRect(nx, ny, w->rc.right - w->rc.left, w->rc.bottom - w->rc.top);
                w->rcNormal = w->rc;
                InvalidateAll();
            }
            return 0;
        }
        if (g_resizeEdge) {
            XpWindow* w = ActiveWin();
            if (w) {
                int dx = x - g_resizeStartPt.x, dy = y - g_resizeStartPt.y;
                RECT r = g_resizeStartRc;
                int minW = (w->app == APP_EXPLORER) ? P(420) : P(280);
                int minH = (w->app == APP_EXPLORER) ? P(320) : P(220);
                if (g_resizeEdge == 1 || g_resizeEdge == 5 || g_resizeEdge == 7) r.left += dx;
                if (g_resizeEdge == 2 || g_resizeEdge == 6 || g_resizeEdge == 8) r.right += dx;
                if (g_resizeEdge == 5 || g_resizeEdge == 6) r.top += dy;
                if (g_resizeEdge == 4 || g_resizeEdge == 7 || g_resizeEdge == 8) r.bottom += dy;
                if (r.right - r.left < minW) { if (r.left != g_resizeStartRc.left) r.left = r.right - minW; else r.right = r.left + minW; }
                if (r.bottom - r.top < minH) { if (r.top != g_resizeStartRc.top) r.top = r.bottom - minH; else r.bottom = r.top + minH; }
                w->rc = r; w->rcNormal = r;
                InvalidateAll();
            }
            return 0;
        }
        UpdateHover(x, y);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        SetCapture(hwnd);
        g_lbutton = true;
        g_hover = HitTest(x, y);
        HandleLeftDown(x, y);
        InvalidateAll();
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        ReleaseCapture();
        g_lbutton = false;
        g_dragWin = 0;
        g_resizeEdge = 0;
        // 结束框选：把和框相交的图标都选上
        if (g_deskMarquee) {
            int l = (std::min)(g_marqA.x, g_marqB.x), t = (std::min)(g_marqA.y, g_marqB.y);
            int r2 = (std::max)(g_marqA.x, g_marqB.x), b2 = (std::max)(g_marqA.y, g_marqB.y);
            if (r2 - l > 3 || b2 - t > 3) {
                for (int i = 0; i < DESK_ICON_COUNT; ++i) {
                    RECT r = DeskIconRect(i);
                    if (r.right > l && r.left < r2 && r.bottom > t && r.top < b2) g_deskSel.insert(i);
                }
                for (int k = 0; k < (int)g_deskApps.size(); ++k) {
                    int idx = DESK_ICON_COUNT + k;
                    RECT r = DeskIconRect(idx);
                    if (r.right > l && r.left < r2 && r.bottom > t && r.top < b2) g_deskSel.insert(idx);
                }
                if (!g_deskSel.empty()) Snd(L"click.wav");
            }
            g_deskMarquee = false;
        }
        // 松开拖动的图标：开“对齐到网格”时吸一下格子，像真机那样
        if (g_deskDrag) {
            if (g_alignGrid) {
                int cw = P(76), chh = P(80);
                for (auto& pr : g_deskPos) {
                    if (!g_deskDragOrig.count(pr.first)) continue;
                    int cx = (pr.second.x - P(8) + cw / 2) / cw;
                    int cy = (pr.second.y - P(6) + chh / 2) / chh;
                    if (cx < 0) cx = 0;
                    if (cy < 0) cy = 0;
                    pr.second = POINT{ P(8) + cx * cw, P(6) + cy * chh };
                }
            }
            g_deskDrag = false;
        }
        g_deskDragArmed = false;
        if (!g_startOpen && !g_menuOpen) UpdateHover(x, y);
        InvalidateAll();
        return 0;
    }
    case WM_LBUTTONDBLCLK:
        HandleDoubleClick(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_RBUTTONDOWN:
        HandleRightDown(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_RBUTTONUP:
        return 0;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        XpWindow* w = nullptr;
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        for (auto& ww : g_wins) if (ww.state != 1 && InRect(pt.x, pt.y, ww.rc)) w = &ww;
        if (!w) w = ActiveWin();
        if (w && w->app == APP_NOTEPAD) {
            w->scroll -= (delta / WHEEL_DELTA) * 3;
            if (w->scroll < 0) w->scroll = 0;
            InvalidateAll();
        }
        return 0;
    }
    case WM_IME_CHAR:
    case WM_CHAR: {
        if (g_boot) return 0;
        wchar_t ch = (wchar_t)wp;
        XpWindow* w = ActiveWin();
        if (!w) return 0;
        if (w->app == APP_NOTEPAD) {
            if (ch == 8 || ch == 13 || ch >= 32) {
                if (ch == 8) NotepadKey(*w, VK_BACK);
                else if (ch == 13) NotepadInsert(*w, L"\n");
                else {
                    wchar_t s[2] = { ch, 0 };
                    NotepadInsert(*w, std::wstring(s));
                }
            }
        } else if (w->app == APP_RUN) {
            if (ch >= 32 && ch != 127) {
                wchar_t s[2] = { ch, 0 };
                w->input.insert(w->inputCaret, s);
                w->inputCaret += 1;
                g_caretOn = true; g_lastCaret = GetTickCount();
            }
        } else if (w->app == APP_CONSOLE || w->app == APP_POWERSHELL) {
            if (ch >= 32 && ch != 127) {
                ConsoleChar(*w, ch);
                g_caretOn = true; g_lastCaret = GetTickCount();
            }
        } else if (w->app == APP_IE) {
            if (ch >= 32 && ch != 127 && w->ieUrl.size() < 200) {
                w->ieUrlFocus = true;
                std::wstring s(1, ch);
                w->ieUrl.insert(w->ieCaret, s);
                w->ieCaret += 1;
                g_caretOn = true; g_lastCaret = GetTickCount();
            }
        } else if (w->app == APP_QQCHAT) {
            if (ch >= 32 && ch != 127 && w->chatInput.size() < 300) {
                std::wstring s(1, ch);
                w->chatInput.insert(w->chatSel, s);
                w->chatSel += 1;
                g_caretOn = true; g_lastCaret = GetTickCount();
            }
        } else if (w->app == APP_QQLOGIN) {
            if (ch >= 32 && ch != 127) {
                if (w->qqField == 0) {
                    bool ok = (w->qqTab == 2) ? true : (ch >= L'0' && ch <= L'9');
                    if (ok && w->qqNum.size() < 11) {
                        std::wstring s(1, ch);
                        w->qqNum.insert(w->qqNumCaret, s);
                        w->qqNumCaret += 1;
                    }
                } else {
                    if (w->qqPass.size() < 20) {
                        std::wstring s(1, ch);
                        w->qqPass.insert(w->qqPassCaret, s);
                        w->qqPassCaret += 1;
                    }
                }
                w->qqErr.clear();
                g_caretOn = true; g_lastCaret = GetTickCount();
            }
        } else if (w->app == APP_DIALUP) {
            if (ch >= 32 && ch != 127 && w->bbState == 0) {
                if (w->bbField == 0) {
                    if (w->bbUser.size() < 40) {
                        std::wstring s(1, ch);
                        w->bbUser.insert(w->bbUserCaret, s);
                        w->bbUserCaret += 1;
                    }
                } else if (w->bbField == 1) {
                    if (w->bbPass.size() < 32) {
                        std::wstring s(1, ch);
                        w->bbPass.insert(w->bbPassCaret, s);
                        w->bbPassCaret += 1;
                    }
                }
                w->bbErr.clear();
                g_caretOn = true; g_lastCaret = GetTickCount();
            }
        }
        InvalidateAll();
        return 0;
    }
    case WM_SYSKEYDOWN: {
        // 单独按 Alt：激活菜单栏（等同 F10）
        if (wp == VK_MENU) {
            XpWindow* aw = ActiveWin();
            if (aw && HasMenuBar(aw->app)) { OpenWinMenu(*aw, 0); return 0; }
            return 0;
        }
        // Alt+F4：关闭当前窗口；桌面上则弹出“关闭 Windows”
        if (wp == VK_F4) {
            XpWindow* w = ActiveWin();
            if (w) CloseWin(w->id);
            else StartMenuCommand(31);
            InvalidateAll();
            return 0;
        }
        // Alt+空格：窗口系统菜单（还原/移动/大小/最小化/最大化/关闭）
        if (wp == VK_SPACE) {
            XpWindow* w = ActiveWin();
            if (w) {
                int id = w->id;
                std::vector<MItem> m;
                m.push_back(MI(L"还原"));
                m.push_back(MI(L"移动"));
                m.push_back(MI(L"大小"));
                m.push_back(MI(L"最小化"));
                m.push_back(MI(L"最大化"));
                m.push_back(MISep());
                MItem cl = MI(L"关闭"); cl.bold = true;
                cl.act = [id]() { CloseWin(id); };
                m.push_back(cl);
                RECT ca = ClientAreaRc(*w);
                OpenMenu(m, ca.left + P(2), ca.top + P(2), w->id);
            }
            return 0;
        }
        // Alt+Tab：在窗口之间循环切换
        if (wp == VK_TAB) {
            if (g_wins.size() > 1) {
                int cur = g_active;
                int startIdx = 0;
                for (size_t i = 0; i < g_wins.size(); ++i) if (g_wins[i].id == cur) startIdx = (int)i;
                for (size_t k = 1; k <= g_wins.size(); ++k) {
                    int ni = (startIdx + (int)k) % (int)g_wins.size();
                    if (g_wins[ni].state != 1) { ActivateWin(g_wins[ni].id); break; }
                }
                InvalidateAll();
            }
            return 0;
        }
        // Alt+字母：打开菜单栏对应下拉菜单
        if (wp >= L'A' && wp <= L'Z') {
            XpWindow* w = ActiveWin();
            if (w && HasMenuBar(w->app)) {
                int idx = MenuAccelIndex(w->app, (int)wp);
                if (idx >= 0) { OpenWinMenu(*w, idx); return 0; }
            }
        }
        break;
    }
    case WM_KEYDOWN: {
        if (g_boot) return 0;
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        // Win 键：开关开始菜单
        if (wp == VK_LWIN || wp == VK_RWIN) {
            g_startOpen = !g_startOpen;
            g_smHover = -1; g_smSubOpen = 0;
            InvalidateAll();
            return 0;
        }
        // F1：帮助（这里直接弹“关于”）
        if (wp == VK_F1) { ShowAboutDialog(); return 0; }
        // F10：激活菜单栏；“Shift+F10”相当于右键菜单
        if (wp == VK_F10) {
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            if (shift) { HandleRightDown(g_mx, g_my); return 0; }
            XpWindow* aw = ActiveWin();
            if (aw && HasMenuBar(aw->app)) { OpenWinMenu(*aw, 0); return 0; }
            return 0;
        }
        if (wp == VK_ESCAPE && ctrl) {
            g_startOpen = !g_startOpen; g_smHover = -1; g_smSubOpen = 0;
            InvalidateAll();
            return 0;
        }
        if (wp == VK_ESCAPE) {
            if (g_menuOpen) { CloseMenu(); InvalidateAll(); return 0; }
            if (g_startOpen) { g_startOpen = false; g_smHover = -1; g_smSubOpen = 0; InvalidateAll(); return 0; }
            XpWindow* dlg = ActiveWin();
            if (dlg && (dlg->app == APP_RUN || dlg->app == APP_SHUTDOWN || dlg->app == APP_ABOUT)) {
                CloseWin(dlg->id); InvalidateAll(); return 0;
            }
            // 安全阀：没有别的可以关，Esc 直接退出整个模拟器
            // （全屏 + 置顶，必须有这个出口，否则陌生人进来出不去）
            // 例外：这几个窗口的 Esc 有本地含义（清空输入 / 关闭对话框），交给下面处理
            XpWindow* w0 = ActiveWin();
            bool escLocal = w0 && (w0->app == APP_IE || w0->app == APP_QQCHAT ||
                                   w0->app == APP_QQLOGIN || w0->app == APP_DIALUP);
            if (!escLocal) { DestroyWindow(g_hwnd); return 0; }
        }
        XpWindow* w = ActiveWin();
        if (!w) {
            if (wp == VK_F5) InvalidateAll();
            // 桌面上 Ctrl+A 全选图标，跟真机一致
            if (ctrl && wp == 'A' && !g_deskIconsHidden) {
                g_deskSel.clear();
                for (int i = 0; i < DESK_ICON_COUNT; ++i) g_deskSel.insert(i);
                for (int k = 0; k < (int)g_deskApps.size(); ++k) g_deskSel.insert(DESK_ICON_COUNT + k);
                InvalidateAll();
            }
            return 0;
        }
        if (w->app == APP_PRODUCT) {
            ProductKey(*w, wp);
            InvalidateAll();
            return 0;
        }
        if (w->app == APP_NOTEPAD) {
            bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            // Ctrl+A/C/X/V/Z/N：全选、复制、剪切、粘贴、撤销、新建
            if (ctrl) {
                bool handled = true;
                switch (wp) {
                case 'A': NotepadSelectAll(*w); break;
                case 'C': NotepadCopy(*w, false); break;
                case 'X': NotepadCopy(*w, true); break;
                case 'V': NotepadPaste(*w); break;
                case 'Z': {
                    std::wstring t = w->text; int c0 = w->caret;
                    w->text = w->undoText; w->caret = w->undoCaret;
                    w->undoText = t; w->undoCaret = c0;
                    NpClearSel(*w);
                    NotepadClampCaret(*w); NotepadEnsureVisible(*w);
                    break;
                }
                case 'N': w->text.clear(); w->caret = 0; w->scroll = 0; NpClearSel(*w); break;
                case 'S': break;   // 没有真实文件系统，保存不做实际写入
                default: handled = false; break;
                }
                if (handled) {
                    g_caretOn = true; g_lastCaret = GetTickCount();
                    InvalidateAll();
                    return 0;
                }
            }
            if (wp == VK_BACK || wp == VK_DELETE || wp == VK_LEFT || wp == VK_RIGHT ||
                wp == VK_UP || wp == VK_DOWN || wp == VK_HOME || wp == VK_END) {
                if (wp == VK_HOME && ctrl) { w->caret = 0; NpClearSel(*w); }
                else if (wp == VK_END && ctrl) { w->caret = (int)w->text.size(); NpClearSel(*w); }
                else if (shift) {
                    // Shift+方向键：从锚点扩展选区
                    if (w->selStart < 0) w->selStart = w->caret;
                    NotepadKey(*w, wp);
                    if (w->selStart >= 0) w->selEnd = w->caret;
                } else {
                    NpClearSel(*w);
                    NotepadKey(*w, wp);
                }
                NotepadClampCaret(*w);
                NotepadEnsureVisible(*w);
                g_caretOn = true; g_lastCaret = GetTickCount();
                InvalidateAll();
            }
            if (wp == VK_F5) {   // 记事本里 F5 = 插入当前时间/日期（和真 XP 一样）
                SYSTEMTIME st; GetLocalTime(&st);
                wchar_t buf[64];
                swprintf_s(buf, L"%d:%02d %d-%02d-%02d", st.wHour, st.wMinute, (int)st.wYear, (int)st.wMonth, (int)st.wDay);
                w->text.insert(w->caret, buf);
                w->caret += (int)wcslen(buf);
                NotepadClampCaret(*w); NotepadEnsureVisible(*w);
                InvalidateAll();
                return 0;
            }
        } else if (w->app == APP_RUN) {
            if (wp == VK_BACK) { if (w->inputCaret > 0) { w->input.erase(w->inputCaret - 1, 1); --w->inputCaret; } }
            else if (wp == VK_LEFT) { if (w->inputCaret > 0) --w->inputCaret; }
            else if (wp == VK_RIGHT) { if (w->inputCaret < (int)w->input.size()) ++w->inputCaret; }
            else if (wp == VK_RETURN) RunExecute(*w);
            else if (ctrl && wp == 'V') {
                std::wstring s = PasteFromClipboard();
                if (!s.empty()) { w->input.insert(w->inputCaret, s); w->inputCaret += (int)s.size(); }
            }
            InvalidateAll();
        } else if (w->app == APP_IE) {
            if (wp == VK_RETURN) IEGO(*w);
            else if (wp == VK_BACK) { if (w->ieCaret > 0) { w->ieUrl.erase(w->ieCaret - 1, 1); --w->ieCaret; } }
            else if (wp == VK_LEFT) { if (w->ieCaret > 0) --w->ieCaret; }
            else if (wp == VK_RIGHT) { if (w->ieCaret < (int)w->ieUrl.size()) ++w->ieCaret; }
            else if (wp == VK_DELETE) { if (w->ieCaret < (int)w->ieUrl.size()) w->ieUrl.erase(w->ieCaret, 1); }
            else if (wp == VK_ESCAPE) { w->ieUrlFocus = false; }
            else if (ctrl && wp == 'V') {
                std::wstring s = PasteFromClipboard();
                if (!s.empty()) { w->ieUrl.insert(w->ieCaret, s); w->ieCaret += (int)s.size(); }
            } else if (ctrl && wp == 'A') { w->ieUrl.clear(); w->ieCaret = 0; }
            g_caretOn = true; g_lastCaret = GetTickCount();
            InvalidateAll();
        } else if (w->app == APP_MINES) {
            if (wp == VK_F2) { StartMines(*w); InvalidateAll(); }
        } else if (w->app == APP_CONSOLE || w->app == APP_POWERSHELL) {
            ConsoleKey(*w, wp);
            g_caretOn = true; g_lastCaret = GetTickCount();
            InvalidateAll();
        } else if (w->app == APP_QQCHAT) {
            if (wp == VK_RETURN) QQSend(*w);
            else if (wp == VK_BACK) {
                if (w->chatSel > 0 && w->chatSel <= (int)w->chatInput.size()) {
                    w->chatInput.erase(w->chatSel - 1, 1);
                    --w->chatSel;
                }
            } else if (wp == VK_LEFT) { if (w->chatSel > 0) --w->chatSel; }
            else if (wp == VK_RIGHT) { if (w->chatSel < (int)w->chatInput.size()) ++w->chatSel; }
            else if (wp == VK_ESCAPE) { w->chatInput.clear(); w->chatSel = 0; }
            g_caretOn = true; g_lastCaret = GetTickCount();
            InvalidateAll();
        } else if (w->app == APP_QQLOGIN) {
            std::wstring* cur = (w->qqField == 0) ? &w->qqNum : &w->qqPass;
            int* cp = (w->qqField == 0) ? &w->qqNumCaret : &w->qqPassCaret;
            if (wp == VK_RETURN) QQLogin(*w);
            else if (wp == VK_TAB) {
                w->qqField = 1 - w->qqField;
                w->qqErr.clear();
            } else if (wp == VK_BACK) {
                if (*cp > 0) { cur->erase(*cp - 1, 1); --*cp; }
            } else if (wp == VK_LEFT) { if (*cp > 0) --*cp; }
            else if (wp == VK_RIGHT) { if (*cp < (int)cur->size()) ++*cp; }
            else if (wp == VK_ESCAPE) { CloseWin(w->id); }
            if (w->qqField == 0 && w->qqNumCaret > (int)w->qqNum.size()) w->qqNumCaret = (int)w->qqNum.size();
            if (w->qqField == 1 && w->qqPassCaret > (int)w->qqPass.size()) w->qqPassCaret = (int)w->qqPass.size();
            g_caretOn = true; g_lastCaret = GetTickCount();
            InvalidateAll();
        } else if (w->app == APP_DIALUP) {
            std::wstring* cur = (w->bbField == 0) ? &w->bbUser : &w->bbPass;
            int* cp = (w->bbField == 0) ? &w->bbUserCaret : &w->bbPassCaret;
            if (wp == VK_RETURN) BBButton(*w, 0);
            else if (wp == VK_TAB) { w->bbField = 1 - w->bbField; w->bbErr.clear(); }
            else if (wp == VK_BACK) { if (*cp > 0) { cur->erase(*cp - 1, 1); --*cp; } }
            else if (wp == VK_LEFT) { if (*cp > 0) --*cp; }
            else if (wp == VK_RIGHT) { if (*cp < (int)cur->size()) ++*cp; }
            else if (wp == VK_ESCAPE) { CloseWin(w->id); }
            if (w->bbUserCaret > (int)w->bbUser.size()) w->bbUserCaret = (int)w->bbUser.size();
            if (w->bbPassCaret > (int)w->bbPass.size()) w->bbPassCaret = (int)w->bbPass.size();
            g_caretOn = true; g_lastCaret = GetTickCount();
            InvalidateAll();
        }
        return 0;
    }
    case WM_TIMER: {
        if (wp == 4) {
            // 开机启动画面
            if (g_boot) {
                if (GetTickCount() - g_bootTick > 5200) {
                    g_boot = 0; g_welcome = 1;
                    Snd(L"logon.wav");
                    if (g_hwnd) KillTimer(g_hwnd, 4);
                }
                InvalidateAll();
            } else if (g_hwnd) {
                KillTimer(g_hwnd, 4);
            }
            return 0;
        }
        if (wp == 7) {
            // 退出提示条：只在这 6 秒内按 100ms 刷新，用完立刻停表
            if (!g_tipTick || GetTickCount() - g_tipTick > 7000) {
                g_tipTick = 0;
                if (g_hwnd) KillTimer(g_hwnd, 7);
            }
            InvalidateAll();
            return 0;
        }
        if (wp == 3) {
            // 宽带拨号进度
            DWORD now3 = GetTickCount();
            bool dialing = false;
            for (auto& ww : g_wins) {
                if (ww.app != APP_DIALUP || ww.bbState != 1) continue;
                dialing = true;
                if (now3 - (DWORD)ww.bbTick > 2600) {
                    ww.bbState = 2;
                    ww.bbTick = (int)now3;
                    ww.title = L"宽带连接 状态";
                    g_online = true;
                    g_onlineTick = now3;
                    Snd(L"logon.wav");
                    Balloon(L"宽带连接", L"现在已连接。速度 100.0 Mbps");
                }
            }
            if (!dialing && g_hwnd) KillTimer(g_hwnd, 3);
            InvalidateAll();
            return 0;
        }
        if (wp == 5) {
            bool any = false;
            for (auto& ww : g_wins) {
                if (ww.app != APP_PRODUCT) continue;
                any = true;
                ProductTick(ww);
            }
            if (!any) { if (g_hwnd) KillTimer(g_hwnd, 5); }
            InvalidateAll();
            return 0;
        }
        if (wp != 1) return 0;
        DWORD now = GetTickCount();
        // 调试/截图用：XPDIAL=1 自动拨号，XPIE=1 直接看没联网时的 IE
        {
            static DWORD t0 = now;
            static bool dialAuto = (GetEnvironmentVariableW(L"XPDIAL", nullptr, 0) > 0);
            static bool ieAuto = (GetEnvironmentVariableW(L"XPIE", nullptr, 0) > 0);
            if (dialAuto && now - t0 > 900) {
                dialAuto = false;
                OpenApp(APP_DIALUP);
                if (XpWindow* aw = ActiveWin()) if (aw->app == APP_DIALUP) BBButton(*aw, 0);
            }
            static bool prodAuto = (GetEnvironmentVariableW(L"XPPROD", nullptr, 0) > 0);
            if (prodAuto && now - t0 > 900 && !g_boot) {
                prodAuto = false;
                if (g_welcome) { g_welcome = 0; ShowExitTip(); Snd(L"startup.wav"); }
                wchar_t pv[16] = { 0 };
                int pn = 0;
                if (GetEnvironmentVariableW(L"XPPROD", pv, 16) > 0) pn = _wtoi(pv);
                OpenProduct(pn);
            }
            static bool qqAuto = (GetEnvironmentVariableW(L"XPQQ", nullptr, 0) > 0);
            if (qqAuto && now - t0 > 1200) {
                qqAuto = false;
                QQStartChat(0);
            }
            if (ieAuto && now - t0 > 900) {
                ieAuto = false;
                bool home = false;
                wchar_t ev[16] = { 0 };
                if (GetEnvironmentVariableW(L"XPIE", ev, 16) > 0 && (ev[0] == L'h' || ev[0] == L'H')) home = true;
                OpenApp(APP_IE);
                if (XpWindow* aw = ActiveWin()) if (aw->app == APP_IE && !home) { aw->ieKind = 7; aw->ieSite = -1; aw->ieStatus = L"无法显示该网页"; }
            }
            // 截图用：XPSTART=1 直接停在开始菜单
            static bool smAuto = (GetEnvironmentVariableW(L"XPSTART", nullptr, 0) > 0);
            if (smAuto && now - t0 > 1100 && !g_boot) {
                smAuto = false;
                if (g_welcome) { g_welcome = 0; ShowExitTip(); Snd(L"startup.wav"); }
                g_startOpen = true; g_smHover = -1; InvalidateAll();
            }
        }
        // 托盘气泡 6 秒后消失
        if (g_balloonTick && now - g_balloonTick > 6000) { g_balloonTick = 0; InvalidateAll(); }
        if (now - g_lastCaret >= 500) { g_lastCaret = now; g_caretOn = !g_caretOn; }
        UpdateClock();
        // 应用商店下载进度
        for (auto& ww : g_wins) {
            if (ww.app == APP_STORE && ww.storeProg >= 0) {
                ww.storeProg += 8;
                if (ww.storeProg >= 100) {
                    ww.storeProg = 100;
                    int app = ww.storeApp;
                    if (app < (int)g_storeInst.size()) g_storeInst[app] = 1;
                    // 只有占位器真的存在才往磁盘写安装包；否则不建空目录、不失败
                    std::wstring stub = g_exePath + L"\\SetupStub.exe";
                    std::wstring dst = g_exePath + L"\\软件下载\\" + STORE_APPS[app].name + L"_安装包.exe";
                    if (GetFileAttributesW(stub.c_str()) != INVALID_FILE_ATTRIBUTES) {
                        std::wstring dir = g_exePath + L"\\软件下载";
                        CreateDirectoryW(dir.c_str(), nullptr);
                        CopyFileW(stub.c_str(), dst.c_str(), FALSE);
                    }
                    ww.storeMsg = L"“" + STORE_APPS[app].name + L"” 安装完成，桌面上已经放好快捷方式了。";
                    bool dup = false;
                    for (auto& a : g_deskApps) if (a == app) dup = true;
                    if (!dup) { g_deskApps.push_back(app); g_deskPaths.push_back(dst); }
                    ww.storeProg = -1;
                    Snd(L"ding.wav");
                }
            }
            if (ww.app == APP_PRODUCT) ProductTick(ww);
        }
        // QQ：好友的回复排队到达
        for (auto& ww : g_wins) {
            if (ww.app != APP_QQCHAT) continue;
            while (!ww.qqOut.empty() && (int)now >= ww.qqOutAt[0]) {
                ww.chatLines.push_back(ww.qqName + L" " + NowHMS() + L": " + ww.qqOut[0]);
                ww.qqOut.erase(ww.qqOut.begin());
                ww.qqOutAt.erase(ww.qqOutAt.begin());
                Snd(L"qq_msg.wav");
            }
        }
        if (g_shutting && now - g_shutTick > 3000) { DestroyWindow(hwnd); return 0; }
        // 只在确实有动画时重绘整屏，桌面静止时由时钟跳到分钟才刷
        static std::wstring lastClock;
        if (g_welcome || g_boot || g_shutting || !g_wins.empty() || g_startOpen || g_menuOpen || g_balloonTick || g_clockStr != lastClock) {
            lastClock = g_clockStr;
            InvalidateAll();
        }
        return 0;
    }
    case WM_SETCURSOR: {
        if (LOWORD(lp) == HTCLIENT) {
            bool resizing = (g_hover.kind == 25) || g_resizeEdge;
            if (resizing) {
                int e = g_resizeEdge ? g_resizeEdge : g_hover.b;
                if (e == 1 || e == 2) SetCursor(LoadCursor(nullptr, IDC_SIZEWE));
                else if (e == 3 || e == 4) SetCursor(LoadCursor(nullptr, IDC_SIZENS));
                else if (e == 5 || e == 8) SetCursor(LoadCursor(nullptr, IDC_SIZENWSE));
                else SetCursor(LoadCursor(nullptr, IDC_SIZENESW));
            } else {
                SetCursor(LoadCursor(nullptr, IDC_ARROW));
            }
            return TRUE;
        }
        break;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g_kbHook) { UnhookWindowsHookEx(g_kbHook); g_kbHook = nullptr; }
        if (g_memDC) {
            if (g_oldBmp) SelectObject(g_memDC, g_oldBmp);
            DeleteDC(g_memDC); g_memDC = nullptr;
        }
        if (g_memBmp) { DeleteObject(g_memBmp); g_memBmp = nullptr; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

// ================= 入口 =================
static void ComputeScreen() {
    g_W = GetSystemMetrics(SM_CXSCREEN);
    g_H = GetSystemMetrics(SM_CYSCREEN);
    if (g_W < 640) g_W = 640;
    if (g_H < 480) g_H = 480;
    S = ClampF(g_H / 1080.0f, 0.80f, 1.45f);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    g_hInst = hInst;
    SetProcessDPIAware();
    srand((unsigned)GetTickCount());
    ComputeScreen();
    if (GetEnvironmentVariableW(L"XPSKIP", nullptr, 0)) { g_welcome = 0; g_boot = 0; }

    GdiplusStartupInput gsi;
    if (GdiplusStartup(&g_gdipToken, &gsi, nullptr) != Ok) return 1;
    InitFonts();

    GetModuleFileNameW(nullptr, g_exeDir, MAX_PATH);
    g_exePath = g_exeDir;
    size_t pos = g_exePath.find_last_of(L'\\');
    if (pos != std::wstring::npos) g_exePath = g_exePath.substr(0, pos);
    LoadAssets();
    g_storeInst.assign(STORE_COUNT, 0);
    UpdateClock();
    StartMenuRect();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));      // XP 旗标图标（资源 ID 1）
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
    wc.lpszClassName = L"XPDesktopSimulator";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, L"XPDesktopSimulator", L"Windows XP",
        WS_POPUP | WS_VISIBLE, 0, 0, g_W, g_H, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        GdiplusShutdown(g_gdipToken);
        return 1;
    }
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    SetTimer(hwnd, 1, 800, nullptr);
    if (g_boot) {
        g_bootTick = GetTickCount();
        SetTimer(hwnd, 4, 33, nullptr);      // 启动画面进度条
    }

    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    KillTimer(hwnd, 1);
    if (g_wall) { delete g_wall; g_wall = nullptr; }
    if (g_wallCache) { delete g_wallCache; g_wallCache = nullptr; }
    delete fUI; delete fUIB; delete fSmall; delete fTitle; delete fStart; delete fBig; delete fMono;
    GdiplusShutdown(g_gdipToken);
    return 0;
}





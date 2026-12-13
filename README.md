# Windows XP 桌面模拟器

> 用 C++ / Win32 手写的一个 Windows XP 桌面复刻程序。没有第三方依赖，一个 exe，双击就跑。

![桌面](screenshots/desktop.jpg)

从开机画面、欢迎屏、Luna 蓝主题桌面，到开始菜单、我的电脑、记事本、IE7、QQ2004、扫雷、宽带连接、控制面板、应用商店 —— 全都是用 GDI+ 现画的，不加载系统主题、不调用系统控件。

---

## 下载

| 方式 | 文件 | 说明 |
| --- | --- | --- |
| **安装版（推荐）** | [`XPDesktop-Setup-v1.3.exe`](../../releases/latest) | 单文件向导，自动识别 x86 / x64 / ARM64，四步装完，可选桌面 / 开始菜单快捷方式 |
| **绿色版 · 64 位** | [`XPDesktop-v1.3-x64.zip`](../../releases/latest) | Intel / AMD 全系，解压后双击 `XPDesktop.exe` |
| **绿色版 · 32 位** | [`XPDesktop-v1.3-x86.zip`](../../releases/latest) | 32 位系统或老旧机器，也能在 64 位上跑 |
| **绿色版 · ARM64** | [`XPDesktop-v1.3-arm64.zip`](../../releases/latest) | 骁龙 8cx / X Elite 等 Windows on ARM |

> 程序未签名，首次运行 Windows 会提示「未知发布者」，点「更多信息 → 仍要运行」即可。
> 进入桌面后按 **Esc** 随时退出（这是唯一的出口，别慌）。

## 截图

| 开机 | 登录 |
| --- | --- |
| ![](screenshots/boot.jpg) | ![](screenshots/login.jpg) |

## 特性

- **开机流程完整**：黑底进度条 → 欢迎屏（点头像登录）→ 桌面
- **开始菜单**：所有程序、注销、关闭计算机、经典双栏布局、悬停展开子菜单
- **桌面交互**：单击选中、Ctrl/Shift 多选、Ctrl+A 全选、空白处拉框选、按住拖图标、松手吸附网格
- **右键菜单**：排列图标 / 刷新(E) / 粘贴 / 新建(W) / 属性，子菜单能真重排图标、开关自动排列与对齐到网格
- **窗口管理**：拖动、八向缩放、最小化/最大化/还原、任务栏按钮、Alt 式置顶切换
- **自带应用**：我的电脑 / 我的文档 / 记事本 / 命令提示符 / IE7 / QQ2004（7442 条语料、230 个话题）/ 扫雷 / 计算器 / 控制面板 / 宽带连接 / 应用商店
- **中文输入**：记事本、控制台、IE 地址栏、QQ 聊天窗里可以直接打中文，候选框跟随光标
- **细节**：壁纸预缩放缓存、点击音效、托盘气泡、时钟、Win 键组合键
- **绿色**：不写注册表、不联网、不装服务，删目录即卸载

## 运行要求

- Windows 7 / 8 / 10 / 11
- x64 版：Intel / AMD 64 位；x86 版：32 位系统；ARM64 版：Windows on ARM
- 推荐 1920×1080 以上，UI 按屏幕高度自动缩放（0.80×–1.45×）
- 约 8 MB 磁盘空间

## 快捷键

| 按键 | 功能 |
| --- | --- |
| `Esc` | 退出模拟器（有菜单/对话框时先关它们） |
| `Win` / `Ctrl+Esc` | 开关开始菜单 |
| `Win+E` / `Win+R` / `Win+D` / `Win+F` / `Win+L` / `Win+Pause` | 我的电脑 / 运行 / 显示桌面 / 搜索 / 注销 / 系统属性 |
| `F1` | 关于 |
| `F10` / `Shift+F10` | 激活菜单栏 / 右键菜单 |
| `F5` | 强制重绘 |

## 从源码编译

需要 Visual Studio 2022（MSVC v143）和 Windows SDK 10。

```bat
rc /nologo /fo app.res app.rc
cl /nologo /std:c++17 /EHsc /O2 /utf-8 main.cpp app.res /Fe:XPDesktop.exe ^
   /link gdiplus.lib user32.lib gdi32.lib shell32.lib ole32.lib comctl32.lib ^
   winmm.lib oleaut32.lib uuid.lib imm32.lib /SUBSYSTEM:WINDOWS
```

`src/main.cpp` 是模拟器主程序（单文件 8000+ 行），`src/setup.cpp` 是安装向导（把程序文件以 RCDATA 资源内嵌，运行后释放到目标目录），`src/make_icon.ps1` 用来生成安装包的绿色箭头图标。

> 注意：仓库里没有 `assets/`（图标、音效、bliss 壁纸，见下方版权说明）。想完整编译需要自己补齐 `assets/` 目录，或者直接下载 Release 里的绿色版，里面是齐全的。

## 已知限制

- 没有真实文件系统：记事本的「保存」不会落盘
- 应用商店的「安装」只是模拟进度，不会真的装软件
- 全屏置顶窗口，除了 `Esc` 没有别的退出方式

## 版权与免责

**代码**采用 [MIT License](LICENSE)，随便用、随便改。

**素材不在此列**：程序内使用的壁纸（bliss）、Windows XP 图标、系统音效、字体外观，以及 QQ2004、Internet Explorer 的商标与界面元素，版权归 Microsoft Corporation、腾讯公司等原权利人所有。本项目仅用于个人学习与怀旧交流，**不用于任何商业用途**，也不对这些素材主张任何权利。若权利人认为内容不当，请联系删除。

作者不对使用本程序造成的任何直接或间接损失负责。

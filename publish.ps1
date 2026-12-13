<#
    publish.ps1 —— 一条命令把「XP 桌面模拟器」发布到 GitHub（v1.3 多架构）
    ------------------------------------------------------------
    创建仓库 → 上传文档/源码/截图 → 建 Release 并附上四个安装包 → 打开 GitHub Pages
    不需要 git / gh；全程走 GitHub REST API，用 curl.exe 发请求
    （本机 .NET HttpClient 访问 github.com 会超时，curl 正常，所以这里统一用 curl）

    用法：
      pwsh -File .\publish.ps1 -Token ghp_xxxxxxxx
      或者先设环境变量 GITHUB_TOKEN 再直接跑

    可选参数：
      -Owner      你的 GitHub 用户名（默认自动取 token 所属账号）
      -Repo       仓库名（默认 xp-desktop-simulator）
      -Private    建成私有仓库（默认公开）
      -SkipPages  不开启 Pages
#>
param(
    [string]$Owner,
    [string]$Repo = 'xp-desktop-simulator',
    [string]$Token = $env:GITHUB_TOKEN,
    [switch]$Private,
    [switch]$SkipPages
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$api  = 'https://api.github.com'
$upl  = 'https://uploads.github.com'
$Tag  = 'v1.3'
$TagName = 'XP 桌面模拟器 v1.3'

function Say($msg, $color = 'Cyan') { Write-Host $msg -ForegroundColor $color }

if (-not $Token) { throw '没有 token：请用 -Token 传入，或设置环境变量 GITHUB_TOKEN。' }

# ---------------- HTTP 封装（curl） ----------------
function GH {
    param(
        [string]$Method = 'GET',
        [string]$Url,
        [string]$JsonPath,
        [string]$UploadPath
    )
    $bodyFile = [IO.Path]::GetTempFileName()
    $a = @(
        '-sS', '-X', $Method, $Url,
        '-H', "Authorization: Bearer $Token",
        '-H', 'Accept: application/vnd.github+json',
        '-H', 'X-GitHub-Api-Version: 2022-11-28',
        '-H', 'User-Agent: xp-desktop-publisher',
        '--max-time', '900',
        '-o', $bodyFile, '-w', '%{http_code}'
    )
    if ($JsonPath) {
        $a += @('-H', 'Content-Type: application/json', '--data-binary', "@$JsonPath")
    }
    elseif ($UploadPath) {
        $a += @('-H', 'Content-Type: application/octet-stream', '--data-binary', "@$UploadPath")
    }
    $code = & curl.exe @a
    $text = ''
    if (Test-Path -LiteralPath $bodyFile) {
        $text = [IO.File]::ReadAllText($bodyFile)
        Remove-Item -LiteralPath $bodyFile -Force
    }
    return [pscustomobject]@{ Code = [int]$code; Text = $text }
}

function Write-Json($obj, $path) {
    $json = $obj | ConvertTo-Json -Depth 12 -Compress
    [IO.File]::WriteAllText($path, $json, (New-Object System.Text.UTF8Encoding($false)))
}

# ---------------- 1. 校验 token ----------------
Say '→ 校验 token ...'
$r = GH -Url "$api/user"
if ($r.Code -ne 200) { throw "token 无效或网络不通（HTTP $($r.Code)）：$($r.Text)" }
$me = $r.Text | ConvertFrom-Json
if (-not $Owner) { $Owner = $me.login }
Say "  已登录：$($me.login)   目标仓库：$Owner/$Repo" 'Green'

$repoUrl = "$api/repos/$Owner/$Repo"

# ---------------- 2. 建仓 ----------------
$r = GH -Url $repoUrl
if ($r.Code -eq 200) {
    Say '  仓库已存在，直接往里传文件。' 'Yellow'
} elseif ($r.Code -eq 404) {
    Say '→ 创建仓库 ...'
    $tmp = [IO.Path]::GetTempFileName()
    Write-Json @{
        name         = $Repo
        description  = 'Windows XP 桌面模拟器：C++ / Win32 手写的 XP 桌面复刻，开机画面、Luna 蓝、开始菜单、记事本、IE7、QQ2004'
        private      = [bool]$Private
        has_issues   = $true
        has_wiki     = $false
        has_projects = $false
        auto_init    = $true
    } $tmp
    $r2 = GH -Method POST -Url "$api/user/repos" -JsonPath $tmp
    Remove-Item -LiteralPath $tmp -Force
    if ($r2.Code -ne 201) { throw "建仓失败（HTTP $($r2.Code)）：$($r2.Text)" }
    Start-Sleep -Seconds 3
    Say "  已创建 https://github.com/$Owner/$Repo" 'Green'
} else {
    throw "查询仓库失败（HTTP $($r.Code)）：$($r.Text)"
}

# ---------------- 3. 上传文本类文件 ----------------
function Put-Content {
    param([string]$RelPath, [string]$AbsPath, [string]$CommitMsg)
    $url = "$repoUrl/contents/" + ($RelPath -replace '\\', '/' -replace ' ', '%20')
    $sha = $null
    $cur = GH -Url $url
    if ($cur.Code -eq 200) { $sha = ($cur.Text | ConvertFrom-Json).sha }

    $tmp = [IO.Path]::GetTempFileName()
    $body = @{
        message = $CommitMsg
        content = [Convert]::ToBase64String([IO.File]::ReadAllBytes($AbsPath))
        branch  = 'main'
    }
    if ($sha) { $body.sha = $sha }
    Write-Json $body $tmp
    $res = GH -Method PUT -Url $url -JsonPath $tmp
    Remove-Item -LiteralPath $tmp -Force
    if ($res.Code -in 200, 201) { Write-Host "  ✓ $RelPath" -ForegroundColor DarkGray }
    else { Write-Host "  × $RelPath  HTTP $($res.Code) $($res.Text)" -ForegroundColor Red }
}

Say '→ 上传文档、源码、截图 ...'

$idxTmp = Join-Path $env:TEMP 'xp_index_publish.html'
(Get-Content (Join-Path $root 'index.html') -Raw).Replace('__OWNER__', $Owner).Replace('__REPO__', $Repo) |
    Set-Content -LiteralPath $idxTmp -Encoding utf8 -NoNewline

Put-Content 'README.md'      (Join-Path $root 'README.md')      'docs: README'
Put-Content 'LICENSE'        (Join-Path $root 'LICENSE')        'docs: MIT license'
Put-Content 'index.html'     $idxTmp                            'feat: download page (GitHub Pages)'
Put-Content '.gitattributes' (Join-Path $root '.gitattributes') 'chore: gitattributes'

foreach ($f in Get-ChildItem (Join-Path $root 'screenshots') -File) {
    Put-Content "screenshots/$($f.Name)" $f.FullName "docs: screenshot $($f.Name)"
}
foreach ($f in Get-ChildItem (Join-Path $root 'src') -File) {
    Put-Content "src/$($f.Name)" $f.FullName "src: $($f.Name)"
}
Put-Content 'publish.ps1' (Join-Path $root 'publish.ps1') 'chore: publish script'

# ---------------- 4. Release ----------------
Say '→ 创建 Release ...'
$notes = @"
## XP 桌面模拟器 v1.3

**安装版（推荐）**：``XPDesktop-Setup-v1.3.exe`` —— 单文件向导，自动识别你的系统是 x86 / x64 / ARM64，四步装完，可选桌面 / 开始菜单快捷方式。

**绿色版**（解压即用，双击 ``XPDesktop.exe``）：
- ``XPDesktop-v1.3-x64.zip`` —— 64 位 Windows，Intel / AMD 全系
- ``XPDesktop-v1.3-x86.zip`` —— 32 位系统，或老旧机器
- ``XPDesktop-v1.3-arm64.zip`` —— 骁龙 8cx / X Elite 等 Windows on ARM

### 本次更新（v1.3）
- 桌面交互重做：单击真正选中（Ctrl/Shift 多选、Ctrl+A 全选），选中样式改成真机那种淡蓝格 + 蓝底白字
- 空白处按住左键可以拉框选，松手后框到的图标全部选中
- 选中图标后可按住拖走，多选整组拖，松手吸附网格；拖动会自动关掉「自动排列」
- 右键菜单重做：投影、悬停渐变、实心三角箭头、勾选标记，修好了子菜单项永不高亮的老 bug
- 「排列图标」子菜单真正可用：按名称 / 大小 / 类型 / 修改时间重排、自动排列、对齐到网格、显示桌面图标
- 菜单文案对照真机修正：刷新(E)、新建(W)、对齐到网格(L)、删除(D)，补上撤销移动(U)、按组排列(G)

### 上一版（v1.2）要点
- 开始按钮左圆右直、中文「开始」，桌面图标 48px / 76×80 栅格，开始菜单收窄到 402×474
- QQ 应答引擎重写 + 语料换成 7442 条 / 230 个话题

### 注意
- exe 未签名，首次运行会有 SmartScreen 提示（更多信息 → 仍要运行）
- 进入桌面后按 ``Esc`` 退出
- 壁纸、XP 图标音效、QQ/IE 商标版权归原厂，仅供学习交流，禁止商用（代码 MIT）
"@

$relId = $null
$r = GH -Url "$repoUrl/releases/tags/$Tag"
if ($r.Code -eq 200) {
    $rel = $r.Text | ConvertFrom-Json
    $relId = $rel.id
    Say '  Release 已存在，跳过创建（后面会补传缺的附件）。' 'Yellow'
} else {
    $tmp = [IO.Path]::GetTempFileName()
    Write-Json @{
        tag_name         = $Tag
        name             = $TagName
        body             = $notes
        draft            = $false
        prerelease       = $false
        target_commitish = 'main'
    } $tmp
    $r2 = GH -Method POST -Url "$repoUrl/releases" -JsonPath $tmp
    Remove-Item -LiteralPath $tmp -Force
    if ($r2.Code -ne 201) { throw "建 Release 失败（HTTP $($r2.Code)）：$($r2.Text)" }
    $rel = $r2.Text | ConvertFrom-Json
    $relId = $rel.id
    Say "  已创建 Release $Tag" 'Green'
}

# ---------------- 5. 上传安装包 ----------------
if ($relId) {
    Say '→ 上传安装包到 Release（走二进制通道，共约 28 MB，慢一点）...'
    $existing = @()
    $ra = GH -Url "$repoUrl/releases/$relId/assets"
    if ($ra.Code -eq 200) { $existing = ($ra.Text | ConvertFrom-Json) | ForEach-Object { $_.name } }

    foreach ($f in Get-ChildItem (Join-Path $root 'release') -File) {
        if ($existing -contains $f.Name) { Say "  已存在，跳过：$($f.Name)" 'Yellow'; continue }
        $u = "$upl/repos/$Owner/$Repo/releases/$relId/assets?name=$([uri]::EscapeDataString($f.Name))"
        $res = GH -Method POST -Url $u -UploadPath $f.FullName
        if ($res.Code -in 200, 201) {
            Say "  ✓ $($f.Name)  ($([math]::Round($f.Length/1MB,2)) MB)" 'Green'
        } else {
            Say "  × $($f.Name)  HTTP $($res.Code) $($res.Text)" 'Red'
        }
    }
}

# ---------------- 6. Pages ----------------
$pagesUrl = "https://$Owner.github.io/$Repo/"
if (-not $SkipPages) {
    Say '→ 开启 GitHub Pages ...'
    $tmp = [IO.Path]::GetTempFileName()
    Write-Json @{ source = @{ branch = 'main'; path = '/' } } $tmp
    $r = GH -Method POST -Url "$repoUrl/pages" -JsonPath $tmp
    Remove-Item -LiteralPath $tmp -Force
    if ($r.Code -in 201, 204) {
        Say "  已开启：$pagesUrl（首次构建约 1 分钟）" 'Green'
    } elseif ($r.Code -eq 409) {
        Say '  Pages 已经开过了，跳过。' 'Yellow'
    } else {
        Say "  Pages 开启失败（HTTP $($r.Code)）：$($r.Text)" 'Red'
        Say '  可以在仓库 Settings → Pages 里手动选 main / root。' 'Yellow'
    }
}

# ---------------- 7. 结果 ----------------
Say ''
Say '================ 完成 ================' 'Green'
Say "仓库   https://github.com/$Owner/$Repo"
Say "发布   https://github.com/$Owner/$Repo/releases/tag/$Tag"
if (-not $SkipPages) { Say "下载页 $pagesUrl" }
Say ''
Say '把上面三个链接发给别人就行。' 'Cyan'
Say '（下载页首次构建要等 1 分钟左右；之后每次改 index.html 推到 main 会自动更新。）'
Say ''

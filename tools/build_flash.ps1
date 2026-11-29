param(
    [Parameter(Position = 0)]
    [string]$Port = ""
)

$ErrorActionPreference = "Stop"
$script:Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$env:PYTHONIOENCODING = "utf-8"
$script:SystemPython = if (Get-Command python -ErrorAction SilentlyContinue) {
    (Get-Command python -ErrorAction SilentlyContinue).Source
} else { "" }

function Step([string]$Message) {
    Write-Host "`n==> $Message" -ForegroundColor Cyan
}

function Get-Fingerprint([object[]]$Files) {
    $entries = @(
        $Files |
            Where-Object { $_ -and (Test-Path $_.FullName -PathType Leaf) } |
            Sort-Object FullName -Unique |
            ForEach-Object {
                $relative = $_.FullName.Substring($script:Root.Length).Replace("\", "/")
                $stream = [IO.File]::OpenRead($_.FullName)
                $fileSha = [Security.Cryptography.SHA256]::Create()
                try {
                    $hash = ([BitConverter]::ToString($fileSha.ComputeHash($stream))).Replace("-", "")
                } finally {
                    $fileSha.Dispose()
                    $stream.Dispose()
                }
                "$relative`:$hash"
            }
    )
    if ($entries.Count -eq 0) { throw "没有可用于版本检查的源文件。" }
    $bytes = [Text.Encoding]::UTF8.GetBytes(($entries -join "`n"))
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        return ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace("-", "").ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
}

function Get-FirmwareInputs {
    $files = @(
        Get-ChildItem -LiteralPath (Join-Path $script:Root "main") -Recurse -File
        Get-ChildItem -LiteralPath (Join-Path $script:Root "components") -Recurse -File
        Get-ChildItem -LiteralPath (Join-Path $script:Root "scripts") -Recurse -File
        Get-ChildItem -LiteralPath (Join-Path $script:Root "design\weather-icons") -File
    )
    foreach ($name in @(
        "CMakeLists.txt", "partitions.csv", "sdkconfig", "sdkconfig.defaults", "config.h",
        "tools\generate_fonts.py", "dependencies.lock"
    )) {
        $path = Join-Path $script:Root $name
        if (Test-Path $path -PathType Leaf) { $files += Get-Item -LiteralPath $path }
    }
    return @($files)
}

function Initialize-Idf {
    if (Get-Command idf.py -ErrorAction SilentlyContinue) { return }
    $profiles = @()
    if ($env:INK_BOARD_IDF_PROFILE) { $profiles += $env:INK_BOARD_IDF_PROFILE }
    $profiles += @(
        Get-ChildItem "C:\Espressif\tools\Microsoft.*.PowerShell_profile.ps1" -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending |
            ForEach-Object { $_.FullName }
    )
    if ($env:IDF_PATH) { $profiles += Join-Path $env:IDF_PATH "export.ps1" }
    foreach ($profile in $profiles) {
        if ($profile -and (Test-Path $profile -PathType Leaf)) {
            $originalModulePath = $env:PSModulePath
            . $profile
            $env:PSModulePath = $originalModulePath
            if (Get-Command idf.py -ErrorAction SilentlyContinue) { return }
        }
    }
    throw @"
未找到可用的 ESP-IDF 环境。
请先打开 ESP-IDF PowerShell 再运行本脚本，或将 INK_BOARD_IDF_PROFILE
设置为你的 ESP-IDF PowerShell 激活脚本完整路径。
"@
}

function Invoke-Idf([string[]]$Arguments) {
    & idf.py @Arguments
    if ($LASTEXITCODE -ne 0) { throw "idf.py $($Arguments -join ' ') 执行失败，退出码 $LASTEXITCODE。" }
}

function Get-EspPorts {
    $ports = @(
        Get-CimInstance Win32_PnPEntity -ErrorAction SilentlyContinue |
            Where-Object {
                $_.Name -match "(?i)(ESP32|Espressif|USB.JTAG|USB.Serial|CP210|CH34|FTDI)" -and
                $_.Name -match "\((COM\d+)\)"
            } |
            ForEach-Object { $Matches[1].ToUpperInvariant() } |
            Sort-Object -Unique
    )
    if ($ports.Count -eq 0) {
        $ports = @([System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique)
    }
    return @($ports)
}

try {
    Set-Location -LiteralPath $script:Root
    Step "检查本地配置"
    foreach ($name in @("config")) {
        $local = Join-Path $script:Root "$name.h"
        $example = Join-Path $script:Root "$name.example.h"
        if (-not (Test-Path $local -PathType Leaf)) {
            if (-not (Test-Path $example -PathType Leaf)) { throw "缺少 $local。" }
            Copy-Item -LiteralPath $example -Destination $local
            Write-Host "已从 $name.example.h 创建 $name.h，请自行填写所需凭据。"
        }
    }

    Step "检查 QQ 音乐会员 Cookie（可选）"
    $qqCookieHeader = Join-Path $script:Root "components\xiaozhi\qq_music_cookie.h"
    if (Test-Path $qqCookieHeader -PathType Leaf) {
        Write-Host "已配置 QQ 音乐 Cookie。"
        $answer = Read-Host "是否再次配置 QQ 音乐会员 Cookie？输入 Y 确认，直接回车默认 N"
    } else {
        Write-Host "未配置 QQ 音乐 Cookie：小智点歌只能尝试免登录歌曲，会员歌曲会提示不可用。"
        $answer = Read-Host "现在配置吗？输入 Y 粘贴 Cookie，直接回车默认 N"
    }
    if ($answer -match '^(?i)y(es)?$') {
        if (-not $script:SystemPython) { throw "未找到 python，无法配置 Cookie。请安装 Python 或手动运行 tools\set_cookie.py。" }
        Write-Host "即将打开 QQ 音乐网页版，请登录后按提示复制 Cookie。" -ForegroundColor Cyan
        Start-Process "https://y.qq.com"
        & $script:SystemPython (Join-Path $script:Root "tools\set_cookie.py")
        if ($LASTEXITCODE -ne 0) {
            Write-Host "Cookie 配置未完成，按当前配置继续烧录。" -ForegroundColor Yellow
        }
    } elseif (Test-Path $qqCookieHeader -PathType Leaf) {
        Write-Host "已保留现有 QQ 音乐 Cookie。"
    } else {
        Write-Host "已跳过，可随时运行 tools\set_cookie.py 配置后重新烧录。"
    }

    Initialize-Idf

    Step "检查字库与天气图标"
    $fontStamp = Join-Path $script:Root "build\fonts.inputs.sha256"
    $fontInputs = @(
        Get-Item -LiteralPath (Join-Path $script:Root "tools\generate_fonts.py")
        Get-ChildItem -LiteralPath (Join-Path $script:Root "design\weather-icons") -File
    )
    $fontHash = Get-Fingerprint $fontInputs
    $oldFontHash = if (Test-Path $fontStamp) { (Get-Content -LiteralPath $fontStamp -Raw).Trim() } else { "" }
    if ($fontHash -ne $oldFontHash -or -not (Test-Path (Join-Path $script:Root "main\fonts.h"))) {
        $pythonCandidates = @($script:SystemPython)
        if (Get-Command python -ErrorAction SilentlyContinue) {
            $pythonCandidates += (Get-Command python -ErrorAction SilentlyContinue).Source
        }
        $fontPython = ""
        foreach ($candidate in @($pythonCandidates | Where-Object { $_ } | Select-Object -Unique)) {
            & $candidate -c "from PIL import Image" 2>$null
            if ($LASTEXITCODE -eq 0) {
                $fontPython = $candidate
                break
            }
        }
        if (-not $fontPython) {
            throw "生成字库需要带 Pillow 的 Python。请执行 python -m pip install Pillow 后重试。"
        }
        & $fontPython (Join-Path $script:Root "tools\generate_fonts.py")
        if ($LASTEXITCODE -ne 0) { throw "字库生成失败，退出码 $LASTEXITCODE。" }
    } else {
        Write-Host "字库已是最新，跳过生成。"
    }

    Step "检查固件源码指纹"
    $firmware = Join-Path $script:Root "build\ink_board.bin"
    $firmwareStamp = Join-Path $script:Root "build\ink_board.sources.sha256"
    $sourceHash = Get-Fingerprint (Get-FirmwareInputs)
    $oldSourceHash = if (Test-Path $firmwareStamp) { (Get-Content -LiteralPath $firmwareStamp -Raw).Trim() } else { "" }
    if (-not (Test-Path $firmware -PathType Leaf) -or $sourceHash -ne $oldSourceHash) {
        Write-Host "源码或配置已变化，需要构建最新固件。"
        Invoke-Idf @("build")
        if (-not (Test-Path $firmware -PathType Leaf)) { throw "构建结束但未找到 build\ink_board.bin。" }
        $sourceHash = Get-Fingerprint (Get-FirmwareInputs)
    } else {
        Write-Host "固件已是最新，跳过构建。" -ForegroundColor Green
    }

    if (-not (Test-Path (Join-Path $script:Root "build") -PathType Container)) {
        New-Item -ItemType Directory -Path (Join-Path $script:Root "build") | Out-Null
    }
    Set-Content -LiteralPath $fontStamp -Value $fontHash -Encoding ASCII -NoNewline
    Set-Content -LiteralPath $firmwareStamp -Value $sourceHash -Encoding ASCII -NoNewline

    Step "检测 ESP32 串口"
    $ports = @(Get-EspPorts)
    if ($ports.Count -eq 0) { throw "未检测到串口。请连接 ESP32 并安装对应 USB 串口驱动。" }
    Write-Host "可用串口：$($ports -join ', ')"
    if ($Port) {
        $Port = $Port.ToUpperInvariant()
        if ($ports -notcontains $Port) { throw "指定的 $Port 不在检测到的串口列表中。" }
    } elseif ($ports.Count -eq 1) {
        $Port = $ports[0]
        Write-Host "检测到一块板子，自动使用 $Port。"
    } else {
        Write-Host "检测到多块板子或多个串口设备。" -ForegroundColor Yellow
        while (-not $Port) {
            $entered = (Read-Host "请输入要烧录的 ESP32 串口号（例如 COM4）").ToUpperInvariant()
            if ($ports -contains $entered) {
                $Port = $entered
            } else {
                Write-Host "输入无效，请从 $($ports -join ', ') 中选择。" -ForegroundColor Yellow
            }
        }
    }

    Step "烧录固件到 $Port"
    Invoke-Idf @("-p", $Port, "flash")
    Write-Host "`n固件烧录完成：$Port" -ForegroundColor Green
    exit 0
} catch {
    Write-Host "`n错误：$($_.Exception.Message)" -ForegroundColor Red
    exit 1
}

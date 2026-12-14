<#
.SYNOPSIS
    OptiScaler IrisXe FPS (modified fork of OptiScaler) - Modified 2026-12-15.
    Licensed under the GNU General Public License v3.0 (see LICENSE).
    1-Click Installer / Uninstaller for OptiScaler IrisXe FPS (v0.9.5 custom build).
    Tuned for Intel Core i5-12500H + Intel Iris Xe Graphics (1920x1200 @ 60Hz).
#>
param(
    [ValidateSet("Install", "Uninstall", "")]
    [string]$Action = "",

    [string]$GameDir = "",

    [ValidateSet("dxgi.dll", "winmm.dll", "version.dll", "dbghelp.dll")]
    [string]$ProxyName = "dxgi.dll",

    [ValidateSet("MaxFPS", "UltraFPS", "Balanced", "Sharp")]
    [string]$Preset = "MaxFPS",

    [ValidateSet("Auto", "4", "6")]
    [string]$VramCap = "Auto",

    [ValidateSet("Off", "On", "Ultra")]
    [string]$LowLatency = "On",

    [ValidateSet("Auto", "Force2x", "Force3x", "Off")]
    [string]$LosslessSync = "Auto",

    [switch]$Silent
)

$ErrorActionPreference = "Stop"
$SourceDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ManifestName = ".optiscaler_irisxe_manifest.json"

$SupportFiles = @(
    "amd_fidelityfx_dx12.dll",
    "amd_fidelityfx_upscaler_dx12.dll",
    "amd_fidelityfx_framegeneration_dx12.dll",
    "amd_fidelityfx_loader_vk.dll",
    "amd_fidelityfx_upscaler_vk.dll",
    "amd_fidelityfx_framegeneration_vk.dll",
    "libxess.dll",
    "libxess_dx11.dll",
    "libxess_fg.dll",
    "libxell.dll",
    "nvapi64.dll",
    "fakenvapi.dll",
    "fakenvapi.ini"
)

function Resolve-TargetGameDir {
    param([string]$InputPath)

    if (-not [string]::IsNullOrWhiteSpace($InputPath)) {
        $cleaned = $InputPath.Trim().Trim('"', "'")
        if (Test-Path $cleaned -PathType Leaf) {
            return Split-Path -Parent $cleaned
        }
        if (Test-Path $cleaned -PathType Container) {
            return (Resolve-Path $cleaned).Path
        }
        throw "Khong tim thay thu muc hoac file: $cleaned"
    }

    Write-Host ""
    Write-Host "Keo tha thu muc game (hoac file .exe cua game) vao day roi bam Enter" -ForegroundColor Cyan
    Write-Host "(Hoac bam Enter de mo cua so chon thu muc):" -ForegroundColor DarkGray
    $raw = Read-Host "Duong dan game"

    if ([string]::IsNullOrWhiteSpace($raw)) {
        Add-Type -AssemblyName System.Windows.Forms
        $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
        $dlg.Description = "Chon thu muc chua file .exe cua game (vi du: Binaries\Win64)"
        $dlg.ShowNewFolderButton = $false
        if ($dlg.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {
            return $dlg.SelectedPath
        }
        throw "Chua chon thu muc game."
    }

    $cleaned = $raw.Trim().Trim('"', "'")
    if (Test-Path $cleaned -PathType Leaf) {
        return Split-Path -Parent $cleaned
    }
    if (Test-Path $cleaned -PathType Container) {
        return (Resolve-Path $cleaned).Path
    }
    throw "Duong dan khong hop le: $cleaned"
}

function Set-IniPreset {
    param(
        [string]$IniPath,
        [string]$PresetName,
        [string]$VramCapGb = "Auto",
        [string]$LowLatencyMode = "On",
        [string]$LosslessSyncMode = "Auto"
    )

    $llVal = switch ($LowLatencyMode) {
        "Off"   { "0" }
        "Ultra" { "2" }
        default { "1" }
    }

    $lsVal = switch ($LosslessSyncMode) {
        "Off"     { "0" }
        "Force2x" { "2" }
        "Force3x" { "3" }
        default   { "1" }
    }

    $lines = Get-Content $IniPath -Encoding UTF8
    $section = ""
    $out = foreach ($line in $lines) {
        if ($line -match '^\s*\[([^\]]+)\]\s*$') {
            $section = $Matches[1]
            $line
            continue
        }

        if ($section -eq "IrisXe" -and $line -match '^LowLatencyMode=') {
            "LowLatencyMode=$llVal"
            continue
        }

        if ($section -eq "IrisXe" -and $line -match '^LosslessSyncMode=') {
            "LosslessSyncMode=$lsVal"
            continue
        }

        if ($section -eq "Spoofing" -and $line -match '^DxgiVRAM=') {
            if ($VramCapGb -eq "4" -or $VramCapGb -eq "6") { "DxgiVRAM=$VramCapGb" } else { "DxgiVRAM=auto" }
            continue
        }
        if ($section -eq "Spoofing" -and $line -match '^VulkanVRAM=') {
            if ($VramCapGb -eq "4" -or $VramCapGb -eq "6") { "VulkanVRAM=$VramCapGb" } else { "VulkanVRAM=auto" }
            continue
        }

        switch ($PresetName) {
            "MaxFPS" {
                if ($section -eq "Upscalers" -and $line -match '^Dx11Upscaler=') { "Dx11Upscaler=fsr31" }
                elseif ($section -eq "Upscalers" -and $line -match '^Dx12Upscaler=') { "Dx12Upscaler=fsr31" }
                elseif ($section -eq "Upscalers" -and $line -match '^VulkanUpscaler=') { "VulkanUpscaler=fsr31" }
                elseif ($section -eq "CAS" -and $line -match '^Enabled=') { "Enabled=false" }
                elseif ($section -eq "Sharpness" -and $line -match '^OverrideSharpness=') { "OverrideSharpness=false" }
                elseif ($section -eq "FSR" -and $line -match '^DlssReactiveMaskBias=') { "DlssReactiveMaskBias=0" }
                elseif ($section -eq "QualityOverrides" -and $line -match '^QualityRatioOverrideEnabled=') { "QualityRatioOverrideEnabled=false" }
                elseif ($section -eq "Mipmap" -and $line -match '^MipmapBiasOverride=') { "MipmapBiasOverride=auto" }
                elseif ($section -eq "Anisotropy" -and $line -match '^AnisotropyOverride=') { "AnisotropyOverride=auto" }
                elseif ($section -eq "Framerate" -and $line -match '^FramerateLimit=') { "FramerateLimit=59" }
                else { $line }
            }
            "UltraFPS" {
                if ($section -eq "Upscalers" -and $line -match '^Dx11Upscaler=') { "Dx11Upscaler=fsr31" }
                elseif ($section -eq "Upscalers" -and $line -match '^Dx12Upscaler=') { "Dx12Upscaler=fsr31" }
                elseif ($section -eq "Upscalers" -and $line -match '^VulkanUpscaler=') { "VulkanUpscaler=fsr31" }
                elseif ($section -eq "CAS" -and $line -match '^Enabled=') { "Enabled=false" }
                elseif ($section -eq "Sharpness" -and $line -match '^OverrideSharpness=') { "OverrideSharpness=false" }
                elseif ($section -eq "FSR" -and $line -match '^DlssReactiveMaskBias=') { "DlssReactiveMaskBias=0" }
                elseif ($section -eq "QualityOverrides" -and $line -match '^QualityRatioOverrideEnabled=') { "QualityRatioOverrideEnabled=true" }
                elseif ($section -eq "QualityOverrides" -and $line -match '^QualityRatioQuality=') { "QualityRatioQuality=1.65" }
                elseif ($section -eq "QualityOverrides" -and $line -match '^QualityRatioBalanced=') { "QualityRatioBalanced=1.85" }
                elseif ($section -eq "QualityOverrides" -and $line -match '^QualityRatioPerformance=') { "QualityRatioPerformance=2.2" }
                elseif ($section -eq "QualityOverrides" -and $line -match '^QualityRatioUltraPerformance=') { "QualityRatioUltraPerformance=2.6" }
                elseif ($section -eq "Mipmap" -and $line -match '^MipmapBiasOverride=') { "MipmapBiasOverride=-0.6" }
                elseif ($section -eq "Anisotropy" -and $line -match '^AnisotropyOverride=') { "AnisotropyOverride=8" }
                elseif ($section -eq "Framerate" -and $line -match '^FramerateLimit=') { "FramerateLimit=59" }
                else { $line }
            }
            "Balanced" {
                if ($section -eq "Upscalers" -and $line -match '^Dx11Upscaler=') { "Dx11Upscaler=fsr31" }
                elseif ($section -eq "Upscalers" -and $line -match '^Dx12Upscaler=') { "Dx12Upscaler=fsr31" }
                elseif ($section -eq "Upscalers" -and $line -match '^VulkanUpscaler=') { "VulkanUpscaler=fsr31" }
                elseif ($section -eq "CAS" -and $line -match '^Enabled=') { "Enabled=true" }
                elseif ($section -eq "Sharpness" -and $line -match '^OverrideSharpness=') { "OverrideSharpness=true" }
                elseif ($section -eq "Sharpness" -and $line -match '^Sharpness=') { "Sharpness=0.5" }
                elseif ($section -eq "FSR" -and $line -match '^DlssReactiveMaskBias=') { "DlssReactiveMaskBias=auto" }
                elseif ($section -eq "QualityOverrides" -and $line -match '^QualityRatioOverrideEnabled=') { "QualityRatioOverrideEnabled=false" }
                elseif ($section -eq "Mipmap" -and $line -match '^MipmapBiasOverride=') { "MipmapBiasOverride=auto" }
                elseif ($section -eq "Anisotropy" -and $line -match '^AnisotropyOverride=') { "AnisotropyOverride=auto" }
                elseif ($section -eq "Framerate" -and $line -match '^FramerateLimit=') { "FramerateLimit=59" }
                else { $line }
            }
            "Sharp" {
                if ($section -eq "Upscalers" -and $line -match '^Dx11Upscaler=') { "Dx11Upscaler=fsr31" }
                elseif ($section -eq "Upscalers" -and $line -match '^Dx12Upscaler=') { "Dx12Upscaler=xess" }
                elseif ($section -eq "Upscalers" -and $line -match '^VulkanUpscaler=') { "VulkanUpscaler=xess" }
                elseif ($section -eq "CAS" -and $line -match '^Enabled=') { "Enabled=true" }
                elseif ($section -eq "Sharpness" -and $line -match '^OverrideSharpness=') { "OverrideSharpness=true" }
                elseif ($section -eq "Sharpness" -and $line -match '^Sharpness=') { "Sharpness=0.35" }
                elseif ($section -eq "FSR" -and $line -match '^DlssReactiveMaskBias=') { "DlssReactiveMaskBias=auto" }
                elseif ($section -eq "QualityOverrides" -and $line -match '^QualityRatioOverrideEnabled=') { "QualityRatioOverrideEnabled=false" }
                elseif ($section -eq "Mipmap" -and $line -match '^MipmapBiasOverride=') { "MipmapBiasOverride=auto" }
                elseif ($section -eq "Anisotropy" -and $line -match '^AnisotropyOverride=') { "AnisotropyOverride=auto" }
                elseif ($section -eq "Framerate" -and $line -match '^FramerateLimit=') { "FramerateLimit=59" }
                else { $line }
            }
            default { $line }
        }
    }

    [System.IO.File]::WriteAllLines($IniPath, $out, (New-Object System.Text.UTF8Encoding($false)))
}

function Install-OptiScaler {
    param(
        [string]$TargetDir,
        [string]$ProxyDllName,
        [string]$SelectedPreset,
        [string]$SelectedVramCap = "Auto",
        [string]$SelectedLowLatency = "On",
        [string]$SelectedLosslessSync = "Auto"
    )

    $optiDll = Join-Path $SourceDir "OptiScaler.dll"
    $baseIni = Join-Path $SourceDir "OptiScaler.ini"
    if (-not (Test-Path $optiDll)) { throw "Khong tim thay OptiScaler.dll trong $SourceDir" }
    if (-not (Test-Path $baseIni)) { throw "Khong tim thay OptiScaler.ini trong $SourceDir" }

    $manifestPath = Join-Path $TargetDir $ManifestName
    if (Test-Path $manifestPath) {
        Write-Host "Phat hien ban cai dat truoc do -> Dang don dep truoc khi cai lai..." -ForegroundColor Yellow
        Uninstall-OptiScaler -TargetDir $TargetDir
    }

    $installedFiles = New-Object System.Collections.Generic.List[string]
    $installedDirs  = New-Object System.Collections.Generic.List[string]
    $backups        = New-Object System.Collections.Generic.List[object]

    # 1. Copy OptiScaler.dll as selected proxy DLL
    $targetProxy = Join-Path $TargetDir $ProxyDllName
    if (Test-Path $targetProxy) {
        $origName = (Get-Item $targetProxy).VersionInfo.OriginalFilename
        if ($origName -ne "OptiScaler.dll") {
            $bakPath = "$targetProxy.irisxe_bak"
            Copy-Item $targetProxy $bakPath -Force
            $backups.Add(@{ Original = $ProxyDllName; Backup = "$ProxyDllName.irisxe_bak" })
        }
    }
    Copy-Item $optiDll $targetProxy -Force
    $installedFiles.Add($ProxyDllName)

    # 2. Copy supporting DLLs (skip only if game already ships newer/non-OptiScaler file? Back up if present)
    foreach ($file in $SupportFiles) {
        $srcFile = Join-Path $SourceDir $file
        if (-not (Test-Path $srcFile)) { continue }
        $dstFile = Join-Path $TargetDir $file
        if (Test-Path $dstFile) {
            $bakFile = "$dstFile.irisxe_bak"
            if (-not (Test-Path $bakFile)) {
                Copy-Item $dstFile $bakFile -Force
                $backups.Add(@{ Original = $file; Backup = "$file.irisxe_bak" })
            }
        }
        Copy-Item $srcFile $dstFile -Force
        $installedFiles.Add($file)
    }

    # 3. Copy D3D12_Optiscaler folder
    $srcAgDir = Join-Path $SourceDir "D3D12_Optiscaler"
    $dstAgDir = Join-Path $TargetDir "D3D12_Optiscaler"
    if (Test-Path $srcAgDir) {
        $dirExisted = Test-Path $dstAgDir
        if (-not $dirExisted) {
            New-Item -ItemType Directory -Force -Path $dstAgDir | Out-Null
            $installedDirs.Add("D3D12_Optiscaler")
        }
        Get-ChildItem $srcAgDir -File | ForEach-Object {
            $rel = "D3D12_Optiscaler\$($_.Name)"
            $dst = Join-Path $dstAgDir $_.Name
            if (Test-Path $dst) {
                $bak = "$dst.irisxe_bak"
                if (-not (Test-Path $bak)) {
                    Copy-Item $dst $bak -Force
                    $backups.Add(@{ Original = $rel; Backup = "$rel.irisxe_bak" })
                }
            }
            Copy-Item $_.FullName $dst -Force
            $installedFiles.Add($rel)
        }
    }

    # 4. Copy and tune OptiScaler.ini
    $targetIni = Join-Path $TargetDir "OptiScaler.ini"
    if (Test-Path $targetIni) {
        $bakIni = "$targetIni.irisxe_bak"
        if (-not (Test-Path $bakIni)) {
            Copy-Item $targetIni $bakIni -Force
            $backups.Add(@{ Original = "OptiScaler.ini"; Backup = "OptiScaler.ini.irisxe_bak" })
        }
    }
    Copy-Item $baseIni $targetIni -Force
    Set-IniPreset -IniPath $targetIni -PresetName $SelectedPreset -VramCapGb $SelectedVramCap -LowLatencyMode $SelectedLowLatency -LosslessSyncMode $SelectedLosslessSync
    $installedFiles.Add("OptiScaler.ini")

    # 5. Save manifest for clean uninstall
    $manifest = [PSCustomObject]@{
        Product        = "OptiScaler IrisXe FPS"
        Version        = "0.9.5"
        InstalledAt    = (Get-Date).ToString("o")
        ProxyDll       = $ProxyDllName
        Preset         = $SelectedPreset
        InstalledFiles = $installedFiles
        InstalledDirs  = $installedDirs
        Backups        = $backups
    }
    $manifest | ConvertTo-Json -Depth 5 | Set-Content -Path $manifestPath -Encoding UTF8

    Write-Host ""
    Write-Host "[THANH CONG] Da cai dat OptiScaler IrisXe FPS!" -ForegroundColor Green
    Write-Host "  - Thu muc game : $TargetDir"
    Write-Host "  - Proxy DLL    : $ProxyDllName"
    Write-Host "  - Preset       : $SelectedPreset"
    Write-Host "  - VRAM Cap     : $(if ($SelectedVramCap -eq 'Auto') { 'Auto' } else { "$SelectedVramCap GB" })"
    $llSummary = switch ($SelectedLowLatency) {
        "Off"   { "Off (chi dung FPS Cap)" }
        "Ultra" { "Ultra (Queue 1 + Adaptive JIT Anti-Lag)" }
        default { "On (Queue 1 / XeLL)" }
    }
    Write-Host "  - Low Latency  : Built-in $llSummary"
    $lsSummary = switch ($SelectedLosslessSync) {
        "Off"     { "Off" }
        "Force2x" { "Force LSFG 2x (Cap 30 FPS @ 60Hz + Borderless)" }
        "Force3x" { "Force LSFG 3x (Cap 20 FPS @ 60Hz + Borderless)" }
        default   { "Auto (Tu dong dong bo khi bat Lossless Scaling)" }
    }
    Write-Host "  - LosslessSync : $lsSummary"
    if ($installedFiles.Contains("nvapi64.dll") -or $installedFiles.Contains("fakenvapi.dll")) {
        Write-Host "  - fakenvapi    : Da cai kem (tu dong uu tien cho game co NVIDIA Reflex)"
    }
    else {
        Write-Host "  - fakenvapi    : Tuy chon (bo them nvapi64.dll cua fakenvapi vao thu muc Dist neu game dung Reflex/DLSSG)"
    }
    Write-Host "  - Phim tat     : [Insert] Menu | [PageUp] Bat/Tat FPS | [PageDown] Doi kieu FPS"
}

function Uninstall-OptiScaler {
    param([string]$TargetDir)

    $manifestPath = Join-Path $TargetDir $ManifestName
    if (-not (Test-Path $manifestPath)) {
        throw "Khong tim thay $ManifestName trong thu muc: $TargetDir"
    }

    $manifest = Get-Content $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json

    foreach ($relFile in $manifest.InstalledFiles) {
        $p = Join-Path $TargetDir $relFile
        if (Test-Path $p) {
            Remove-Item $p -Force
        }
    }

    foreach ($b in $manifest.Backups) {
        $orig = Join-Path $TargetDir $b.Original
        $bak  = Join-Path $TargetDir $b.Backup
        if (Test-Path $bak) {
            Move-Item $bak $orig -Force
        }
    }

    foreach ($relDir in $manifest.InstalledDirs) {
        $d = Join-Path $TargetDir $relDir
        if ((Test-Path $d) -and ((Get-ChildItem $d -Force | Measure-Object).Count -eq 0)) {
            Remove-Item $d -Force
        }
    }

    Remove-Item $manifestPath -Force
    Write-Host ""
    Write-Host "[DA GO BO] Da go OptiScaler IrisXe FPS va khoi phuc file goc (neu co) tai: $TargetDir" -ForegroundColor Green
}

try {
    if (-not $Silent) {
        Clear-Host
        Write-Host "============================================================" -ForegroundColor Cyan
        Write-Host "   OptiScaler IrisXe FPS (v0.9.5 Custom) - Cai dat 1-Click" -ForegroundColor Cyan
        Write-Host "   i5-12500H | Intel Iris Xe (DP4a) | 1920x1200 @ 60Hz" -ForegroundColor DarkCyan
        Write-Host "============================================================" -ForegroundColor Cyan
    }

    if ([string]::IsNullOrWhiteSpace($Action)) {
        Write-Host ""
        Write-Host "Chon thao tac:"
        Write-Host "  [1] Cai dat / Cap nhat OptiScaler IrisXe FPS vao game"
        Write-Host "  [2] Go cai dat khoi game (khoi phuc trang thai ban dau)"
        $actChoice = Read-Host "Nhap lua chon (1/2, mac dinh 1)"
        $Action = if ($actChoice -eq "2") { "Uninstall" } else { "Install" }
    }

    $resolvedDir = Resolve-TargetGameDir -InputPath $GameDir

    if ($Action -eq "Install") {
        if (-not $PSBoundParameters.ContainsKey("ProxyName") -and -not $Silent) {
            Write-Host ""
            Write-Host "Chon ten Proxy DLL (neu dxgi.dll khong nap thi thu winmm.dll/version.dll):"
            Write-Host "  [1] dxgi.dll    (Khuyen nghi - tuong thich cao nhat)"
            Write-Host "  [2] winmm.dll   (Du phong neu game chan dxgi.dll)"
            Write-Host "  [3] version.dll (Du phong cho game Unreal Engine)"
            Write-Host "  [4] dbghelp.dll (Du phong khac)"
            $pChoice = Read-Host "Nhap lua chon (1-4, mac dinh 1)"
            $ProxyName = switch ($pChoice) {
                "2" { "winmm.dll" }
                "3" { "version.dll" }
                "4" { "dbghelp.dll" }
                default { "dxgi.dll" }
            }
        }

        if (-not $PSBoundParameters.ContainsKey("Preset") -and -not $Silent) {
            Write-Host ""
            Write-Host "Chon Preset mac dinh cho Intel Iris Xe:"
            Write-Host "  [1] MaxFPS   - FSR 3.1 (DX11/DX12/VK), tat RCAS & Bias pass, Cap 59 (Khuyen nghi)"
            Write-Host "  [2] UltraFPS - FSR 3.1 + Sweet-spot 1920x1200 (P=2.2x / B=1.85x), tat RCAS & Bias, Cap 59"
            Write-Host "  [3] Balanced - FSR 3.1 + RCAS lam net (0.50), Cap 59"
            Write-Host "  [4] Sharp    - XeSS DP4a (DX12/VK) + FSR 3.1 (DX11) + RCAS (0.35), Cap 59"
            $prChoice = Read-Host "Nhap lua chon (1-4, mac dinh 1)"
            $Preset = switch ($prChoice) {
                "2" { "UltraFPS" }
                "3" { "Balanced" }
                "4" { "Sharp" }
                default { "MaxFPS" }
            }
        }

        if (-not $PSBoundParameters.ContainsKey("VramCap") -and -not $Silent) {
            Write-Host ""
            Write-Host "Chon gioi han VRAM bao cao cho game (chong tran RAM 16GB):"
            Write-Host "  [1] Auto (Mac dinh)"
            Write-Host "  [2] 4 GB (Chong tran RAM 16GB - khuyen nghi cho game nang texture)"
            Write-Host "  [3] 6 GB"
            $vChoice = Read-Host "Nhap lua chon (1-3, mac dinh 1)"
            $VramCap = switch ($vChoice) {
                "2" { "4" }
                "3" { "6" }
                default { "Auto" }
            }
        }

        if (-not $PSBoundParameters.ContainsKey("LowLatency") -and -not $Silent) {
            Write-Host ""
            Write-Host "Chon che do giam do tre (Built-in Iris Xe Low Latency):"
            Write-Host "  [1] On    - Gioi han hang doi GPU 1 frame / Intel XeLL (Khuyen nghi)"
            Write-Host "  [2] Ultra - Queue 1 + Adaptive JIT Anti-Lag (Do tre thap nhat khi GPU 100% / FrameGen)"
            Write-Host "  [3] Off   - Tat (chi dung FPS Cap / Reflex co san)"
            $llChoice = Read-Host "Nhap lua chon (1-3, mac dinh 1)"
            $LowLatency = switch ($llChoice) {
                "2" { "Ultra" }
                "3" { "Off" }
                default { "On" }
            }
        }

        if (-not $PSBoundParameters.ContainsKey("LosslessSync") -and -not $Silent) {
            Write-Host ""
            Write-Host "Chon che do dong bo Lossless Scaling (LSFG / LS1):"
            Write-Host "  [1] Auto    - Tu dong khoa FPS chia chan Hz, tat VSync game, an FPS Overlay khi LS chay (Khuyen nghi)"
            Write-Host "  [2] Force2x - Luon ep Borderless + 30 FPS @ 60Hz cho LSFG 2x"
            Write-Host "  [3] Force3x - Luon ep Borderless + 20 FPS @ 60Hz cho LSFG 3x"
            Write-Host "  [4] Off     - Tat dong bo Lossless Scaling"
            $lsChoice = Read-Host "Nhap lua chon (1-4, mac dinh 1)"
            $LosslessSync = switch ($lsChoice) {
                "2" { "Force2x" }
                "3" { "Force3x" }
                "4" { "Off" }
                default { "Auto" }
            }
        }

        Install-OptiScaler -TargetDir $resolvedDir -ProxyDllName $ProxyName -SelectedPreset $Preset -SelectedVramCap $VramCap -SelectedLowLatency $LowLatency -SelectedLosslessSync $LosslessSync
    }
    elseif ($Action -eq "Uninstall") {
        Uninstall-OptiScaler -TargetDir $resolvedDir
    }
}
catch {
    Write-Host ""
    Write-Host "[LOI] $($_.Exception.Message)" -ForegroundColor Red
    if (-not $Silent) { Read-Host "Nhan Enter de thoat" }
    exit 1
}

if (-not $Silent) {
    Write-Host ""
    Read-Host "Nhan Enter de dong cua so"
}

# Copyright 2026 (c) Ilya Maslennikov aka xrip (https://xrip.ru)
# Builds the SND2LPT Windows 3.1/3.11/95/98 driver kit using Open Watcom 2.0.
param(
    [string]$Watcom = $(if ($env:WATCOM) { $env:WATCOM } else { "E:\WATCOM" })
)

$ErrorActionPreference = "Stop"

$Root = (Resolve-Path "$PSScriptRoot\..").Path
$OutDir = Join-Path $Root "build\win"
$ObjDir = Join-Path $OutDir "obj"
New-Item -ItemType Directory -Force -Path $ObjDir | Out-Null

$BinDir = Join-Path $Watcom "binnt64"
$env:WATCOM  = $Watcom
$env:INCLUDE = "$Watcom\h;$Watcom\h\win"
$env:LIB     = "$Watcom\lib286;$Watcom\lib286\win"
$env:PATH    = "$BinDir;$env:PATH"

$wasm   = Join-Path $BinDir "wasm.exe"
$wcc    = Join-Path $BinDir "wcc.exe"
$wcc386 = Join-Path $BinDir "wcc386.exe"
$wrc    = Join-Path $BinDir "wrc.exe"
$wlink  = Join-Path $BinDir "wlink.exe"

function Run-Tool([string]$exe, [string[]]$argsList) {
    & $exe @argsList
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed ($LASTEXITCODE): $exe $($argsList -join ' ')"
    }
}

Push-Location $Root
try {
    Write-Host "== Building SND2LPT.VXD (Win95/98) and SND2LPT.386 (Win3.1) =="
    $env:INCLUDE = "$Watcom\h;$Root\win\vxd;$Root\win\common"
    Run-Tool $wasm @("-3p", "-mf", "-zq", "-iwin\vxd", "-dVXD_SDK_VER=0400h", "-fo=$ObjDir\vxd_entry.obj", "win\vxd\vxd_entry.asm")
    Run-Tool $wasm @("-3p", "-mf", "-zq", "-iwin\vxd", "-dVXD_SDK_VER=030Ah", "-fo=$ObjDir\vxd_entry31.obj", "win\vxd\vxd_entry.asm")
    Run-Tool $wcc386 @("-3s", "-s", "-mf", "-zl", "-zls", "-zq", "-otexan", "-wx",
                       "-nt=_LTEXT", "-nc=LCODE",
                       "-fo=$ObjDir\vxd_main.obj", "win\vxd\vxd_main.c")
    Run-Tool $wcc386 @("-3s", "-s", "-mf", "-zl", "-zls", "-zq", "-otexan", "-wx",
                       "-dSND2LPT_VXD_RING0", "-nt=_LTEXT", "-nc=LCODE",
                       "-fo=$ObjDir\vxd_core.obj", "win\common\snd2lpt_core.c")
    Run-Tool $wcc386 @("-3s", "-s", "-mf", "-zl", "-zls", "-zq", "-otexan", "-wx",
                       "-nt=_LTEXT", "-nc=LCODE",
                       "-fo=$ObjDir\vxd_mpu.obj", "common\mpu401.c")
    Run-Tool $wlink @("@win\vxd\snd2lpt.lnk")
    Run-Tool $wlink @("@win\vxd\snd2lpt31.lnk")
    Run-Tool python @("win\vxd\fix_vxd_le.py", (Join-Path $OutDir "SND2LPT.VXD"), "0x00038000")
    Run-Tool python @("win\vxd\fix_vxd_le.py", (Join-Path $OutDir "SND2LPT.386"), "0x00028000")

    Write-Host "== Building SND2LPT.DRV (Win16 NE DLL) =="
    $env:INCLUDE = "$Watcom\h;$Watcom\h\win;$Root\win\common;$Root\win\drv"
    $env:LIB     = "$Watcom\lib286;$Watcom\lib286\win"
    $c16Flags = @("-ml", "-bd", "-zu", "-zw", "-s", "-zq", "-otexan", "-wx", "-bt=windows")
    Run-Tool $wcc (@($c16Flags) + @("-fo=$ObjDir\drv_main.obj",  "win\drv\drv_main.c"))
    Run-Tool $wcc (@($c16Flags) + @("-fo=$ObjDir\drv_midi.obj",  "win\drv\drv_midi.c"))
    Run-Tool $wcc (@($c16Flags) + @("-fo=$ObjDir\drv_wave.obj",  "win\drv\drv_wave.c"))
    Run-Tool $wcc (@($c16Flags) + @("-fo=$ObjDir\drv_cfg.obj",   "win\drv\drv_cfg.c"))
    Run-Tool $wcc (@($c16Flags) + @("-fo=$ObjDir\drv_vxd16.obj", "win\drv\vxd_client16.c"))
    Run-Tool $wcc (@($c16Flags) + @("-fo=$ObjDir\drv_ini16.obj", "win\common\ini_cfg.c"))
    Run-Tool $wcc (@($c16Flags) + @("-fo=$ObjDir\drv_dlg16.obj", "win\common\cfg_dlg.c"))
    Run-Tool $wcc (@($c16Flags) + @("-zm", "-dSND2LPT_USER_ONLY", "-fo=$ObjDir\drv_core16.obj","win\common\snd2lpt_core.c"))
    Run-Tool $wrc @("-r", "-bt=windows", "-iwin\common", "-i$Watcom\h\win", "-fo=$ObjDir\drv.res", "win\drv\drv.rc")
    Run-Tool $wlink @("@win\drv\snd2lpt_drv.lnk")

    Write-Host "== Building SND2WIN.EXE (Win16 NE switcher) =="
    $e16Flags = @("-mm", "-zw", "-s", "-zq", "-otexan", "-wx", "-bt=windows")
    Run-Tool $wcc (@($e16Flags) + @("-fo=$ObjDir\win16_main.obj",   "win\win16\snd2win.c"))
    Run-Tool $wcc (@($e16Flags) + @("-fo=$ObjDir\win16_status.obj", "win\common\status.c"))
    Run-Tool $wcc (@($e16Flags) + @("-fo=$ObjDir\win16_cfg.obj",    "win\drv\drv_cfg.c"))
    Run-Tool $wcc (@($e16Flags) + @("-fo=$ObjDir\win16_vxd16.obj",  "win\drv\vxd_client16.c"))
    Run-Tool $wcc (@($e16Flags) + @("-fo=$ObjDir\win16_ini16.obj",  "win\common\ini_cfg.c"))
    Run-Tool $wcc (@($e16Flags) + @("-fo=$ObjDir\win16_dlg16.obj",  "win\common\cfg_dlg.c"))
    Run-Tool $wcc (@($e16Flags) + @("-zm", "-dSND2LPT_USER_ONLY", "-fo=$ObjDir\win16_core16.obj", "win\common\snd2lpt_core.c"))
    Run-Tool $wrc @("-r", "-bt=windows", "-iwin\common", "-iwin\drv", "-i$Watcom\h\win",
                    "-fo=$ObjDir\snd2win.res", "win\win16\snd2win.rc")
    Run-Tool $wlink @("@win\win16\snd2win.lnk")

    Write-Host "== Building SND2TRAY.EXE (Win32 PE tray app) =="
    $env:INCLUDE = "$Watcom\h;$Watcom\h\nt;$Root\win\common;$Root\win\drv"
    $env:LIB     = "$Watcom\lib386;$Watcom\lib386\nt"
    $c32Flags = @("-3s", "-mf", "-zq", "-otexan", "-wx", "-bt=nt")
    Run-Tool $wcc386 (@($c32Flags) + @("-fo=$ObjDir\tray_main.obj", "win\tray\snd2tray.c"))
    Run-Tool $wcc386 (@($c32Flags) + @("-fo=$ObjDir\tray_firmware.obj", "win\tray\firmware.c"))
    Run-Tool $wcc386 (@($c32Flags) + @("-fo=$ObjDir\tray_voxf.obj",  "common\voxf.c"))
    Run-Tool $wcc386 (@($c32Flags) + @("-fo=$ObjDir\tray_status.obj", "win\common\status.c"))
    Run-Tool $wcc386 (@($c32Flags) + @("-fo=$ObjDir\tray_ini.obj",  "win\common\ini_cfg.c"))
    Run-Tool $wcc386 (@($c32Flags) + @("-fo=$ObjDir\tray_dlg.obj",  "win\common\cfg_dlg.c"))
    Run-Tool $wcc386 (@($c32Flags) + @("-zm", "-dSND2LPT_USER_ONLY", "-fo=$ObjDir\tray_core.obj", "win\common\snd2lpt_core.c"))
    Run-Tool $wrc @("-r", "-bt=nt", "-iwin\common", "-iwin\drv", "-i$Watcom\h\nt",
                    "-fo=$ObjDir\tray.res", "win\tray\snd2tray.rc")
    Run-Tool $wlink @("@win\tray\snd2tray.lnk")

    Copy-Item -Force "win\inf\OEMSETUP.INF" (Join-Path $OutDir "OEMSETUP.INF")
    Copy-Item -Force "win\inf\SND2LPT.INF"  (Join-Path $OutDir "SND2LPT.INF")

    Write-Host "== Built artifacts in $OutDir =="
    Get-ChildItem $OutDir -File | Select-Object Name, Length | Format-Table -AutoSize
} finally {
    Pop-Location
}

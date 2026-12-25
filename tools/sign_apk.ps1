# SPDX-License-Identifier: AGPL-3.0-or-later
# tools/sign_apk.ps1 — Android 发布签名（zipalign + apksigner，v3 方案）
#
# 用法:
#   powershell -ExecutionPolicy Bypass -File tools/sign_apk.ps1 <unsigned.apk> [-Out <out.apk>]
#
# 密钥材料（全部在仓外，换机器必须带备份，丢了就无法给已装用户升级）:
#   keystore : %USERPROFILE%\.android\radio-suite-release.keystore  (alias radio-suite-release, RSA2048, 30 年)
#   password : %USERPROFILE%\.android\radio-suite-release.password.txt（也可用环境变量 RS_KS_PASS 覆盖）
#
# 注意: release 证书与 debug 证书不同签名——手机上装着 debug 版时直接 install -r 会
# INSTALL_FAILED_UPDATE_INCOMPATIBLE，需要先 adb uninstall（会清应用设置）。
param(
  [Parameter(Mandatory = $true)][string]$Apk,
  [string]$Out
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path $Apk)) { throw "找不到输入 APK: $Apk" }
if (-not $Out) { $Out = ($Apk -replace '\.apk$', '') + '-release-signed.apk' }

# build-tools：优先环境变量，其次常见 SDK 位置里最新的
$bt = $env:ANDROID_BUILD_TOOLS
if (-not $bt) {
  $bt = Get-ChildItem 'D:\Android\sdk\build-tools',
                     "$env:LOCALAPPDATA\Android\Sdk\build-tools",
                     "$env:ANDROID_HOME\build-tools" -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $bt -or -not (Test-Path "$bt\apksigner.bat")) { throw "找不到 build-tools（设 ANDROID_BUILD_TOOLS）" }

$ks = Join-Path $env:USERPROFILE '.android\radio-suite-release.keystore'
$pwFile = Join-Path $env:USERPROFILE '.android\radio-suite-release.password.txt'
if (-not (Test-Path $ks)) { throw "keystore 不存在: $ks（首次见 HANDOVER『发布签名』一节生成）" }
if (-not $env:RS_KS_PASS -and (Test-Path $pwFile)) { $env:RS_KS_PASS = (Get-Content $pwFile -Raw).Trim() }
if (-not $env:RS_KS_PASS) { throw "既无 RS_KS_PASS 环境变量也无密码文件" }

$aligned = "$Apk.aligned.tmp"
try {
  & "$bt\zipalign.exe" -f -p 4 $Apk $aligned
  if ($LASTEXITCODE) { throw "zipalign 失败 (exit=$LASTEXITCODE)" }
  & "$bt\apksigner.bat" sign --ks $ks --ks-pass 'env:RS_KS_PASS' `
      --ks-key-alias radio-suite-release --key-pass 'env:RS_KS_PASS' --out $Out $aligned
  if ($LASTEXITCODE) { throw "apksigner 签名失败 (exit=$LASTEXITCODE)" }
} finally {
  Remove-Item $aligned -Force -ErrorAction SilentlyContinue
}
& "$bt\apksigner.bat" verify --print-certs $Out | Select-Object -First 3
Write-Host "OK 已签名: $Out"

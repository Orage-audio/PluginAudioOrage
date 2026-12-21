# Orage Audio Studio Bundle - Dynamic Builder
# Impacchetta automaticamente TUTTI i .vst3 e .exe presenti in installer/stage/
# Genera:
#   - docs/download/OrageAudio-Bundle-Installer.exe
#   - docs/download/OrageAudio-Bundle-Windows.zip
#   - docs/bundle_manifest.json
# NOTA: NON esegue MAI l'installer sul PC locale (protegge i preset custom di Ableton).

$ErrorActionPreference = "Stop"

$InstallerDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RepoRoot = Split-Path -Parent $InstallerDir
$StageDir = Join-Path $InstallerDir "stage"
$ManifestPath = Join-Path $RepoRoot "BUNDLE_MANIFEST.json"
$DocsDir = Join-Path $RepoRoot "docs"
$DownloadDir = Join-Path $DocsDir "download"
$PayloadTemp = Join-Path $InstallerDir "payload_temp"
$PayloadZip = Join-Path $InstallerDir "bundle_payload.zip"
$OutputExe = Join-Path $DownloadDir "OrageAudio-Bundle-Installer.exe"
$OutputZip = Join-Path $DownloadDir "OrageAudio-Bundle-Windows.zip"
$CscPath = "C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe"

if (-not (Test-Path $ManifestPath)) {
    throw "BUNDLE_MANIFEST.json non trovato in $RepoRoot"
}
if (-not (Test-Path $StageDir)) {
    throw "Cartella installer/stage non trovata in $InstallerDir"
}
if (-not (Test-Path $CscPath)) {
    throw "Compilatore .NET C# non trovato: $CscPath"
}

$manifest = Get-Content -Raw -Encoding UTF8 $ManifestPath | ConvertFrom-Json
$bundleVersion = $manifest.bundleVersion

Write-Host "=== Orage Audio Bundle Builder v$bundleVersion ===" -ForegroundColor Yellow

# 1. Prepara cartella temporanea di staging
if (Test-Path $PayloadTemp) { Remove-Item -Recurse -Force $PayloadTemp }
if (Test-Path $PayloadZip) { Remove-Item -Force $PayloadZip }
New-Item -ItemType Directory -Force -Path $PayloadTemp | Out-Null
New-Item -ItemType Directory -Force -Path $DownloadDir | Out-Null

foreach ($sub in @("VST3", "Standalone", "Fonts")) {
    $srcSub = Join-Path $StageDir $sub
    if (Test-Path $srcSub) {
        Copy-Item -Recurse -Force $srcSub (Join-Path $PayloadTemp $sub)
    }
}

# 2. Genera bundle_info.txt per la lettura dinamica in C# 5
$infoLines = New-Object System.Collections.Generic.List[string]
$infoLines.Add("VERSION=$bundleVersion")
foreach ($p in $manifest.plugins) {
    $disp = ($p.displayName -replace '\|', '-')
    $ver = ($p.version -replace '\|', '-')
    $vst = ($p.vst3Name -replace '\|', '-')
    $exe = ($p.exeName -replace '\|', '-')
    $tag = ($p.tagline -replace '\|', '-')
    $infoLines.Add("PLUGIN=$disp|$ver|$vst|$exe|$tag")
}
$infoPath = Join-Path $PayloadTemp "bundle_info.txt"
[System.IO.File]::WriteAllLines($infoPath, $infoLines.ToArray(), [System.Text.UTF8Encoding]::new($false))

$vstFound = Get-ChildItem -Directory (Join-Path $PayloadTemp "VST3") -Filter "*.vst3" -ErrorAction SilentlyContinue
$exeFound = Get-ChildItem -File (Join-Path $PayloadTemp "Standalone") -Filter "*.exe" -ErrorAction SilentlyContinue
Write-Host ("VST3 rilevati ({0}): {1}" -f $vstFound.Count, (($vstFound | ForEach-Object { $_.Name }) -join ", ")) -ForegroundColor Cyan
Write-Host ("Standalone rilevati ({0}): {1}" -f $exeFound.Count, (($exeFound | ForEach-Object { $_.Name }) -join ", ")) -ForegroundColor Cyan

# 3. Crea bundle_payload.zip con compressione ottimale
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($PayloadTemp, $PayloadZip, [System.IO.Compression.CompressionLevel]::Optimal, $false)

Copy-Item -Force $PayloadZip $OutputZip
$zipMB = [math]::Round((Get-Item $OutputZip).Length / 1MB, 2)
Write-Host "[OK] Creato archivio ZIP: $OutputZip ($zipMB MB)" -ForegroundColor Green

# 4. Compila BundleInstaller.cs incorporando bundle_payload.zip
Push-Location $InstallerDir
try {
    $tempExe = Join-Path $InstallerDir "OrageAudio-Bundle-Installer.exe"
    if (Test-Path $tempExe) { Remove-Item -Force $tempExe }

    & $CscPath `
        /nologo `
        /utf8output `
        /target:winexe `
        /optimize+ `
        /out:"$tempExe" `
        /r:System.Windows.Forms.dll `
        /r:System.Drawing.dll `
        /r:System.IO.Compression.dll `
        /r:System.IO.Compression.FileSystem.dll `
        /resource:bundle_payload.zip,bundle_payload.zip `
        BundleInstaller.cs

    if ($LASTEXITCODE -ne 0) {
        throw "Compilazione csc.exe fallita con codice $LASTEXITCODE"
    }

    Copy-Item -Force $tempExe $OutputExe
    $exeMB = [math]::Round((Get-Item $OutputExe).Length / 1MB, 2)
    Write-Host "[OK] Compilato Installer EXE: $OutputExe ($exeMB MB)" -ForegroundColor Green

    # Comoda copia locale in C:\vst plugin\DaMA se esiste (senza eseguirlo!)
    if (Test-Path "C:\vst plugin\DaMA") {
        Copy-Item -Force $tempExe "C:\vst plugin\DaMA\OrageAudio-Bundle-Installer.exe"
        Write-Host "[OK] Copiato anche in C:\vst plugin\DaMA\OrageAudio-Bundle-Installer.exe" -ForegroundColor DarkGray
    }
}
finally {
    Pop-Location
}

# 5. Sincronizza BUNDLE_MANIFEST.json -> docs/bundle_manifest.json
Copy-Item -Force $ManifestPath (Join-Path $DocsDir "bundle_manifest.json")
Write-Host "[OK] Sincronizzato docs/bundle_manifest.json" -ForegroundColor Green

# 6. Pulizia file temporanei
if (Test-Path $PayloadTemp) { Remove-Item -Recurse -Force $PayloadTemp }
if (Test-Path $PayloadZip) { Remove-Item -Force $PayloadZip }

Write-Host ""
Write-Host "Build completata! Nessun plugin locale modificato." -ForegroundColor Green

<#
.SYNOPSIS
  Puts SmartBell on a Waveshare board, all in one go, on Windows.
  Bringt SmartBell auf ein Waveshare-Board, alles in einem Schritt, unter Windows.

.DESCRIPTION
  1. Installs Git and Python with winget, if they are missing.
  2. Installs ESP-IDF (Espressif's build tools) into C:\esp.
  3. Fetches SmartBell from GitHub (or updates it) and the third-party sources.
  4. Asks for the server address. Wi-Fi is set up on the clock itself (or in the
     app) and stored there encrypted; -NewWifi puts one Wi-Fi into this build.
  5. Finds the board on USB, saves its factory firmware once,
     builds SmartBell, flashes it and shows the clock's log.

  Running it again later updates and flashes again; installed tools are reused.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\smartbell-windows.ps1

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\smartbell-windows.ps1 -NewWifi -Server smartbell.example.workers.dev
#>
[CmdletBinding()]
param(
    [ValidateSet("waveshare-1.75c", "waveshare-1.43c")]
    [string]$Board = "waveshare-1.75c",
    [string]$Branch = "main",
    [string]$Server = "",
    [string]$Port = "",
    [string]$Root = "C:\esp",
    [switch]$NewWifi,
    [switch]$SkipBackup
)

$ErrorActionPreference = "Stop"
$IdfVersion = "v5.4.2"
$IdfDir = Join-Path $Root "esp-idf-$IdfVersion"
$RepoDir = Join-Path $Root "SmartBell"
$RepoUrl = "https://github.com/chrisotto1337/SmartBell.git"
$Steps = 7

function Say([int]$n, [string]$text) {
    Write-Host ""
    Write-Host "[$n/$Steps] $text" -ForegroundColor Cyan
}

function Info([string]$text) { Write-Host "      $text" }

function Fail([string]$text) {
    Write-Host ""
    Write-Host "Abbruch: $text" -ForegroundColor Red
    exit 1
}

# Runs a program and stops the script if it fails.
function Run([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { Fail "'$exe $($arguments -join ' ')' ist fehlgeschlagen (Code $LASTEXITCODE)." }
}

function Has([string]$command) {
    return [bool](Get-Command $command -ErrorAction SilentlyContinue)
}

# New programs land in PATH only for new windows; this window learns them here.
function Update-Path {
    $machine = [Environment]::GetEnvironmentVariable("Path", "Machine")
    $user = [Environment]::GetEnvironmentVariable("Path", "User")
    $env:Path = "$machine;$user"
}

function Install-WithWinget([string]$id, [string[]]$extra = @()) {
    if (-not (Has "winget")) {
        Fail "winget fehlt. Installiere im Microsoft Store den 'App-Installer' und starte das Skript erneut."
    }
    Info "Installiere $id (Windows fragt eventuell nach Erlaubnis) ..."
    $arguments = @("install", "--id", $id, "-e", "--source", "winget",
        "--accept-package-agreements", "--accept-source-agreements") + $extra
    & winget @arguments
    # winget also returns non-zero when the program is already there; check the result instead.
    Update-Path
}

# A string for sdkconfig: quotes and backslashes escaped.
function Kconfig([string]$value) {
    return '"' + ($value -replace '\\', '\\' -replace '"', '\"') + '"'
}

function Write-Utf8NoBom([string]$path, [string]$text) {
    [IO.File]::WriteAllText($path, $text, (New-Object Text.UTF8Encoding $false))
}

Write-Host "SmartBell fuer $Board" -ForegroundColor Green
Write-Host "Das erste Mal dauert 20 bis 40 Minuten und braucht etwa 4 GB Platz in $Root."

# ---------------------------------------------------------------------------
Say 1 "Git und Python"
if (-not (Has "git")) {
    Install-WithWinget "Git.Git"
    if (-not (Has "git")) {
        $gitCmd = "C:\Program Files\Git\cmd"
        if (Test-Path $gitCmd) { $env:Path = "$gitCmd;$env:Path" }
    }
    if (-not (Has "git")) { Fail "Git ist nicht verfuegbar. Schliesse dieses Fenster, oeffne PowerShell neu und starte das Skript noch einmal." }
}
Info "Git: $((git --version) -join ' ')"
# Windows limits paths to 260 characters unless git is told otherwise.
git config --global core.longpaths true

# Python: the "python" in a fresh Windows is often only a link to the Store, so use the py launcher.
function Find-Python {
    if (-not (Has "py")) { return $null }
    try {
        $exe = & py -3 -c "import sys; print(sys.executable)" 2>$null
        if ($LASTEXITCODE -eq 0 -and $exe) { return "$exe".Trim() }
    } catch {
        # py prints an error when no Python is installed yet
    }
    return $null
}
$python = Find-Python
if (-not $python) {
    Install-WithWinget "Python.Python.3.12" @("--override", "/quiet InstallAllUsers=0 PrependPath=1 Include_launcher=1")
    $python = Find-Python
    if (-not $python) {
        $candidate = Join-Path $env:LOCALAPPDATA "Programs\Python\Python312\python.exe"
        if (Test-Path $candidate) { $python = $candidate }
    }
    if (-not $python) { Fail "Python ist nicht verfuegbar. Schliesse dieses Fenster, oeffne PowerShell neu und starte das Skript noch einmal." }
}
$pythonDir = Split-Path $python
$env:Path = "$pythonDir;$(Join-Path $pythonDir 'Scripts');$env:Path"
Info "Python: $python"

# ---------------------------------------------------------------------------
Say 2 "ESP-IDF $IdfVersion (die Werkzeuge zum Bauen fuer den ESP32-S3)"
New-Item -ItemType Directory -Force -Path $Root | Out-Null
if (-not (Test-Path (Join-Path $IdfDir "export.ps1"))) {
    Info "Lade ESP-IDF herunter ..."
    Run "git" @("clone", "--quiet", "--branch", $IdfVersion, "--depth", "1", "--recursive", "--shallow-submodules",
        "https://github.com/espressif/esp-idf.git", $IdfDir)
}
$installedMark = Join-Path $IdfDir ".smartbell-tools-installed"
if (-not (Test-Path $installedMark)) {
    Info "Installiere die Werkzeuge fuer den ESP32-S3 ..."
    & (Join-Path $IdfDir "install.ps1") esp32s3
    if ($LASTEXITCODE -ne 0) { Fail "Die Installation von ESP-IDF ist fehlgeschlagen. Die Meldungen oben sagen, warum." }
    Set-Content -Path $installedMark -Value (Get-Date -Format o)
}
Info "Richte die Werkzeuge in diesem Fenster ein ..."
. (Join-Path $IdfDir "export.ps1")
if (-not $env:IDF_PATH -or -not (Test-Path (Join-Path $env:IDF_PATH "tools\idf.py"))) {
    Fail "ESP-IDF ist nicht eingerichtet (IDF_PATH fehlt)."
}

# idf.py through the Python that ESP-IDF set up, which works the same on every Windows.
function Idf {
    & python (Join-Path $env:IDF_PATH "tools\idf.py") @args
}

# ---------------------------------------------------------------------------
Say 3 "SmartBell von GitHub (Branch $Branch)"
if (-not (Test-Path (Join-Path $RepoDir ".git"))) {
    Run "git" @("clone", "--quiet", $RepoUrl, $RepoDir)
}
Push-Location $RepoDir
try {
    Run "git" @("fetch", "--quiet", "origin", $Branch)
    if ((git status --porcelain --untracked-files=no) -ne $null) {
        Fail "In $RepoDir wurden Dateien geaendert. Sichere oder verwirf die Aenderungen und starte erneut."
    }
    Run "git" @("checkout", "--quiet", "-B", $Branch, "origin/$Branch")
    Info "Stand: $((git log -1 --format='%h %s') -join ' ')"

    # Same as firmware/third_party/fetch.sh, which needs a Unix shell. Versions are read from there.
    $thirdParty = Join-Path $RepoDir "firmware\third_party"
    $fetchSh = Get-Content (Join-Path $thirdParty "fetch.sh") -Raw
    function Version-Of([string]$name) {
        if ($fetchSh -match "$name=(\S+)") { return $Matches[1] }
        Fail "Version von $name nicht in fetch.sh gefunden."
    }
    $sources = @(
        @{ Dir = "lvgl"; Url = "https://github.com/lvgl/lvgl"; Tag = (Version-Of "LVGL_VERSION") },
        @{ Dir = "cjson"; Url = "https://github.com/DaveGamble/cJSON"; Tag = (Version-Of "CJSON_VERSION") },
        @{ Dir = "lua"; Url = "https://github.com/lua/lua"; Tag = (Version-Of "LUA_VERSION") }
    )
    foreach ($s in $sources) {
        $target = Join-Path $thirdParty $s.Dir
        $versionFile = Join-Path $target ".version"
        if ((Test-Path $versionFile) -and ((Get-Content $versionFile -Raw).Trim() -eq $s.Tag)) { continue }
        Info "Lade $($s.Dir) $($s.Tag) ..."
        if (Test-Path $target) { Remove-Item -Recurse -Force $target }
        Run "git" @("-c", "advice.detachedHead=false", "clone", "--quiet", "--depth", "1", "--branch", $s.Tag, $s.Url, $target)
        Remove-Item -Recurse -Force (Join-Path $target ".git")
        Write-Utf8NoBom $versionFile ($s.Tag + "`n")
    }
}
finally {
    Pop-Location
}

# ---------------------------------------------------------------------------
Say 4 "WLAN und Server"
$boardDir = Join-Path $RepoDir "firmware\boards\$Board"
$wifiFile = Join-Path $boardDir "sdkconfig.wifi"
$settings = @{}
if (Test-Path $wifiFile) {
    foreach ($line in Get-Content $wifiFile) {
        if ($line -match '^(CONFIG_SMARTBELL_\w+)="(.*)"$') { $settings[$Matches[1]] = $Matches[2] -replace '\\(.)', '$1' }
    }
}
# Wi-Fi lives on the clock, encrypted. Only -NewWifi puts one into this build: the
# clock adds it as a profile and uses it. Later builds carry none and keep what is stored.
$settings["CONFIG_SMARTBELL_WIFI_SSID"] = ""
$settings["CONFIG_SMARTBELL_WIFI_PASSWORD"] = ""
if ($NewWifi) {
    $ssid = Read-Host "      WLAN-Name (genau wie am Router, Gross- und Kleinschreibung beachten)"
    $secure = Read-Host "      WLAN-Passwort (wird nicht angezeigt)" -AsSecureString
    $bstr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
    try { $password = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($bstr) }
    finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($bstr) }
    $settings["CONFIG_SMARTBELL_WIFI_SSID"] = $ssid
    $settings["CONFIG_SMARTBELL_WIFI_PASSWORD"] = $password
}
if ($Server) {
    $settings["CONFIG_SMARTBELL_SERVER"] = $Server
} elseif (-not $settings.ContainsKey("CONFIG_SMARTBELL_SERVER")) {
    $entered = Read-Host "      SmartBell-Server, z. B. smartbell.<konto>.workers.dev (Enter = noch keiner)"
    $settings["CONFIG_SMARTBELL_SERVER"] = if ($entered) { $entered.Trim() -replace '^https?://', '' -replace '/.*$', '' } else { "smartbell.example.workers.dev" }
}
$text = "# Written by smartbell-windows.ps1. May contain a Wi-Fi password: never commit this file.`n"
foreach ($key in "CONFIG_SMARTBELL_WIFI_SSID", "CONFIG_SMARTBELL_WIFI_PASSWORD", "CONFIG_SMARTBELL_SERVER") {
    $text += "$key=$(Kconfig $settings[$key])`n"
}
Write-Utf8NoBom $wifiFile $text
if ($NewWifi) {
    Info "WLAN fuer diesen Build: $($settings['CONFIG_SMARTBELL_WIFI_SSID']), Server: $($settings['CONFIG_SMARTBELL_SERVER'])"
} else {
    Info "Server: $($settings['CONFIG_SMARTBELL_SERVER']). WLAN richtest du am Wecker ein (antippen, WLAN)."
}
Info "Gespeichert nur auf diesem Rechner in $wifiFile"

# ---------------------------------------------------------------------------
Say 5 "Board am USB suchen"
if (-not $Port) {
    # Espressif's own USB id (303A): the ESP32-S3's built-in USB.
    $found = @(Get-CimInstance Win32_PnPEntity |
        Where-Object { $_.Name -match '\((COM\d+)\)' -and $_.PNPDeviceID -match 'VID_303A' } |
        ForEach-Object { if ($_.Name -match '\((COM\d+)\)') { $Matches[1] } })
    if ($found.Count -eq 1) {
        $Port = $found[0]
    } else {
        $all = @(Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match '\(COM\d+\)' } | ForEach-Object { $_.Name })
        if ($found.Count -eq 0) {
            Info "Kein ESP32-S3 gefunden. Steckt das USB-Kabel? Manche Kabel laden nur und uebertragen keine Daten."
            Info "Tipp: BOOT gedrueckt halten, USB-Kabel ab- und wieder anstecken (mit Akku vorher mit PWR ausschalten), BOOT loslassen."
        }
        if ($all.Count -gt 0) { Info "Gefundene Anschluesse: $($all -join ', ')" }
        $Port = (Read-Host "      COM-Anschluss des Boards, z. B. COM5").Trim().ToUpper()
    }
}
if ($Port -notmatch '^COM\d+$') { Fail "'$Port' ist kein COM-Anschluss." }
Info "Board an $Port"

# ---------------------------------------------------------------------------
Say 6 "Werks-Firmware sichern (nur beim ersten Mal)"
$backup = Join-Path $Root "werks-firmware-$Board.bin"
if ($SkipBackup) {
    Info "Uebersprungen."
} elseif (Test-Path $backup) {
    Info "Schon vorhanden: $backup"
} else {
    Info "Liest den ganzen Speicher des Boards. Das kann 5 bis 15 Minuten dauern ..."
    $partial = "$backup.part"
    & python -m esptool --chip esp32s3 -p $Port read_flash 0 ALL $partial
    if ($LASTEXITCODE -ne 0) {
        if (Test-Path $partial) { Remove-Item $partial }
        Fail "Sichern hat nicht geklappt. BOOT gedrueckt halten, USB-Kabel ab- und wieder anstecken (mit Akku vorher mit PWR ausschalten), BOOT loslassen und das Skript erneut starten."
    }
    Move-Item $partial $backup
    Info "Gesichert: $backup"
}

# ---------------------------------------------------------------------------
Say 7 "SmartBell bauen und aufspielen"
Push-Location $boardDir
try {
    # Fresh settings from the board's defaults plus your Wi-Fi, so changes always arrive.
    if (Test-Path "sdkconfig") { Remove-Item "sdkconfig" }
    $defaults = "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.wifi"
    if (-not (Test-Path "build")) {
        Info "Erster Build: dauert einige Minuten."
        Idf -D $defaults set-target esp32s3
        if ($LASTEXITCODE -ne 0) { Fail "set-target ist fehlgeschlagen." }
    }
    Idf -D $defaults build
    if ($LASTEXITCODE -ne 0) { Fail "Der Build ist fehlgeschlagen. Schick die letzten Zeilen oben an Claude." }
    Idf -p $Port flash
    if ($LASTEXITCODE -ne 0) {
        Info "Steht oben 'port is busy' oder 'Zugriff verweigert': ein anderes Fenster (etwa die Wecker-Ausgabe vom letzten Mal) belegt den Anschluss. Schliessen und erneut starten."
        Fail "Aufspielen hat nicht geklappt. Sonst: BOOT gedrueckt halten, USB-Kabel ab- und wieder anstecken (mit Akku vorher mit PWR ausschalten), BOOT loslassen und das Skript erneut starten."
    }
    Write-Host ""
    Write-Host "Fertig. SmartBell laeuft auf dem Board." -ForegroundColor Green
    Write-Host "Jetzt folgt das Protokoll des Weckers. Beenden mit Strg+]" -ForegroundColor Green
    Write-Host "Zurueck zur Werks-Firmware: python -m esptool --chip esp32s3 -p $Port write_flash 0 `"$backup`""
    Idf -p $Port monitor
}
finally {
    Pop-Location
}

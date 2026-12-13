<#
.SYNOPSIS
  Puts the SmartBell server online: GitHub secrets, merging the pull requests,
  deploying to Cloudflare. Windows, PowerShell.
  Bringt den SmartBell-Server online: GitHub-Secrets, Pull Requests mergen,
  Ausrollen zu Cloudflare.

.DESCRIPTION
  1. Installs the GitHub CLI if it is missing and logs you in (browser).
  2. Opens Cloudflare's token page already filled in; you click "create" and paste the token.
  3. Finds your Cloudflare account and your workers.dev address.
  4. Makes a setup code and stores the three secrets in GitHub.
  5. After asking you, merges the open SmartBell pull requests into main, oldest first.
  6. Waits until GitHub has deployed the server, and checks it answers.
  7. Offers to flash the clock again with the server address (smartbell-windows.ps1).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\smartbell-server.ps1
#>
[CmdletBinding()]
param(
    [string]$Repo = "chrisotto1337/SmartBell",
    [switch]$SkipMerge
)

$ErrorActionPreference = "Stop"
$Steps = 7

# Everything shown here also goes into a log file on the Desktop, so an error
# can be read even if the window is gone.
$LogFile = Join-Path ([Environment]::GetFolderPath("Desktop")) "SmartBell-Server-Log.txt"
try { Start-Transcript -Path $LogFile -Force | Out-Null } catch { }

# Never close the window without letting you read what happened.
function Done([int]$code) {
    try { Stop-Transcript | Out-Null } catch { }
    Write-Host ""
    if ($code -ne 0) { Write-Host "Das Protokoll liegt auf dem Desktop: SmartBell-Server-Log.txt" -ForegroundColor Yellow }
    Read-Host "Enter druecken zum Schliessen" | Out-Null
    exit $code
}
trap {
    Write-Host ""
    Write-Host "Unerwarteter Fehler: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host "Stelle: $($_.InvocationInfo.PositionMessage)" -ForegroundColor Red
    Done 1
}

function Say([int]$n, [string]$text) {
    Write-Host ""
    Write-Host "[$n/$Steps] $text" -ForegroundColor Cyan
}
function Info([string]$text) { Write-Host "      $text" }
function Fail([string]$text) {
    Write-Host ""
    Write-Host "Abbruch: $text" -ForegroundColor Red
    Done 1
}
function Has([string]$command) { return [bool](Get-Command $command -ErrorAction SilentlyContinue) }
function Update-Path {
    $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" + [Environment]::GetEnvironmentVariable("Path", "User")
}
function Ask-Yes([string]$question) {
    $answer = Read-Host "      $question [j/n]"
    return $answer -match '^(j|ja|y|yes)$'
}

# gh with a check of its exit code; output comes back as text.
function Invoke-GitHub([string[]]$arguments) {
    $ErrorActionPreference = "Continue" # gh writes notes to stderr; only the exit code counts
    $out = & gh.exe @arguments
    if ($LASTEXITCODE -ne 0) { Fail "'gh $($arguments -join ' ')' ist fehlgeschlagen." }
    return ($out -join "`n")
}

# Cloudflare API call. With -Soft it returns $null instead of stopping on an error.
function Cloudflare([string]$path, [string]$token, [switch]$Soft) {
    try {
        $response = Invoke-RestMethod -Uri "https://api.cloudflare.com/client/v4$path" -Headers @{ Authorization = "Bearer $token" }
        if ($response.success) { return $response.result }
    } catch {
        # Cloudflare answers errors with HTTP 4xx, which PowerShell turns into an exception
    }
    if ($Soft) { return $null }
    Fail "Cloudflare hat die Anfrage '$path' abgelehnt. Ist der Schluessel vollstaendig kopiert?"
}

Write-Host "SmartBell-Server einrichten fuer $Repo" -ForegroundColor Green

# ---------------------------------------------------------------------------
Say 1 "GitHub-Anmeldung"
if (-not (Has "gh.exe")) {
    if (-not (Has "winget")) { Fail "winget fehlt. Installiere im Microsoft Store den 'App-Installer' und starte erneut." }
    Info "Installiere die GitHub CLI (Windows fragt eventuell nach Erlaubnis) ..."
    & winget install --id GitHub.cli -e --source winget --accept-package-agreements --accept-source-agreements
    Update-Path
    if (-not (Has "gh.exe")) {
        $ghDir = "C:\Program Files\GitHub CLI"
        if (Test-Path $ghDir) { $env:Path = "$ghDir;$env:Path" }
    }
    if (-not (Has "gh.exe")) { Fail "Die GitHub CLI ist nicht verfuegbar. PowerShell neu oeffnen und das Skript erneut starten." }
}
$loggedIn = $false
try {
    & gh.exe auth status --hostname github.com *> $null
    $loggedIn = $LASTEXITCODE -eq 0
} catch {
    $loggedIn = $false # gh reports "not logged in" on stderr
}
if (-not $loggedIn) {
    Info "GitHub zeigt gleich einen Code (XXXX-XXXX). Merke ihn dir, druecke Enter,"
    Info "im Browser den Code eingeben und 'Authorize' bestaetigen. Fragen hier mit Enter beantworten."
    # gh writes its prompts to stderr; with "Stop" Windows PowerShell can treat that as an error.
    $ErrorActionPreference = "Continue"
    & gh.exe auth login --hostname github.com --git-protocol https --web
    $loginCode = $LASTEXITCODE
    $ErrorActionPreference = "Stop"
    if ($loginCode -ne 0) { Fail "Die Anmeldung bei GitHub hat nicht geklappt (Code $loginCode). Starte das Skript erneut." }
}
$null = Invoke-GitHub @("repo", "view", $Repo, "--json", "name")
Info "Angemeldet, Zugriff auf $Repo ist da."

# ---------------------------------------------------------------------------
Say 2 "Cloudflare-Schluessel"
$permissions = '[{"key":"workers_scripts","type":"edit"},{"key":"d1","type":"edit"},{"key":"account_settings","type":"read"},{"key":"workers_kv_storage","type":"edit"},{"key":"workers_routes","type":"edit"},{"key":"workers_ai","type":"read"}]'
$tokenUrl = "https://dash.cloudflare.com/profile/api-tokens?permissionGroupKeys=" + [Uri]::EscapeDataString($permissions) +
    "&accountId=%2A&zoneId=all&name=" + [Uri]::EscapeDataString("SmartBell deploy")
Info "Im Browser oeffnet sich Cloudflare mit einem fertig ausgefuellten Schluessel 'SmartBell deploy'."
Info "Melde dich an falls noetig, klicke unten auf 'Weiter' (Continue to summary), dann 'Token erstellen' (Create Token),"
Info "und kopiere den angezeigten Schluessel (Cloudflare zeigt ihn nur einmal)."
Start-Process $tokenUrl
$secure = Read-Host "      Schluessel hier einfuegen (Rechtsklick fuegt ein, wird nicht angezeigt)" -AsSecureString
$bstr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
try { $cfToken = ([Runtime.InteropServices.Marshal]::PtrToStringBSTR($bstr)).Trim() }
finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($bstr) }
if (-not $cfToken) { Fail "Kein Schluessel eingegeben." }
$verify = Cloudflare "/user/tokens/verify" $cfToken
if ($verify.status -ne "active") { Fail "Der Schluessel ist nicht aktiv." }
Info "Schluessel ist gueltig."

# ---------------------------------------------------------------------------
Say 3 "Cloudflare-Konto und Adresse"
$accounts = @(Cloudflare "/accounts" $cfToken)
if ($accounts.Count -eq 0) { Fail "Der Schluessel sieht kein Cloudflare-Konto." }
$account = $accounts[0]
if ($accounts.Count -gt 1) {
    for ($i = 0; $i -lt $accounts.Count; $i++) { Info "$($i + 1): $($accounts[$i].name)" }
    $pick = [int](Read-Host "      Welches Konto? Nummer")
    $account = $accounts[$pick - 1]
}
Info "Konto: $($account.name)"
$subdomain = $null
$sub = Cloudflare "/accounts/$($account.id)/workers/subdomain" $cfToken -Soft
if ($sub) { $subdomain = $sub.subdomain }
if (-not $subdomain) {
    Fail "Dein Konto hat noch keine workers.dev-Adresse. Oeffne im Cloudflare-Dashboard einmal 'Workers & Pages', dort wird sie angelegt, dann starte das Skript erneut."
}
$serverHost = "smartbell.$subdomain.workers.dev"
Info "Der Server wird erreichbar sein unter https://$serverHost"

# ---------------------------------------------------------------------------
Say 4 "Secrets bei GitHub speichern"
$bytes = New-Object byte[] 24
[Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
$setupCode = ([Convert]::ToBase64String($bytes) -replace '[+/=]', '').Substring(0, 24)
$null = Invoke-GitHub @("secret", "set", "CLOUDFLARE_API_TOKEN", "--repo", $Repo, "--body", $cfToken)
$null = Invoke-GitHub @("secret", "set", "CLOUDFLARE_ACCOUNT_ID", "--repo", $Repo, "--body", $account.id)
$null = Invoke-GitHub @("secret", "set", "SMARTBELL_SETUP_TOKEN", "--repo", $Repo, "--body", $setupCode)
$codeFile = Join-Path ([Environment]::GetFolderPath("Desktop")) "SmartBell-Einrichtungscode.txt"
Set-Content -Path $codeFile -Value @(
    "SmartBell-Einrichtungscode (nur einmal noetig, beim Anlegen der ersten Familie):",
    $setupCode,
    "",
    "Adresse: https://$serverHost"
)
Info "Gespeichert: CLOUDFLARE_API_TOKEN, CLOUDFLARE_ACCOUNT_ID, SMARTBELL_SETUP_TOKEN"
Info "Einrichtungscode fuer die App liegt auf dem Desktop: $codeFile"

# ---------------------------------------------------------------------------
Say 5 "Pull Requests nach main mergen"
if ($SkipMerge) {
    Info "Uebersprungen."
} else {
    $open = Invoke-GitHub @("pr", "list", "--repo", $Repo, "--state", "open", "--limit", "50", "--json", "number,title,headRefName,baseRefName") | ConvertFrom-Json
    # The pull requests build on each other: start at the one that targets main, then follow the chain.
    $chain = @()
    $base = "main"
    while ($true) {
        $next = @($open | Where-Object { $_.baseRefName -eq $base })
        if ($next.Count -eq 0) { break }
        if ($next.Count -gt 1) { Fail "Mehrere Pull Requests bauen auf '$base' auf. Bitte auf GitHub selbst mergen." }
        $chain += $next[0]
        $base = $next[0].headRefName
    }
    if ($chain.Count -eq 0) {
        Info "Keine offenen Pull Requests mehr, main ist aktuell."
    } else {
        foreach ($pr in $chain) { Info "#$($pr.number) $($pr.title)" }
        if (-not (Ask-Yes "Diese $($chain.Count) Pull Requests jetzt der Reihe nach in main uebernehmen?")) {
            Fail "Nichts gemergt. Die Secrets sind gespeichert; starte das Skript spaeter erneut."
        }
        foreach ($pr in $chain) {
            if ($pr.baseRefName -ne "main") { $null = Invoke-GitHub @("pr", "edit", "$($pr.number)", "--repo", $Repo, "--base", "main") }
            $merged = $false
            $ErrorActionPreference = "Continue"
            for ($try = 1; $try -le 12 -and -not $merged; $try++) {
                & gh.exe pr merge "$($pr.number)" --repo $Repo --merge
                if ($LASTEXITCODE -eq 0) { $merged = $true } else { Start-Sleep -Seconds 10 } # GitHub may still be checking
            }
            $ErrorActionPreference = "Stop"
            if (-not $merged) { Fail "#$($pr.number) liess sich nicht mergen. Auf GitHub nachsehen, dann das Skript erneut starten." }
            Info "#$($pr.number) uebernommen."
        }
    }
}

# ---------------------------------------------------------------------------
Say 6 "Warten, bis GitHub den Server ausgerollt hat (etwa 5 bis 10 Minuten)"
$mainSha = Invoke-GitHub @("api", "repos/$Repo/commits/main", "--jq", ".sha")
$runId = $null
for ($i = 0; $i -lt 30 -and -not $runId; $i++) {
    $runs = Invoke-GitHub @("run", "list", "--repo", $Repo, "--branch", "main", "--event", "push", "--limit", "10", "--json", "databaseId,headSha") | ConvertFrom-Json
    $run = @($runs | Where-Object { $_.headSha -eq $mainSha.Trim() }) | Select-Object -First 1
    if ($run) { $runId = $run.databaseId } else { Start-Sleep -Seconds 10 }
}
if (-not $runId) {
    Fail "Kein Lauf fuer main gefunden. Auf GitHub unter 'Actions' nachsehen."
}
$ErrorActionPreference = "Continue"
& gh.exe run watch "$runId" --repo $Repo --exit-status --interval 15
$watchCode = $LASTEXITCODE
$ErrorActionPreference = "Stop"
if ($watchCode -ne 0) {
    Write-Host ""
    Write-Host "Das Ausrollen ist fehlgeschlagen. Haeufigste Ursache: dem Cloudflare-Schluessel fehlt eine Berechtigung" -ForegroundColor Yellow
    Write-Host "(Workers Scripts: Edit, D1: Edit, Account Settings: Read, Workers AI: Read). Den Schluessel bei Cloudflare" -ForegroundColor Yellow
    Write-Host "ergaenzen und das Skript mit -SkipMerge erneut starten. Details: gh run view $runId --repo $Repo --log-failed" -ForegroundColor Yellow
    Done 1
}
$online = $false
for ($i = 0; $i -lt 12 -and -not $online; $i++) {
    try {
        $r = Invoke-WebRequest -Uri "https://$serverHost/" -UseBasicParsing -TimeoutSec 15
        $online = $r.StatusCode -eq 200
    } catch { Start-Sleep -Seconds 10 }
}
if (-not $online) { Fail "Ausgerollt, aber https://$serverHost antwortet noch nicht. In ein paar Minuten im Browser pruefen." }
Write-Host ""
Write-Host "Der Server laeuft: https://$serverHost" -ForegroundColor Green

# ---------------------------------------------------------------------------
Say 7 "Wecker auf den Server umstellen"
Info "Auf dem iPhone https://$serverHost oeffnen, Einrichtungscode vom Desktop eingeben, Familie anlegen."
$flash = Join-Path $PSScriptRoot "smartbell-windows.ps1"
if (Test-Path $flash) {
    if (Ask-Yes "Wecker jetzt per USB mit der Serveradresse neu aufspielen? (Board muss angesteckt sein)") {
        & powershell -ExecutionPolicy Bypass -File $flash -Server $serverHost
    } else {
        Info "Spaeter: powershell -ExecutionPolicy Bypass -File .\smartbell-windows.ps1 -Server $serverHost"
    }
} else {
    Info "Wecker neu aufspielen: powershell -ExecutionPolicy Bypass -File .\smartbell-windows.ps1 -Server $serverHost"
}
Info "Danach zeigt der Wecker einen Code. In der App: 'Wecker verbinden' und den Code eingeben."
Done 0

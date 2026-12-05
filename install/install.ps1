# VibeType installer for Windows.
#
#   irm https://raw.githubusercontent.com/harcorpindustries/VibeType/main/install/install.ps1 | iex
#
# Environment variables:
#   VIBETYPE_VERSION=v0.1.0   install a specific release (default: latest)
#   VIBETYPE_ARCHIVE=path     install from a local release zip
#   VIBETYPE_NO_SERVICE=1     do not register/start the background task
#   VIBETYPE_UNINSTALL=1      remove VibeType (same as: vibetype uninstall)
#   VIBETYPE_SKIP_VERIFY=1    install even if the download cannot be checked
#                             against its published SHA-256 (not recommended)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$Repo = 'harcorpindustries/VibeType'
$InstallDir = Join-Path $env:LOCALAPPDATA 'Programs\VibeType'
$TaskName = 'VibeType'
$Asset = 'vibetype-windows-x86_64.zip'

function Say($msg) { Write-Host "==> $msg" -ForegroundColor Cyan }

function Stop-VibeType {
  try { Stop-ScheduledTask -TaskName $TaskName -ErrorAction SilentlyContinue } catch {}
  $exe = Join-Path $InstallDir 'vibetype.exe'
  if (Test-Path $exe) { & $exe quit 2>$null | Out-Null }
  Get-Process -Name 'vibetype-service' -ErrorAction SilentlyContinue | Stop-Process -Force
  Start-Sleep -Milliseconds 300
}

function Remove-FromUserPath($dir) {
  $path = [Environment]::GetEnvironmentVariable('Path', 'User')
  if ($path) {
    $parts = $path.Split(';') | Where-Object { $_ -and ($_.TrimEnd('\') -ne $dir.TrimEnd('\')) }
    [Environment]::SetEnvironmentVariable('Path', ($parts -join ';'), 'User')
  }
}

function Uninstall-VibeType {
  Say 'Stopping VibeType'
  Stop-VibeType
  try { Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false -ErrorAction SilentlyContinue } catch {}
  Remove-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'VibeType' -ErrorAction SilentlyContinue
  Remove-FromUserPath $InstallDir
  # A file can stay locked for a moment after its process exits: retry.
  for ($i = 0; $i -lt 10 -and (Test-Path $InstallDir); $i++) {
    try { Remove-Item -Recurse -Force $InstallDir -ErrorAction Stop } catch { Start-Sleep -Milliseconds 500 }
  }
  if (Test-Path $InstallDir) { Write-Warning "Could not remove $InstallDir; delete it by hand." }
  Say "VibeType removed. Your chords are kept in $env:USERPROFILE\.config\vibetype (delete it to remove them too)."
}

if ($env:VIBETYPE_UNINSTALL -or ($args -contains '-Uninstall')) {
  Uninstall-VibeType
  return
}

if (-not [Environment]::Is64BitOperatingSystem) { throw 'VibeType needs 64-bit Windows.' }

$tmp = Join-Path ([IO.Path]::GetTempPath()) ("vibetype-" + [Guid]::NewGuid())
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
  $zip = Join-Path $tmp $Asset
  if ($env:VIBETYPE_ARCHIVE) {
    Copy-Item $env:VIBETYPE_ARCHIVE $zip
  } else {
    $version = if ($env:VIBETYPE_VERSION) { $env:VIBETYPE_VERSION } else { 'latest' }
    $url = if ($version -eq 'latest') { "https://github.com/$Repo/releases/latest/download/$Asset" }
           else { "https://github.com/$Repo/releases/download/$version/$Asset" }
    Say "Downloading $Asset"
    Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zip
    # Every release publishes a SHA-256 next to each archive: without a
    # match nothing is installed.
    if ($env:VIBETYPE_SKIP_VERIFY -eq '1') {
      Write-Warning 'VIBETYPE_SKIP_VERIFY=1: installing without checking the download'
    } else {
      try {
        $sum = (Invoke-WebRequest -UseBasicParsing -Uri "$url.sha256").Content
      } catch {
        throw "cannot download the checksum for $Asset, so the download cannot be checked (set VIBETYPE_SKIP_VERIFY=1 to install anyway)"
      }
      if ($sum -is [byte[]]) { $sum = [Text.Encoding]::ASCII.GetString($sum) }
      $expected = $sum.Trim().Split(' ')[0].Trim().ToLower()
      if ($expected -notmatch '^[0-9a-f]{64}$') { throw "the checksum file for $Asset is not a SHA-256" }
      $actual = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLower()
      if ($expected -ne $actual) { throw "checksum mismatch for $Asset" }
      Say 'Checksum OK'
    }
  }
  $x = Join-Path $tmp 'x'
  Expand-Archive -Path $zip -DestinationPath $x
  if (-not (Test-Path (Join-Path $x 'vibetype.exe'))) { throw 'archive does not contain vibetype.exe' }

  Stop-VibeType
  Say "Installing to $InstallDir"
  New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
  Copy-Item -Force -Path (Join-Path $x '*') -Destination $InstallDir -Recurse
  $self = $MyInvocation.MyCommand.Path
  if ($self -and (Test-Path $self)) { Copy-Item -Force $self (Join-Path $InstallDir 'install.ps1') }

  $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
  if (-not $userPath -or -not ($userPath.Split(';') -contains $InstallDir)) {
    [Environment]::SetEnvironmentVariable('Path', (($userPath, $InstallDir) -join ';').Trim(';'), 'User')
    $env:Path = "$env:Path;$InstallDir"
  }

  if (-not $env:VIBETYPE_NO_SERVICE) {
    $service = Join-Path $InstallDir 'vibetype-service.exe'
    try {
      $action = New-ScheduledTaskAction -Execute $service
      $trigger = New-ScheduledTaskTrigger -AtLogOn -User "$env:USERDOMAIN\$env:USERNAME"
      $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
        -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 999 `
        -RestartInterval (New-TimeSpan -Minutes 1) -MultipleInstances IgnoreNew
      $principal = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" `
        -LogonType Interactive -RunLevel Limited
      Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger `
        -Settings $settings -Principal $principal -Force | Out-Null
      Start-ScheduledTask -TaskName $TaskName
    } catch {
      Write-Warning "Task Scheduler unavailable ($($_.Exception.Message)); using the Run key instead."
      New-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'VibeType' `
        -Value "`"$service`"" -PropertyType String -Force | Out-Null
      Start-Process -FilePath $service
    }
    Say 'VibeType is running and will start automatically when you log in.'
  }
  Say 'Done. Open a new terminal and try: vibetype status  |  vibetype doctor'
} finally {
  Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}

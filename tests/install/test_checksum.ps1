# Checks that install/install.ps1 refuses an unchecked download
# (VT-REQ-SEC-003). A stand-in Invoke-WebRequest serves the release zip
# given in $env:ARCHIVE and, depending on the case, a checksum that is
# missing, wrong, not a SHA-256, or right.
$ErrorActionPreference = 'Stop'
$installer = Join-Path $PSScriptRoot '..\..\install\install.ps1'
$global:VtRealSum = (Get-FileHash -Algorithm SHA256 $env:ARCHIVE).Hash.ToLower()
$global:VtFakeSum = ''

function Invoke-WebRequest {
  param([switch]$UseBasicParsing, [string]$Uri, [string]$OutFile)
  if ($Uri.EndsWith('.sha256')) {
    switch ($global:VtFakeSum) {
      'missing' { throw 'The remote server returned an error: (404) Not Found.' }
      'wrong'   { return [pscustomobject]@{ Content = ('0' * 64) + '  x' } }
      'notsha'  { return [pscustomobject]@{ Content = 'not a checksum' } }
      'right'   { return [pscustomobject]@{ Content = "$($global:VtRealSum)  x" } }
    }
  }
  Copy-Item $env:ARCHIVE $OutFile
}

$env:VIBETYPE_VERSION = 'v0.0.0'
$env:VIBETYPE_NO_SERVICE = '1'
Remove-Item Env:VIBETYPE_ARCHIVE -ErrorAction SilentlyContinue
$dir = Join-Path $env:LOCALAPPDATA 'Programs\VibeType'
$fails = 0
foreach ($case in @(@('missing', 'cannot download the checksum'),
                    @('wrong', 'checksum mismatch'),
                    @('notsha', 'is not a SHA-256'))) {
  $global:VtFakeSum = $case[0]
  $msg = ''
  try { & $installer *>&1 | Out-Null } catch { $msg = "$_" }
  if ($msg -like "*$($case[1])*" -and -not (Test-Path (Join-Path $dir 'vibetype.exe'))) {
    Write-Host "ok   $($case[0])"
  } else {
    Write-Host "FAIL $($case[0]): '$msg'"
    $fails++
  }
}
if ($fails) { exit 1 }

# Installs auxid into .auxid in your user folder, or into $env:AUXID_HOME. Run it again to update. To remove auxid,
# delete that folder.
#
# Copyright (C) 2026 I-A-S (ias@iasoft.dev)
# Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT

# In a function, so that nothing runs if only a part of this file arrives.
function Install-Auxid {
  $ErrorActionPreference = 'Stop'
  $ProgressPreference = 'SilentlyContinue' # Drawing it makes downloads many times slower in Windows PowerShell.
  [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

  $place = if ($env:AUXID_HOME) { $env:AUXID_HOME } else { Join-Path $env:USERPROFILE '.auxid' }
  $from = if ($env:AUXID_FROM) { $env:AUXID_FROM } else { 'https://github.com/auxid-org/auxid-cli/releases/latest/download' }
  $kind = if ($env:PROCESSOR_ARCHITEW6432) { $env:PROCESSOR_ARCHITEW6432 } else { $env:PROCESSOR_ARCHITECTURE }
  if ($kind -ne 'AMD64') { throw "auxid: there is no ready-built version for Windows on $kind yet. The README says how to build it" }
  if ((Test-Path -LiteralPath $place) -and -not (Test-Path -LiteralPath "$place\bin\auxid.exe")) {
    throw "auxid: $place exists, and is not auxid"
  }

  $name = 'auxid-x64-windows'
  # Next to the old one, so that moving it is only a change of names.
  $new = "$place.new." + [IO.Path]::GetRandomFileName()
  New-Item -ItemType Directory -Path $new | Out-Null
  try {
    Write-Host "downloading $name"
    foreach ($file in "$name.zip", 'SHA256SUMS') {
      try { Invoke-WebRequest -UseBasicParsing "$from/$file" -OutFile "$new\$file" }
      catch { throw "auxid: could not download $from/$file" }
    }
    $line = Get-Content -LiteralPath "$new\SHA256SUMS" | Where-Object { $_.EndsWith(" $name.zip") }
    if (-not $line) { throw "auxid: SHA256SUMS does not have $name.zip" }
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath "$new\$name.zip").Hash -ne ($line -split ' ')[0]) {
      throw 'auxid: the download is damaged. Nothing was changed'
    }
    Expand-Archive -LiteralPath "$new\$name.zip" -DestinationPath $new
    & "$new\$name\bin\auxid.exe" --version
    if ($LASTEXITCODE -ne 0) { throw 'auxid: it does not run on this computer. Nothing was changed' }

    if (Test-Path -LiteralPath $place) {
      try { Move-Item -LiteralPath $place -Destination "$new\old" }
      catch { throw "auxid: $place is in use. Close the programs that run from it, and try again" }
    }
    try { Move-Item -LiteralPath "$new\$name" -Destination $place }
    catch {
      if (Test-Path -LiteralPath "$new\old") { Move-Item -LiteralPath "$new\old" -Destination $place }
      throw "auxid: could not write to $place. Nothing was changed"
    }
  }
  finally {
    Remove-Item -Recurse -Force -LiteralPath $new -ErrorAction SilentlyContinue
  }

  Write-Host "installed in $place"
  if (($env:PATH -split ';') -notcontains "$place\bin") {
    Write-Host 'Add it to your PATH, and open a new terminal:'
    Write-Host "  [Environment]::SetEnvironmentVariable('Path', [Environment]::GetEnvironmentVariable('Path', 'User') + ';$place\bin', 'User')"
  }
  Write-Host "Then run 'auxid doctor' to see what is missing on this computer"
}

Install-Auxid

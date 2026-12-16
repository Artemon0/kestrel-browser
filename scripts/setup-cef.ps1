$ErrorActionPreference = "Stop"

$cefDir = Join-Path $PSScriptRoot "..\third_party\cef"
if (Test-Path (Join-Path $cefDir "cmake\FindCEF.cmake")) {
  Write-Host "CEF SDK already present at $cefDir"
  exit 0
}

$thirdParty = Join-Path $PSScriptRoot "..\third_party"
New-Item -ItemType Directory -Force -Path $thirdParty | Out-Null

Write-Host "Querying latest stable CEF Windows64 minimal build..."
$idx = Invoke-RestMethod -Uri "https://cef-builds.spotifycdn.com/index.json"
$win64 = $idx.windows64.versions | Where-Object { $_.channel -eq "stable" } | Select-Object -First 1
$file = ($win64.files | Where-Object { $_.type -eq "minimal" }).name
$url = "https://cef-builds.spotifycdn.com/$file"

$archive = Join-Path $thirdParty "cef.tar.xz"
Write-Host "Downloading $url ..."
curl.exe -L -o $archive $url
if ($LASTEXITCODE -ne 0) { throw "Failed to download CEF SDK" }

Push-Location $thirdParty
try {
  cmake -E tar xJf "cef.tar.xz"
  if ($LASTEXITCODE -ne 0) { throw "Failed to extract CEF archive" }
  Remove-Item "cef.tar.xz"
  $extracted = Get-ChildItem -Directory | Where-Object { $_.Name -like "cef_binary_*" } | Select-Object -First 1
  if (-not $extracted) { throw "Extracted CEF folder not found" }
  Rename-Item $extracted.Name "cef"
} finally {
  Pop-Location
}

Write-Host "CEF SDK ready at $cefDir"

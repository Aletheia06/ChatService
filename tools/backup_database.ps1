param(
  [string]$Database = "chat_history.sqlite3",
  [string]$OutputRoot = "backups"
)

$ErrorActionPreference = "Stop"
$sqlite = Get-Command sqlite3 -ErrorAction Stop
$databasePath = (Resolve-Path -LiteralPath $Database).Path
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$repositoryRoot = (Resolve-Path -LiteralPath ".").Path
$outputRootPath = if ([System.IO.Path]::IsPathRooted($OutputRoot)) {
  [System.IO.Path]::GetFullPath($OutputRoot)
} else {
  Join-Path $repositoryRoot $OutputRoot
}
$backupDir = Join-Path $outputRootPath "db-$stamp"
New-Item -ItemType Directory -Path $backupDir -Force | Out-Null

$consistentBackup = Join-Path $backupDir "chat_history.sqlite3"
& $sqlite.Source $databasePath ".backup '$($consistentBackup.Replace("'", "''"))'"
if ($LASTEXITCODE -ne 0) {
  throw "SQLite backup failed"
}

Copy-Item -LiteralPath $databasePath -Destination (Join-Path $backupDir "chat_history.raw.sqlite3")
foreach ($suffix in @("-wal", "-shm")) {
  $sidecar = "$databasePath$suffix"
  if (Test-Path -LiteralPath $sidecar) {
    Copy-Item -LiteralPath $sidecar -Destination $backupDir
  }
}

$integrity = & $sqlite.Source $consistentBackup "PRAGMA integrity_check;"
if ($integrity -ne "ok") {
  throw "Backup integrity check failed: $integrity"
}

$hashes = @(Get-ChildItem -LiteralPath $backupDir -File |
  Get-FileHash -Algorithm SHA256)
$manifest = [ordered]@{
  created_at_utc = (Get-Date).ToUniversalTime().ToString("o")
  source_database = $databasePath
  integrity_check = $integrity
  files = @($hashes | ForEach-Object {
    [ordered]@{
      name = [System.IO.Path]::GetFileName($_.Path)
      sha256 = $_.Hash
    }
  })
}
$manifestPath = Join-Path $backupDir "manifest.json"
$manifest | ConvertTo-Json -Depth 4 |
  Set-Content -LiteralPath $manifestPath -Encoding UTF8
$manifestHash = Get-FileHash -LiteralPath $manifestPath -Algorithm SHA256
"$($manifestHash.Hash)  manifest.json" |
  Set-Content -LiteralPath (Join-Path $backupDir "manifest.sha256") -Encoding ASCII
$hashes | Format-Table -AutoSize
Write-Output "Manifest SHA256: $($manifestHash.Hash)"
Write-Output "Backup complete: $backupDir"

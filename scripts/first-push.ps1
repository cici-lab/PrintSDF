# First push to GitHub.
#
# 1) Create an EMPTY repository at https://github.com/new  (name: PrintSDF, do NOT add a README)
# 2) Run:  powershell -ExecutionPolicy Bypass -File scripts/first-push.ps1
#
# No credentials are stored on this machine (no gh CLI, no cached token), so the first push
# will ask you to sign in through the browser. That is expected and only happens once.
$ErrorActionPreference = "Stop"
$remote = "https://github.com/cici-lab/PrintSDF.git"

Push-Location (Split-Path $PSScriptRoot -Parent)
try {
  $branch = (git rev-parse --abbrev-ref HEAD).Trim()
  $existing = git remote 2>$null
  if ($existing -notcontains "origin") {
    git remote add origin $remote
    Write-Host "added remote origin -> $remote"
  } else {
    Write-Host "remote origin already set: $(git remote get-url origin)"
  }
  git push -u origin $branch
  Write-Host "`nDone. Repository: https://github.com/cici-lab/PrintSDF"
} finally {
  Pop-Location
}

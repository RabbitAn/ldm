# Prepare OpenSSL 1.1.1w x64 runtime DLLs for Qt 5.15 on Windows.
# Qt 5.15 loads libssl-1_1-x64.dll and libcrypto-1_1-x64.dll at runtime; windeployqt does NOT deploy them.
# Requires an MSVC x64 developer environment (nmake, cl). Run with pwsh:
#   pwsh -File packaging/windows/prepare_openssl.ps1 -OutputDir dist/openssl-runtime
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$OutputDir
)

$ErrorActionPreference = "Stop"
$version = "1.1.1w"
$archiveName = "openssl-$version.tar.gz"
# Official SHA256 from openssl.org/source/openssl-1.1.1w.tar.gz.sha256 and OpenSSL GitHub release asset
$expectedSha256 = "cf3098950cb4d853ad95c0841f1f9c6d3dc102dccfcacd521d93925208b76ac8"
$dllNames = @("libssl-1_1-x64.dll", "libcrypto-1_1-x64.dll")

$outFull = [System.IO.Path]::GetFullPath($OutputDir)
New-Item -ItemType Directory -Path $outFull -Force | Out-Null

$allPresent = $true
foreach ($dll in $dllNames) {
    if (-not (Test-Path (Join-Path $outFull $dll))) { $allPresent = $false }
}
if ($allPresent) {
    Write-Host "OpenSSL 1.1 runtime already exists in $outFull"
    return
}

if (-not (Get-Command nmake.exe -ErrorAction SilentlyContinue)) {
    throw "nmake.exe not found. Run inside an MSVC x64 Developer PowerShell (or after ilammy/msvc-dev-cmd)."
}

$work = Join-Path ([System.IO.Path]::GetTempPath()) ("ldm-openssl-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $work -Force | Out-Null

$oldPath = $env:Path
try {
    $archive = Join-Path $work $archiveName
    $tagName = "OpenSSL_" + ($version -replace '\.', '_')
    $urls = @(
        "https://www.openssl.org/source/$archiveName",
        "https://github.com/openssl/openssl/releases/download/$tagName/$archiveName"
    )
    $downloaded = $false
    foreach ($url in $urls) {
        Write-Host "Downloading $url"
        curl.exe -fL --connect-timeout 30 --max-time 300 --retry 4 --retry-all-errors -o $archive $url
        if ($LASTEXITCODE -eq 0 -and (Test-Path $archive)) {
            $downloaded = $true
            break
        }
    }
    if (-not $downloaded) { throw "Failed to download OpenSSL $version source archive" }

    $hash = (Get-FileHash -Algorithm SHA256 -Path $archive).Hash.ToLowerInvariant()
    if ($hash -ne $expectedSha256) {
        throw "OpenSSL archive SHA256 mismatch: got $hash, expected $expectedSha256"
    }

    $tar = Join-Path $env:WINDIR "System32\tar.exe"
    if (-not (Test-Path $tar)) { $tar = (Get-Command tar.exe -ErrorAction Stop).Source }
    & $tar -xzf $archive -C $work
    if ($LASTEXITCODE -ne 0) { throw "Failed to extract $archiveName" }
    $srcDir = Join-Path $work "openssl-$version"
    if (-not (Test-Path (Join-Path $srcDir "Configure"))) { throw "Extracted source directory not found: $srcDir" }

    # Use Strawberry Perl (native Win32 Perl); avoid MSYS Perl from Git.
    if (Test-Path "C:\Strawberry\perl\bin\perl.exe") {
        $env:Path = "C:\Strawberry\perl\bin;" + $env:Path
    }
    $perl = (Get-Command perl.exe -ErrorAction Stop).Source

    if (-not (Get-Command nasm.exe -ErrorAction SilentlyContinue)) {
        # Standard Chocolatey NASM installer puts nasm.exe in C:\Program Files\NASM (not on process PATH)
        foreach ($candidateDir in @("$env:ProgramFiles\NASM", "${env:ProgramFiles(x86)}\NASM")) {
            if (Test-Path (Join-Path $candidateDir "nasm.exe")) {
                $env:Path = "$candidateDir;" + $env:Path
                break
            }
        }
    }
    if (-not (Get-Command nasm.exe -ErrorAction SilentlyContinue)) {
        choco install nasm -y --no-progress
        if ($LASTEXITCODE -ne 0) { throw "Failed to install NASM via Chocolatey" }
        foreach ($candidateDir in @("$env:ProgramFiles\NASM", "${env:ProgramFiles(x86)}\NASM", "C:\ProgramData\chocolatey\bin")) {
            if (Test-Path (Join-Path $candidateDir "nasm.exe")) {
                $env:Path = "$candidateDir;" + $env:Path
            }
        }
    }
    if (-not (Get-Command nasm.exe -ErrorAction SilentlyContinue)) {
        throw "nasm.exe not found after Chocolatey installation (checked Program Files\NASM and chocolatey\bin)"
    }

    $buildDir = Join-Path $work "build"
    $installDir = Join-Path $work "install"
    New-Item -ItemType Directory -Path $buildDir -Force | Out-Null

    Push-Location $buildDir
    try {
        & $perl "$srcDir\Configure" --prefix="$installDir" VC-WIN64A no-tests
        if ($LASTEXITCODE -ne 0) { throw "OpenSSL Configure failed with exit code $LASTEXITCODE" }

        # Builds only libcrypto/libssl (DLL + import lib) and copies runtime DLLs to <prefix>\bin
        nmake install_runtime_libs
        if ($LASTEXITCODE -ne 0) { throw "OpenSSL nmake install_runtime_libs failed with exit code $LASTEXITCODE" }
    } finally {
        Pop-Location
    }

    foreach ($dll in $dllNames) {
        $candidate = Join-Path $installDir "bin\$dll"
        if (-not (Test-Path $candidate)) {
            $candidate = (Get-ChildItem -Path $buildDir -Recurse -Filter $dll -File -ErrorAction SilentlyContinue |
                Select-Object -First 1).FullName
        }
        if (-not $candidate -or -not (Test-Path $candidate)) {
            throw "Built OpenSSL DLL not found: $dll"
        }
        Copy-Item $candidate (Join-Path $outFull $dll) -Force
        Write-Host "Prepared $dll -> $outFull"
    }
} finally {
    $env:Path = $oldPath
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}

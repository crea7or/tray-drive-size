param(
    [switch] $Test,
    [switch] $EndToEnd,
    [switch] $PrepareOnly,
    [string] $OutputDirectory = 'build'
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$output = Join-Path $root $OutputDirectory
$null = New-Item -ItemType Directory -Path $output -Force

function Invoke-BuildTool($Program, [string[]] $Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Program exited with code $LASTEXITCODE."
    }
}

function Invoke-IsolatedTest([string] $Executable) {
    $testDirectory = [IO.Directory]::CreateDirectory(
        (Join-Path ([IO.Path]::GetTempPath()) ('TrayDriveSize-test-' + [Guid]::NewGuid().ToString('N'))))
    $copy = Join-Path $testDirectory.FullName ([IO.Path]::GetFileName($Executable))
    try {
        Copy-Item -LiteralPath $Executable -Destination $copy
        Invoke-BuildTool $copy @()
    } finally {
        [IO.File]::Delete($copy)
        [IO.File]::Delete((Join-Path $testDirectory.FullName 'TrayDriveSize.ini'))
        $testDirectory.Delete()
    }
}

# Returns the checkout commit, or nothing if the project folder is not the top of a Git checkout.
function Get-SourceCommit {
    if (!(Get-Command git -ErrorAction SilentlyContinue)) { return $null }
    # Windows PowerShell turns redirected native error output into errors under 'Stop'.
    $ErrorActionPreference = 'Continue'
    $top = & git -C $root rev-parse --show-toplevel 2>$null
    if ($LASTEXITCODE -ne 0 -or !$top) { return $null }
    $normalize = { param($path) [IO.Path]::GetFullPath("$path".Trim()).TrimEnd('\', '/') }
    if ((& $normalize $top) -ne (& $normalize $root)) { return $null }
    $head = & git -C $root rev-parse --verify --quiet HEAD 2>$null
    if ($LASTEXITCODE -ne 0 -or !$head) { return $null }
    $changes = & git -C $root status --porcelain --untracked-files=normal 2>$null
    if ($LASTEXITCODE -ne 0) { return $null }
    $commit = "$head".Trim()
    if ($changes) { $commit += ' (modified)' }
    return $commit
}

Push-Location $root
try {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $studio = Invoke-BuildTool $vswhere @('-latest', '-products', '*', '-requires',
        'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath')
    if (!$studio) { throw 'Install the Visual Studio C++ build tools with x86 support.' }
    $versionFile = Join-Path $studio 'VC\Auxiliary\Build\Microsoft.VCToolsVersion.default.txt'
    $vc = Join-Path $studio "VC\Tools\MSVC\$((Get-Content $versionFile -Raw).Trim())"
    $bin = Join-Path $vc 'bin\Hostx64\x86'
    $sdk = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'
    $sdkVersion = Get-ChildItem (Join-Path $sdk 'Include') -Directory |
        Where-Object { (Test-Path (Join-Path $_.FullName 'um\windows.h')) -and
                       (Test-Path (Join-Path $sdk "bin\$($_.Name)\x64\rc.exe")) } |
        Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
    if (!$sdkVersion) { throw 'Install a Windows SDK with headers, x86 libraries, and rc.exe.' }
    $sdkLib = Join-Path $sdk "Lib\$($sdkVersion.Name)\um\x86"
    $compiler = Join-Path $bin 'cl.exe'
    $linker = Join-Path $bin 'link.exe'
    $resourceCompiler = Join-Path $sdk "bin\$($sdkVersion.Name)\x64\rc.exe"
    $include = @((Join-Path $vc 'include'), $output)
    $include += @('shared', 'um', 'ucrt') | ForEach-Object { Join-Path $sdkVersion.FullName $_ }

    $commit = Get-SourceCommit
    if (!$commit) {
        $commit = 'unknown (not a Git checkout)'
        Write-Warning 'The source folder is not a Git checkout. About will show an unknown commit.'
    }
    Set-Content -LiteralPath (Join-Path $output 'build_commit.h') -Encoding ascii -Value (
        '#define TDS_SOURCE_COMMIT L"' + $commit + '"')
    if ($PrepareOnly) { return }

    $common = @('/nologo', '/c', '/TC', '/W4', '/WX', '/O1', '/Oi', '/Zl', '/GS', '/utf-8',
        '/arch:IA32', '/DUNICODE', '/D_UNICODE', '/DWINVER=0x0601', '/D_WIN32_WINNT=0x0601')
    $common += $include | ForEach-Object { "/I$_" }
    $objects = foreach ($source in Get-ChildItem 'src' -Filter '*.c') {
        $object = Join-Path $output ($source.BaseName + '.obj')
        Invoke-BuildTool $compiler ($common + @("/Fo$object", $source.FullName)) | Out-Host
        $object
    }
    $resource = Join-Path $output 'tray.res'
    $rcArgs = @('/nologo', '/fo', $resource)
    foreach ($path in $include) { $rcArgs += @('/i', $path) }
    Invoke-BuildTool $resourceCompiler ($rcArgs + 'src\tray.rc')

    $libraries = @((Join-Path $root 'libs\msvcrt.lib'))
    $libraries += @('kernel32', 'user32', 'gdi32', 'shell32', 'comctl32', 'comdlg32',
        'advapi32', 'ole32', 'uuid') | ForEach-Object { Join-Path $sdkLib "$_.lib" }
    $linkOptions = @('/NOLOGO', '/MACHINE:X86', '/NODEFAULTLIB', '/MANIFEST:NO',
        '/DYNAMICBASE', '/NXCOMPAT', '/SAFESEH', '/OPT:REF', '/OPT:ICF')
    $exe = Join-Path $output 'TrayDriveSize.exe'
    $map = Join-Path $output 'TrayDriveSize.map'
    $trace = Join-Path $output 'link.log'
    try {
        Invoke-BuildTool $linker ($linkOptions + @('/SUBSYSTEM:WINDOWS,6.01',
            '/ENTRY:wWinMainCRTStartup', "/OUT:$exe", "/MAP:$map", '/VERBOSE:LIB') +
            $objects + $resource + $libraries) | Set-Content -LiteralPath $trace
    } catch {
        if (Test-Path $trace) { Get-Content -LiteralPath $trace -Tail 10 | Out-Host }
        throw
    }
    Write-Host "Built $exe"
    Write-Host "Source commit: $commit"

    if ($Test) {
        $testObject = Join-Path $output 'checks.obj'
        $testExe = Join-Path $output 'checks.exe'
        Invoke-BuildTool $compiler ($common + @("/I$root\src", "/Fo$testObject", 'tests\checks.c'))
        Invoke-BuildTool $linker ($linkOptions + @('/SUBSYSTEM:CONSOLE,6.01',
            '/ENTRY:mainCRTStartup', "/OUT:$testExe", $testObject) +
            $objects + $resource + $libraries)
        Invoke-IsolatedTest $testExe
    }
    if ($EndToEnd) {
        $testObject = Join-Path $output 'end_to_end.obj'
        $testExe = Join-Path $output 'end_to_end.exe'
        $supportObjects = $objects | Where-Object { (Split-Path $_ -Leaf) -notin 'app.obj', 'drive.obj', 'size_explorer.obj' }
        Invoke-BuildTool $compiler ($common + @("/I$root\src", "/Fo$testObject", 'tests\end_to_end.c'))
        Invoke-BuildTool $linker ($linkOptions + @('/SUBSYSTEM:CONSOLE,6.01',
            '/ENTRY:mainCRTStartup', "/OUT:$testExe", $testObject) +
            $supportObjects + $resource + $libraries)
        Invoke-IsolatedTest $testExe
    }
} finally {
    Pop-Location
}

# Run in a new PowerShell process in the candidate root. No SDK installation.
param([ValidateSet('web','windows')][string]$Target='web',
      [string]$Sdk='D:\Scoop\User\apps\emscripten\current')
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..").Path
Set-Location $root
$lock=[IO.File]::Open((Join-Path (Split-Path $root) 'shinki-new-build.lock'),'OpenOrCreate','ReadWrite','None')
try {
    if($Target -eq 'windows'){
        cmake --build .local/build --config Release -j1
        if($LASTEXITCODE){throw 'Windows build failed'}
        python .shinki/package.py
        if($LASTEXITCODE){throw 'Native staging failed'}
        python .shinki/check.py
        if($LASTEXITCODE){throw 'Native ABI failed'}
        return
    }
    $em="$Sdk\upstream\emscripten"
    $env:EMSDK=$Sdk
    $env:EMSDK_PYTHON=(Get-Command python).Source
    $node=(Get-Command node).Source
    $env:PATH="$em;$Sdk\upstream\bin;$env:PATH"
    $env:EMCC_CORES=2
    $env:CMAKE_BUILD_PARALLEL_LEVEL=2
    $env:PYTHONUTF8=1
    $env:PYTHONDONTWRITEBYTECODE=1
    $env:EM_CACHE="$root\.local\em-cache"
    $env:EM_PORTS="$env:EM_CACHE\ports"
    $env:EM_CONFIG="$root\.local\emscripten-config"
    $env:TEMP="$root\.local\tmp"
    $env:TMP=$env:TEMP
    New-Item -ItemType Directory -Force $env:TEMP,"$env:EM_CACHE\sysroot\lib\pkgconfig" | Out-Null
    "LLVM_ROOT = r'$Sdk\upstream\bin'`nBINARYEN_ROOT = r'$Sdk\upstream'`nNODE_JS = [r'$node']" | Set-Content -Encoding utf8 $env:EM_CONFIG
    python "$em/emcmake.py" cmake -G Ninja -S .shinki -B .local/web -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS_RELEASE=-O1 -DNDEBUG"
    if($LASTEXITCODE){throw 'Web configuration failed'}
    cmake --build .local/web -j1
    if($LASTEXITCODE){throw 'Web build failed'}
    python .shinki/web_check.py
    if($LASTEXITCODE){throw 'Worker verification failed'}
} finally {
    $lock.Dispose()
}

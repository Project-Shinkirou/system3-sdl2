# Run in a new PowerShell process in the candidate root. No SDK installation.
param([ValidateSet('web','windows')][string]$Target='web',
      [string]$Sdk=$env:EMSDK)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..").Path
Set-Location $root
New-Item -ItemType Directory -Force "$root/.local" | Out-Null
$lock=[IO.File]::Open((Join-Path $root '.local/build.lock'),'OpenOrCreate','ReadWrite','None')
try {
    if($Target -eq 'windows'){
        $kit = if ($env:SHINKI_COREKIT_ROOT) { $env:SHINKI_COREKIT_ROOT } else { "$root/.local/kit" }
        $dest = Join-Path $root ('.local/candidate-' + [guid]::NewGuid().ToString('N'))
        python -B .shinki/local-native.py $kit x86_64-pc-windows-msvc $dest
        if($LASTEXITCODE){throw 'CoreKit staging failed'}
        python -B .shinki/check.py "$dest/artifact"
        if($LASTEXITCODE){throw 'Native ABI failed'}
        return
    }
    if (!$Sdk) { throw 'Set EMSDK or supply -Sdk for a Web build' }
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

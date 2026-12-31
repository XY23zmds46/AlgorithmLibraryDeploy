param([string]$LibraryRoot)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if($LibraryRoot) {$LibraryRoot=(Resolve-Path -LiteralPath $LibraryRoot).Path}
Push-Location $PSScriptRoot
try {
    & ./build.ps1
    Write-Output "GCC $(g++ -dumpfullversion) / C++20"
    function Test-Submission([string]$name) {
        g++ -std=c++20 -O2 -pedantic-errors "build/$name.cpp" -o "build/$name.exe"
        $out=& "./build/$name.exe"
        if($name -like 'mci*' -and ($out -join "`n") -cne '1 abab') {throw "Unexpected output from $name"}
        Write-Output "PASS $name"
    }
    function Test-Rejection([string]$name,[string[]]$options,[string]$expected) {
        $PSNativeCommandUseErrorActionPreference=$false
        $message=& ./build/deploy.exe @options 2>&1
        if($LASTEXITCODE -ne 1 -or ($message -join "`n") -notmatch $expected) {throw "Expected rejection of $name"}
        Write-Output "PASS $name"
    }
    $help=& ./build/deploy.exe --help
    if(!($help -match '--full') -or !($help -match '--root')) {throw 'Incomplete help'}
    Write-Output 'PASS help'
    & ./build/deploy.exe -i tests/sample.cpp -o build/sample.cpp --root tests
    $s=Get-Content build/sample.cpp -Raw
    if($s -match 'UnusedType|unused_member|unused_function|evaluate\(double' -or
       $s -notmatch 'unused_inside' -or $s -notmatch 'if\(x<0\) return -1;' -or
       $s -cnotmatch '\t\t};\r?\n\r?\n\t\tif\(x<0\) return -1;' -or
       $s -notmatch 'static int twice') {throw 'Pruning or formatting failed'}
    Test-Submission sample
    & ./build/deploy.exe -i tests/sample.cpp -o build/compact.cpp --root tests --width 16
    $s=Get-Content build/compact.cpp -Raw
    if($s -match 'unused_member|unused_function' -or $s -notmatch '(?m)^static int\r?\ntwice\(int x\)') {throw 'Width failed'}
    Test-Submission compact
    & ./build/deploy.exe -i tests/sample.cpp -o build/full.cpp --root tests --full --width 16
    $s=Get-Content build/full.cpp -Raw
    if($s -notmatch 'UnusedType' -or $s -notmatch 'static int twice') {throw 'Full expansion failed'}
    Test-Submission full
    & ./build/deploy.exe -i tests/dependencies.cpp -o build/deps.cpp --root tests
    if(Select-String build/deps.cpp -Pattern 'unrelated|unused_method|select_value\(double' -Quiet) {throw 'Unused dependencies'}
    Test-Submission deps
    New-Item -ItemType Directory -Force 'build/root a','build/root b' | Out-Null
    Set-Content 'build/root a/choice.h' 'constexpr int choice=1;'
    Set-Content 'build/root b/choice.h' 'constexpr int choice=2;'
    Set-Content 'build/root b/wrapper.h' '#include "choice.h"'
    foreach($first in 'a','b') {
        $second=if($first -eq 'a') {'b'} else {'a'}
        $value=if($first -eq 'a') {1} else {2}
        Set-Content build/input.cpp @('#include <wrapper.h>',"static_assert(choice==$value);",'int main() {}') -Encoding utf8BOM
        & ./build/deploy.exe -i build/input.cpp -o "build/root-$first.cpp" --root "build/root $first" --root "build/root $second"
        Test-Submission "root-$first"
    }
    Set-Content build/guard.cpp 'int main() {}'
    Test-Rejection same-file @('-i','build/guard.cpp','-o','build/guard.cpp') 'must differ'
    Test-Rejection invalid-width @('-i','build/input.cpp','-o','build/guard.cpp','--width','0') 'Invalid width'
    Set-Content 'build/root a/cycle.h' '#include "cycle.h"'
    Set-Content build/input.cpp '#include "cycle.h"'
    Test-Rejection cycle @('-i','build/input.cpp','-o','build/guard.cpp','--root','build/root a') 'Cyclic header'
    Set-Content build/input.cpp 'int main( {'
    Test-Rejection syntax @('-i','build/input.cpp','-o','build/guard.cpp','--full') 'Compilation failed'
    if((Get-Content build/guard.cpp) -cne 'int main() {}' -or (Get-ChildItem build -Filter 'guard.cpp.*.tmp.cpp*')) {throw 'Failure cleanup'}
    Write-Output 'PASS output protection and cleanup'
    if($LibraryRoot) {
        foreach($header in 'sequence.h','graph.h') {
            if(!(Test-Path -LiteralPath (Join-Path $LibraryRoot $header) -PathType Leaf)) {throw "Missing $header"}
        }
        & ./build/deploy.exe -i tests/mci.cpp -o build/mci.cpp --root $LibraryRoot
        & ./build/deploy.exe -i tests/mci.cpp -o build/mci-full.cpp --root $LibraryRoot --full
        if((Get-Item build/mci.cpp).Length -ge (Get-Item build/mci-full.cpp).Length -or
           (Select-String build/mci.cpp -Pattern 'dictionary|PrivateSequenceContent|#include <atomic>' -Quiet)) {throw 'MCI pruning failed'}
        Test-Submission mci
        Test-Submission mci-full
        & ./build/deploy.exe -i tests/graph.cpp -o build/graph.cpp --root $LibraryRoot
        if(Select-String build/graph.cpp -Pattern 'HLPP\(|DFSsimplify\(' -Quiet) {throw 'Unused flow functions'}
        Test-Submission graph
    } else {Write-Output 'SKIP AlgorithmLibrary integration (use -LibraryRoot)'}
    Write-Output 'All selected checks passed.'
} finally {Pop-Location}

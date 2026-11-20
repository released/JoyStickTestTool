param([ValidateSet('Release','Debug')][string]$Configuration='Release',
      [ValidateSet('All','Storage','UI')][string]$CaseGroup='All')
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
. 'D:/SourceCode/python/#READ_ME_FIRST#/scripts/invoke_hub_test.ps1'
$script:ownedProcesses=@()
$script:sourceManifest=@(Get-ChildItem (Join-Path $root 'src') -Recurse -File | Get-FileHash -Algorithm SHA256 | Select-Object Path,Hash)
$result=Invoke-HubOwnedTest -ProjectRoot $root -Purpose 'Native joystick contract tests, synthetic events only' -MaxBytes 100000000 -Action {
    param($run)
    $vswhere=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe'
    $vs=& $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'MSVC tools unavailable.' }
    $vcvars=Join-Path $vs 'VC/Auxiliary/Build/vcvars64.bat'
    $flags='/nologo /utf-8 /std:c++17 /W4 /WX /EHsc /DUNICODE /D_UNICODE /D_AFX_NO_MFC_CONTROLS_IN_DIALOGS /DJOYSTICK_CONTRACT_TESTS'
    if ($Configuration -eq 'Debug') { $flags+=' /Od /MTd /D_DEBUG' } else { $flags+=' /O2 /MT /DNDEBUG' }
    $sources=@('tests/joystick_contract_tests.cpp','src/core/joystick_state.cpp','src/core/rx_capture.cpp',
        'src/hid/hid_device.cpp','src/hid/hid_scan.cpp','src/log/logger.cpp','src/config/config_manager.cpp',
        'src/ui/rx_panel.cpp','src/ui/joystick_paint.cpp','src/main_frame.cpp','src/ui/device_bar.cpp')
    $arguments=($sources | ForEach-Object {'"'+(Join-Path $root $_)+'"'}) -join ' '
    $command='@echo off'+"`r`n"+'set "TEMP=%CD%"'+"`r`n"+'set "TMP=%CD%"'+"`r`n"+'call "'+$vcvars+'" >nul'+"`r`n"+
        'cl '+$flags+' '+$arguments+' /Fe:contracts.exe /link /subsystem:console hid.lib setupapi.lib msimg32.lib comctl32.lib'+"`r`n"+'exit /b %errorlevel%'+"`r`n"
    $batch=Join-Path $run.Work 'compile.bat'
    [IO.File]::WriteAllText($batch,$command,[Text.Encoding]::ASCII)
    Register-HubArtifact -Run $run -Path $batch -Producer 'native contract runner compile recipe'
    Push-Location $run.Work
    try {
        $compiler=Start-Process -FilePath $env:ComSpec -ArgumentList @('/d','/c',('"'+$batch+'"')) -WorkingDirectory $run.Work -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $run.Work 'compile.log') -RedirectStandardError (Join-Path $run.Work 'compile-error.log')
        $null=$compiler.Handle
        $script:ownedProcesses+=@{Process=$compiler;Path=$env:ComSpec;Started=$compiler.StartTime}
        Register-HubTestProcess -Run $run -ProcessId $compiler.Id
        if (!$compiler.WaitForExit(60000)) { throw 'Native contract compilation timed out.' }
        $compiler.WaitForExit()
        Get-Content (Join-Path $run.Work 'compile.log') | Out-Host
        Get-Content (Join-Path $run.Work 'compile-error.log') | Out-Host
        if ($null -eq $compiler.ExitCode -or $compiler.ExitCode -ne 0) { throw "Native contract test compile failed (exit=$($compiler.ExitCode))." }
        $test=Start-Process -FilePath (Join-Path $run.Work 'contracts.exe') -ArgumentList ('"'+$run.Work+'" '+$CaseGroup) -WorkingDirectory $run.Work -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $run.Work 'tests.log') -RedirectStandardError (Join-Path $run.Work 'tests-error.log')
        $null=$test.Handle
        $script:ownedProcesses+=@{Process=$test;Path=(Join-Path $run.Work 'contracts.exe');Started=$test.StartTime}
        Register-HubTestProcess -Run $run -ProcessId $test.Id
        if (!$test.WaitForExit(15000)) { throw 'Native contract checks timed out.' }
        $test.WaitForExit()
        Get-Content (Join-Path $run.Work 'tests.log') | Out-Host
        if ($null -eq $test.ExitCode -or $test.ExitCode -ne 0) { throw "Native contract checks failed (exit=$($test.ExitCode))." }
    } finally { Pop-Location }
} -Teardown {
    foreach($owned in $script:ownedProcesses) {
        $process=Get-Process -Id $owned.Process.Id -ErrorAction SilentlyContinue
        if ($process -and $process.Path -eq $owned.Path -and $process.StartTime -eq $owned.Started) {
            [void]$process.CloseMainWindow()
            if (!$process.WaitForExit(1000)) {
                $current=Get-Process -Id $process.Id -ErrorAction SilentlyContinue
                if ($current -and $current.Path -eq $owned.Path -and $current.StartTime -eq $owned.Started) { Stop-Process -Id $current.Id -Force }
            }
        }
    }
} -CollectArtifacts {
    param($run)
    Register-HubArtifactTree -Run $run -Producer 'native contract compiler and synthetic fixture output'
} -Evidence {
    param($run,$outcome)
    $record=[ordered]@{configuration=$Configuration;case_group=$CaseGroup;outcome=$outcome;synthetic_only=$true;
        sources=$script:sourceManifest;test_source=(Get-FileHash (Join-Path $root 'tests/joystick_contract_tests.cpp')).Hash}
    foreach($name in @('compile.log','compile-error.log','tests.log','tests-error.log')) {
        $file=Join-Path $run.Work $name
        if (Test-Path -LiteralPath $file) { $record[$name]=[IO.File]::ReadAllText($file) }
    }
    $groupSuffix=if($CaseGroup -eq 'All'){''}else{'_'+$CaseGroup}
    $record | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $root ('docs/internal/JOYSTICK_TEST_'+$Configuration+$groupSuffix+'_'+$outcome+'.json')) -Encoding UTF8
}
$result | ConvertTo-Json -Depth 5
if (!$result.Success) { exit 1 }

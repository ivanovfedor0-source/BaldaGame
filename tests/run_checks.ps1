param(
    [string]$OutputDirectory = (Join-Path $env:TEMP 'BaldaGameIntegrationChecks')
)
$ErrorActionPreference = 'Stop'
$repository = Split-Path $PSScriptRoot
$source = Join-Path $repository 'BaldaGame\BaldaGame'
$visualStudio = 'C:\Program Files\Microsoft Visual Studio\2022\Community'
$vcvars = Join-Path $visualStudio 'VC\Auxiliary\Build\vcvars64.bat'
$lines = & $env:ComSpec /d /c ('call "' + $vcvars + '" >nul && set')
if ($LASTEXITCODE -ne 0) { throw 'Cannot initialize MSVC environment' }
foreach ($line in $lines) {
    $separator = $line.IndexOf('=')
    if ($separator -gt 0) {
        [Environment]::SetEnvironmentVariable($line.Substring(0, $separator), $line.Substring($separator + 1), 'Process')
    }
}
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$common = @('/nologo', '/std:c11', '/O2', '/W4', ('/I' + $source), ('/I' + (Join-Path $repository 'glfw\include')))
# Rename only the private evaluator definition in a temporary test translation
# unit. All actual search call sites use the observer wrapper appended below.
# The normal application and benchmark compile the original bot.c unchanged.
$botText = [IO.File]::ReadAllText((Join-Path $source 'bot.c'), [Text.Encoding]::GetEncoding(1251))
$definition = 'static int evaluateMoveOnBoard('
if (($botText.Split(@($definition), [StringSplitOptions]::None).Count - 1) -ne 1) {
    throw 'Expected exactly one private evaluator definition'
}
$prototype = @'
static int evaluateMoveOnBoard(struct Cell position[BOARD_SIZE][BOARD_SIZE],
    int row, int col, unsigned char letter, int player,
    const char* additionalUsedWord, char* bestWord);
'@
$botText = $botText.Replace($definition, $prototype + [Environment]::NewLine + 'static int evaluateMoveOnBoardImplementation(')
$botText += [Environment]::NewLine + [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'bot_observer.c'))
$observedBot = Join-Path $OutputDirectory 'bot_observed.c'
[IO.File]::WriteAllText($observedBot, $botText, [Text.Encoding]::GetEncoding(1251))
$objects = @()
foreach ($file in @('dictionary', 'game', 'bot')) {
    $object = Join-Path $OutputDirectory ($file + '.obj')
    $inputFile = if ($file -eq 'dictionary') { Join-Path $PSScriptRoot 'dictionary_observer.c' } elseif ($file -eq 'bot') { $observedBot } else { Join-Path $source ($file + '.c') }
    & cl.exe @common /c $inputFile ('/Fo' + $object)
    if ($LASTEXITCODE -ne 0) { throw ('Compilation failed for ' + $file) }
    $objects += $object
}
$object = Join-Path $OutputDirectory 'integration_checks.obj'
& cl.exe @common /c (Join-Path $PSScriptRoot 'integration_checks.c') ('/Fo' + $object)
if ($LASTEXITCODE -ne 0) { throw 'Check compilation failed' }
$objects += $object
$executable = Join-Path $OutputDirectory 'integration_checks.exe'
& cl.exe /nologo @objects ('/Fe' + $executable) /link /STACK:8388608 /DEBUG:NONE
if ($LASTEXITCODE -ne 0) { throw 'Check link failed' }
Push-Location $OutputDirectory
try {
    & $executable (Join-Path $repository 'data\dictionary.txt')
    if ($LASTEXITCODE -ne 0) { throw 'Integration checks failed' }
} finally {
    Pop-Location
}

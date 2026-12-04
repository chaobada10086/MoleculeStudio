param([string]$Python, [switch]$Copy)
$ErrorActionPreference = 'Stop'
$server = Join-Path $PSScriptRoot 'moleculestudio_mcp.py'
if (-not $Python) {
    $runtime = Join-Path $env:LOCALAPPDATA 'MoleculeStudio\MCP-runtime'
    $Python = Join-Path $runtime 'Scripts\python.exe'
    $previous = Join-Path $env:LOCALAPPDATA 'MoleculeStudio\mcp-venv\Scripts\python.exe'
    if (!(Test-Path -LiteralPath $Python) -and (Test-Path -LiteralPath $previous -PathType Leaf)) {
        $Python = $previous
    }
    if (-not (Test-Path -LiteralPath $Python -PathType Leaf)) {
        if (Get-Command py -ErrorAction SilentlyContinue) {
            & py -3 -m venv $runtime | Out-Host
        } elseif (Get-Command uv -ErrorAction SilentlyContinue) {
            & uv venv --seed --python 3.12 $runtime | Out-Host
        } elseif (Get-Command python -ErrorAction SilentlyContinue) {
            & python -m venv $runtime | Out-Host
        } else {
            throw 'Install Python 3.10+ with the Windows py launcher, or uv. You can also pass -Python with the full path of an existing MCP Python environment.'
        }
        if ($LASTEXITCODE -ne 0) { throw 'Could not create the MCP Python environment.' }
    }
    & $Python -c "import importlib.util,sys; sys.exit(int(importlib.util.find_spec('mcp') is None))" 2>$null
    if ($LASTEXITCODE -ne 0) {
        & $Python -m pip install 'mcp>=1.30,<2' | Out-Host
        if ($LASTEXITCODE -ne 0) { throw 'Could not install the MCP SDK.' }
    }
}
$json = (& $Python -X utf8 $server --print-config) -join [Environment]::NewLine
if ($LASTEXITCODE -ne 0) { throw 'Could not generate a working server configuration.' }
if ($Copy) { Set-Clipboard -Value $json }
$json

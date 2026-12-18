# Run idf.py for the ZCL01M firmware with ESP-IDF 6.0.2.
# Usage (from any folder):  .\idf.ps1 build
#                           .\idf.ps1 size
# Set $env:IDF_PATH first if ESP-IDF is not installed at C:\esp\v6.0.2\esp-idf.
param([Parameter(ValueFromRemainingArguments = $true)][string[]]$IdfArgs)

$ErrorActionPreference = 'Stop'
if (-not $env:IDF_PATH) { $env:IDF_PATH = 'C:\esp\v6.0.2\esp-idf' }
$project = Join-Path $PSScriptRoot 'firmware\production'

# Load the PATH and variables that ESP-IDF's export script would set.
$exports = & py -3.13 "$env:IDF_PATH\tools\idf_tools.py" export --format key-value
foreach ($line in $exports) {
    if ($line -match '^([^=]+)=(.*)$') {
        $value = $Matches[2] -replace '%PATH%', $env:PATH
        Set-Item -Path "env:$($Matches[1])" -Value $value
    }
}

$python = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts\python.exe'
# idf.py writes notes to stderr; Windows PowerShell would treat them as errors.
$ErrorActionPreference = 'Continue'
& $python "$env:IDF_PATH\tools\idf.py" -C $project @IdfArgs
exit $LASTEXITCODE

#
# Copyright (c) 2026 Samsung Electronics Co., Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# Run explicitly during environment preparation, never from a CMake build.
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [string]$ToolsDirectory,
  [string]$Python = "python"
)
$ErrorActionPreference = "Stop"
if(-not [Environment]::Is64BitProcess)
{
  throw "QueryInterface tools require a 64-bit Python and PowerShell host."
}
& $Python -c 'import sys; assert sys.version_info >= (3, 9), "Python 3.9+ is required"'
if($LASTEXITCODE -ne 0) { throw "Python 3.9+ is required for QueryInterface generation." }
$ToolsDirectory = [IO.Path]::GetFullPath($ToolsDirectory)
$ToolsPython = Join-Path $ToolsDirectory "Scripts\python.exe"
if(-not (Test-Path -LiteralPath $ToolsPython))
{
  & $Python -m venv $ToolsDirectory
  if($LASTEXITCODE -ne 0) { throw "Failed to create the QueryInterface Python environment." }
}
# Newer VS 2022 STL headers require Clang 19+. The PyPI libclang wheel is
# still 18, so use matching LLVM 20 bindings and the ClangSharp native package.
& $ToolsPython -m pip install --disable-pip-version-check --requirement "$PSScriptRoot/query-interface-windows-requirements.txt"
if($LASTEXITCODE -ne 0) { throw "Failed to install QueryInterface Python bindings." }
$Package = Join-Path $ToolsDirectory "libclang-20.1.2.zip"
$PackageHash = "9abc7f0a31ff399d5482812b3633a8be64a21b1770f094822fb9af9eddef1e24"
if(-not (Test-Path -LiteralPath $Package) -or (Get-FileHash -LiteralPath $Package -Algorithm SHA256).Hash -ne $PackageHash)
{
  Invoke-WebRequest -Uri "https://api.nuget.org/v3-flatcontainer/libclang.runtime.win-x64/20.1.2/libclang.runtime.win-x64.20.1.2.nupkg" -OutFile $Package
}
if((Get-FileHash -LiteralPath $Package -Algorithm SHA256).Hash -ne $PackageHash)
{
  throw "QueryInterface libclang package checksum mismatch."
}
$NativeDirectory = Join-Path $ToolsDirectory "llvm-20.1.2"
Expand-Archive -LiteralPath $Package -DestinationPath $NativeDirectory -Force
$Library = Join-Path $NativeDirectory "runtimes\win-x64\native\libclang.dll"
$Generator = Join-Path $PSScriptRoot "../../scripts/dali-query-interface-generator.py"
& $ToolsPython $Generator --check-environment --libclang $Library
if($LASTEXITCODE -ne 0) { throw "QueryInterface generator environment check failed." }
$env:DALI_QUERY_INTERFACE_PYTHON = $ToolsPython
$env:DALI_QUERY_INTERFACE_LIBCLANG_FILE = $Library

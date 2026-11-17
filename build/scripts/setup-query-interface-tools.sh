#!/usr/bin/env bash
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
set -euo pipefail
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
tools_dir="${1:?Usage: setup-query-interface-tools.sh /absolute/path/to/tools}"
python="${PYTHON:-python3}"
rm -f -- "$tools_dir/.query-interface-ready"
"$python" -c 'import sys; assert sys.version_info >= (3, 9), "Python 3.9+ is required"'
# A failed venv creation can leave a Python executable without pip.
if [[ ! -x "$tools_dir/bin/python" ]] || ! "$tools_dir/bin/python" -m pip --version >/dev/null 2>&1; then
  "$python" -m venv "$tools_dir" || {
    echo 'Install the venv package for your Python (Ubuntu: python3-venv).' >&2
    exit 1
  }
fi
"$tools_dir/bin/python" -m pip install --disable-pip-version-check \
  --requirement "$script_dir/query-interface-requirements.txt"
"$tools_dir/bin/python" "$script_dir/../../scripts/dali-query-interface-generator.py" --check-environment
# Only a verified environment may be selected automatically by dali_env.
touch "$tools_dir/.query-interface-ready"

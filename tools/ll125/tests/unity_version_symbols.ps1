# SPDX-License-Identifier: GPL-2.0-or-later
# Match bake_check/unity_api.ps1 for a Hub version, Editor path or Data path.
param([Parameter(Mandatory)][string]$VersionPath)
if ($VersionPath -match '6000\.([0-9]+)\.') {
    'UNITY_2023_1_OR_NEWER'
    'UNITY_6000_0_OR_NEWER'
    if ([int]$Matches[1] -ge 5) { 'UNITY_6000_5_OR_NEWER' }
}

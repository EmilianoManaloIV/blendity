# 1341 Include Godot script identifiers in the Live Link package

PR #556 failed cross-platform package validation on four missing Godot script identifiers. This fix belongs to the approved Live Link packaging scope.

Use only the matching native disposable room import for the four new catalog, display, synchronization and path scripts. Keep all existing identifiers unchanged. Compare the script sources, check unique IDs across the plugin, verify the metadata and run the same joined package build as CI on an isolated tracked export.
Independent tests verified byte-exact native matches, 29 unique plugin IDs and all 59 plugin paths in the ZIP. An independent reviewer approved. A clean Git tree export passed the joined bridge build and metadata check.

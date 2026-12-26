# Unity frozen-frame display diagnostics CPU checks

The cases come from [task 1369](../../../docs/tasks/1369-unity-display.md).

1. A same-camera Linear HDR calibration must accept dark, neutral, colored and HDR references through native float and sRGB-byte checks. A deliberate gain mismatch and nonfinite samples must fail. The editor must restore its camera and render state on failure.
2. Each ordered shot, Mansion 0 then 66, must use one 1920x1080 mono native float render. Unknown or ineligible pipeline, post-processing, anti-aliasing, jitter, render scaling, dynamic resolution, or multisampling must fail closed. The ordinary capture route keeps its existing behavior.
3. The RGB32F_LE payload must preserve the original samples in top-left order. Display bytes at explicit gain one must follow clamp, sRGB transfer, and nearest-byte quantization. Invalid or mismatched payloads must fail. The versioned receipt must bind calibrated controls, shot identity, and payload hashes. Output must not overwrite existing evidence or imply a lock.

A live Unity editor is required to verify what the render pipeline actually applies, shader and readback behavior, render count, state restoration, and repeat captures. CPU checks target the shared diagnostic logic and its rejection paths.

Run the checks from the repository root with the .NET 8 SDK.

```powershell
$env:DOTNET_GENERATE_ASPNET_CERTIFICATE = 'false'
dotnet run --project tests/ll125/display1369/DisplayCpuChecks.csproj --configuration Release
```

The project compiles the production `FrozenDisplay.cs` directly with no Unity editor or NuGet packages. The fixture checks both sides of all 255 output quantization boundaries, the transfer threshold, saturation, and an asymmetric 2×2 image. The native RGB export and receipt serialization still need an editor run.

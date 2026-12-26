// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Blendity.LiveLink;

internal static class Program
{
    // Independent Standard-to-sRGB reference bytes for dark, neutral, colored,
    // and over-range patches. Build the scene-linear input using the inverse.
    static readonly int[] Standard = { 5, 5, 5, 118, 118, 118, 64, 128, 192, 255, 255, 0 };
    static readonly int[] GainTwo = { 10, 10, 10, 162, 162, 162, 90, 176, 255, 255, 255, 0 };

    static float InverseSrgb(double code)
    {
        double value = code / 255;
        return (float)(value <= 0.04045 ? value / 12.92 : Math.Pow((value + 0.055) / 1.055, 2.4));
    }

    static float[] ReferenceSamples()
    {
        var samples = Standard.Select(code => InverseSrgb(code)).ToArray();
        samples[9] = 1.6479406f;
        return samples;
    }

    static byte[] Raw(params float[] samples)
    {
        var bytes = new byte[samples.Length * sizeof(float)];
        for (int index = 0; index < samples.Length; ++index)
            BinaryPrimitives.WriteSingleLittleEndian(bytes.AsSpan(index * sizeof(float)), samples[index]);
        return bytes;
    }

    static void Equal<T>(T expected, T actual) where T : IEquatable<T>
    {
        if (!expected.Equals(actual))
            throw new Exception($"Expected {expected}, got {actual}.");
    }

    static void Sequence<T>(IEnumerable<T> expected, IEnumerable<T> actual)
    {
        if (!expected.SequenceEqual(actual))
            throw new Exception($"Expected [{string.Join(", ", expected)}], got [{string.Join(", ", actual)}].");
    }

    static void Rejected(string name, Action action)
    {
        try { action(); }
        catch (InvalidDataException) { return; }
        throw new Exception($"Invalid input accepted: {name}.");
    }

    static void CalibratesDarkNeutralColoredAndHdrPatches()
    {
        var samples = ReferenceSamples();
        for (int index = 0; index < samples.Length; ++index)
            Equal(true, Math.Abs(samples[index] - FrozenDisplay.Input(index)) <= 0.00001f);
        var display = FrozenDisplay.Calibrate(samples);
        Equal(0, display.exposure_ev);
        Equal(1d, display.gain);
        Equal("Standard-sRGB", display.view);
        Equal("gain,clamp01,sRGB,round8", display.order);
        Sequence(samples, display.measured);
        Sequence(Standard, display.encoded);
        Sequence(GainTwo, display.doubleGain);
    }

    static void RejectsWrongGainAndInvalidCalibration()
    {
        var samples = ReferenceSamples();
        Rejected("two times gain", () => FrozenDisplay.Calibrate(samples.Select(sample => sample * 2).ToArray()));
        Rejected("half gain", () => FrozenDisplay.Calibrate(samples.Select(sample => sample * 0.5f).ToArray()));
        var clipped = (float[])samples.Clone();
        clipped[9] = 1;
        Rejected("HDR lost despite identical output bytes", () => FrozenDisplay.Calibrate(clipped));
        var wrong = (float[])samples.Clone();
        wrong[3] += 0.00002f;
        Rejected("linear mismatch smaller than one output byte", () => FrozenDisplay.Calibrate(wrong));
        wrong = (float[])samples.Clone();
        (wrong[6], wrong[8]) = (wrong[8], wrong[6]);
        Rejected("swapped red and blue", () => FrozenDisplay.Calibrate(wrong));
        Rejected("missing samples", () => FrozenDisplay.Calibrate(null));
        Rejected("short samples", () => FrozenDisplay.Calibrate(samples[..^1]));
        Rejected("overlong samples", () => FrozenDisplay.Calibrate(samples.Append(0f).ToArray()));
        foreach (float invalid in new[] { float.NaN, float.PositiveInfinity, float.NegativeInfinity })
        {
            wrong = (float[])samples.Clone();
            wrong[0] = invalid;
            Rejected($"native sample {invalid}", () => FrozenDisplay.Calibrate(wrong));
        }
    }

    static void DerivesDisplayWithoutMutatingTopLeftRaw()
    {
        var display = FrozenDisplay.Calibrate(ReferenceSamples());
        var raw = Raw(InverseSrgb(64), InverseSrgb(128), InverseSrgb(192), 2, 1, -0.25f,
                      0, InverseSrgb(5), InverseSrgb(118), 1, InverseSrgb(50), InverseSrgb(232));
        var snapshot = (byte[])raw.Clone();
        Sequence(new byte[] { 0, 5, 118, 255, 50, 232, 64, 128, 192, 255, 255, 0 },
                 display.BottomUp(raw, 2, 2));
        Sequence(snapshot, raw);
    }

    static void TransfersAndRoundsAcrossEveryOutputBoundary()
    {
        var display = FrozenDisplay.Calibrate(ReferenceSamples());
        var channels = new List<float> { float.MinValue, 0, 0.0031307f, 0.0031308f, 0.0031309f, float.MaxValue };
        var expected = new List<byte> { 0, 0, 10, 10, 10, 255 };
        for (int code = 0; code < 255; ++code)
        {
            channels.Add(InverseSrgb(code + 0.49));
            channels.Add(InverseSrgb(code + 0.51));
            expected.Add((byte)code);
            expected.Add((byte)(code + 1));
        }
        Sequence(expected, display.BottomUp(Raw(channels.ToArray()), channels.Count / 3, 1));
    }

    static void RejectsUnknownControlsAndInvalidRawFrames()
    {
        var display = FrozenDisplay.Calibrate(ReferenceSamples());
        var good = Raw(0.1f, 0.2f, 0.3f);
        display.exposure_ev = 1;
        Rejected("nonzero EV", () => display.BottomUp(good, 1, 1));
        display.exposure_ev = 0;
        display.gain = 2;
        Rejected("gain two", () => display.BottomUp(good, 1, 1));
        display.gain = double.NaN;
        Rejected("nonfinite gain", () => display.BottomUp(good, 1, 1));
        display.gain = 1;
        display.view = "Unknown";
        Rejected("unknown view", () => display.BottomUp(good, 1, 1));
        display.view = "Standard-sRGB";
        display.order = "gain,sRGB,clamp01,round8";
        Rejected("wrong stage order", () => display.BottomUp(good, 1, 1));
        display.order = "gain,clamp01,sRGB,round8";

        Rejected("zero width", () => display.BottomUp(good, 0, 1));
        Rejected("negative height", () => display.BottomUp(good, 1, -1));
        Rejected("dimension product overflow", () => display.BottomUp(good, int.MaxValue, int.MaxValue));
        Rejected("missing bytes", () => display.BottomUp(null, 1, 1));
        Rejected("truncated RGB32F_LE", () => display.BottomUp(good[..^1], 1, 1));
        Rejected("extra bytes", () => display.BottomUp(good.Append((byte)0).ToArray(), 1, 1));
        foreach (float invalid in new[] { float.NaN, float.PositiveInfinity, float.NegativeInfinity })
            Rejected($"raw channel {invalid}", () => display.BottomUp(Raw(0, invalid, 1), 1, 1));
    }

    static void RequiresOneAppliedRendererAcrossClearsAndShot()
    {
        var asset = new object();
        var renderer = new Version(1, 0);
        var replacement = new Version(1, 0); // Same value and asset, different renderer instance.
        string[] passes = { "dark clear", "neutral clear", "colored clear", "HDR clear", "scene shot" };

        var route = new FrozenRoute(asset);
        for (int index = 0; index < passes.Length; ++index)
            route.Observe(asset, renderer, renderer);

        for (int index = 1; index < passes.Length; ++index)
        {
            var switchedRoute = new FrozenRoute(asset);
            for (int clear = 0; clear < index; ++clear)
                switchedRoute.Observe(asset, renderer, renderer);
            Rejected($"same-asset renderer switch on {passes[index]}",
                     () => switchedRoute.Observe(asset, replacement, replacement));
        }

        var firstClear = new FrozenRoute(asset);
        Rejected("first clear applied a different renderer from the camera selection",
                 () => firstClear.Observe(asset, renderer, replacement));
        Rejected("first clear renderer is unknown", () => firstClear.Observe(asset, renderer, null));
        Rejected("shot changed the pipeline asset", () => route.Observe(new object(), renderer, renderer));
    }

    static void RejectsJitterEvenWhenUrpProjectionMatricesAgree()
    {
        FrozenRoute.CheckElement(0.125f, 0.125f, 0.125f, -2f);
        Rejected("URP inherited a camera-side projection offset",
                 () => FrozenRoute.CheckElement(0.125f, 0.125f, 0f, -2f));
        Rejected("URP itself applied projection jitter",
                 () => FrozenRoute.CheckElement(0.125f, 0f, 0f, -2f));
    }

    static void RejectsNonfiniteProjectionAndView()
    {
        foreach (float invalid in new[] { float.NaN, float.PositiveInfinity, float.NegativeInfinity })
        {
            Rejected($"applied projection {invalid}", () => FrozenRoute.CheckElement(invalid, 0f, 0f, 1f));
            Rejected($"URP baseline {invalid}", () => FrozenRoute.CheckElement(0f, invalid, 0f, 1f));
            Rejected($"camera baseline {invalid}", () => FrozenRoute.CheckElement(0f, 0f, invalid, 1f));
            Rejected($"all projection values {invalid}",
                     () => FrozenRoute.CheckElement(invalid, invalid, invalid, 1f));
            Rejected($"applied view {invalid}", () => FrozenRoute.CheckElement(0f, 0f, 0f, invalid));
        }
    }

    static int Main()
    {
        Action[] cases = {
            CalibratesDarkNeutralColoredAndHdrPatches,
            RejectsWrongGainAndInvalidCalibration,
            DerivesDisplayWithoutMutatingTopLeftRaw,
            TransfersAndRoundsAcrossEveryOutputBoundary,
            RejectsUnknownControlsAndInvalidRawFrames,
            RequiresOneAppliedRendererAcrossClearsAndShot,
            RejectsJitterEvenWhenUrpProjectionMatricesAgree,
            RejectsNonfiniteProjectionAndView
        };
        int failures = 0;
        foreach (var check in cases)
        {
            try
            {
                check();
                Console.WriteLine($"PASS {check.Method.Name}");
            }
            catch (Exception error)
            {
                ++failures;
                Console.Error.WriteLine($"FAIL {check.Method.Name}: {error.Message}");
            }
        }
        Console.WriteLine($"{cases.Length - failures}/{cases.Length} checks passed");
        return failures == 0 ? 0 : 1;
    }
}

// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;

namespace Blendity.LiveLink
{
    // A pipeline asset can contain multiple renderers. Bind the instance that
    // actually executed the first clear, including on all subsequent passes.
    internal sealed class FrozenRoute
    {
        readonly object pipeline;
        object renderer;

        internal FrozenRoute(object pipeline)
        {
            this.pipeline = pipeline ?? throw new InvalidDataException("Missing URP pipeline.");
        }

        internal void Observe(object asset, object selected, object applied)
        {
            if (!ReferenceEquals(asset, pipeline) || applied == null || !ReferenceEquals(selected, applied) ||
                (renderer != null && !ReferenceEquals(renderer, applied)))
                throw new InvalidDataException("Calibrated URP renderer changed.");
            renderer = applied;
        }

        // URP can inherit an offset already present on the camera. Both
        // pipeline matrices then agree even though the camera was jittered.
        internal static void CheckElement(float projection, float urpBase, float cameraBase, float view)
        {
            if (!float.IsFinite(projection) || !float.IsFinite(view) ||
                projection != urpBase || projection != cameraBase)
                throw new InvalidDataException("Unverified camera projection or view.");
        }
    }

    // Only the diagnostic route uses this transform. The PNG encoder receives
    // already quantized bytes, never a second camera image.
    [Serializable]
    internal sealed class FrozenDisplay
    {
        public int exposure_ev;
        public double gain;
        public string view = "Standard-sRGB", order = "gain,clamp01,sRGB,round8";
        public float[] measured = new float[12];
        public int[] encoded = new int[12], doubleGain = new int[12];

        // Linear values for dark 5, neutral 118, RGB 64/128/192 and an
        // over-range red with white and black endpoints. Independent byte oracles.
        static readonly float[] Reference = {
            .001517635f, .001517635f, .001517635f, .18116424f, .18116424f, .18116424f,
            .05126946f, .2158605f, .5271151f, 1.6479406f, 1, 0
        };
        static readonly int[] Standard = { 5,5,5, 118,118,118, 64,128,192, 255,255,0 };
        static readonly int[] Doubled = { 10,10,10, 162,162,162, 90,176,255, 255,255,0 };

        internal static float Input(int channel) => Reference[channel];

        static byte Encode(float value, double multiplier)
        {
            if (!float.IsFinite(value)) throw new InvalidDataException("Nonfinite scene-linear channel.");
            double x = Math.Min(1, Math.Max(0, value * multiplier));
            double s = x <= .0031308 ? x * 12.92 : 1.055 * Math.Pow(x, 1.0 / 2.4) - .055;
            return (byte)(s * 255 + .5);
        }

        internal static FrozenDisplay Calibrate(float[] samples)
        {
            if (samples == null || samples.Length != Reference.Length)
                throw new InvalidDataException("Incomplete URP calibration.");
            var result = new FrozenDisplay { exposure_ev = 0 };
            result.gain = Math.Pow(2, result.exposure_ev);
            for (int i = 0; i < samples.Length; ++i)
            {
                float sample = result.measured[i] = samples[i];
                result.encoded[i] = Encode(sample, result.gain);
                result.doubleGain[i] = Encode(sample, 2 * result.gain);
                if (Math.Abs(sample - Reference[i]) > .00001f ||
                    result.encoded[i] != Standard[i] || result.doubleGain[i] != Doubled[i])
                    throw new InvalidDataException("Unexpected native gain or output transfer at channel " + i);
            }
            return result;
        }

        internal byte[] BottomUp(byte[] rgb, int width, int height)
        {
            if (exposure_ev != 0 || gain != 1 || view != "Standard-sRGB" ||
                order != "gain,clamp01,sRGB,round8" || !BitConverter.IsLittleEndian ||
                width <= 0 || height <= 0 || (long)width * height > 8388608 ||
                rgb == null || rgb.Length != width * height * 12)
                throw new InvalidDataException("Invalid frozen display route.");
            var bytes = new byte[rgb.Length / 4];
            int row = width * 3;
            for (int y = 0; y < height; ++y)
                for (int i = 0; i < row; ++i)
                    bytes[(height - 1 - y) * row + i] = Encode(BitConverter.ToSingle(rgb, (y * row + i) * 4), gain);
            return bytes;
        }
    }
}

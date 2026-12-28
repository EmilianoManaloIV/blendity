// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.Collections.Generic;

namespace Blendity.LiveLink
{
    // 1066 enum order. The returned scalar is lux, candela or luminance (cd/m²).
    // Built-in and URP intensity are approximations, never a measurement of the rendered frame.
    public static class Photometry
    {
        public static bool TryIntensity(int kind, int unit, int assumed, float value,
                                        float width, float height, out float intensity)
        {
            intensity = 0;
            if (!(value >= 0 && value <= float.MaxValue && width > 0 && width <= float.MaxValue &&
                  height > 0 && height <= float.MaxValue) || (unit != 0 && assumed != 0))
                return false;
            if (unit == 0)
                unit = assumed;
            double result = value;
            switch (kind)
            {
                case 0: if (unit != 1) return false; break;
                case 1:
                    if (unit == 3) result /= 4 * Math.PI;
                    else if (unit != 2) return false;
                    break;
                case 2: if (unit != 2) return false; break;
                case 3:
                case 4:
                    // Unity discs have one radius. Never silently turn an ellipse into a circle.
                    if (kind == 4 && width != height) return false;
                    double area = (double)width * height * (kind == 4 ? Math.PI / 4 : 1);
                    if (unit == 3) result /= Math.PI * area;
                    else if (unit != 4) return false;
                    break;
                default: return false;
            }
            if (result > float.MaxValue) return false;
            intensity = (float)result;
            return true;
        }

        internal static float Number(Dictionary<string, object> j, string key, float min = 0, float max = float.MaxValue)
        {
            double value = j.GetNumber(key, double.NaN);
            if (!(value >= min && value <= max)) throw new FormatException(key);
            return (float)value;
        }

        internal static int Code(Dictionary<string, object> j, string key, int max)
        {
            double value = j.GetNumber(key, double.NaN);
            if (!(value >= 0 && value <= max && value == Math.Truncate(value))) throw new FormatException(key);
            return (int)value;
        }

        internal static float Element(List<object> list, int i)
        {
            if (!(list[i] is double d && Math.Abs(d) <= float.MaxValue)) throw new FormatException("sample");
            return (float)d;
        }
    }
}

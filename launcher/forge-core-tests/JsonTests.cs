using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace Shrine {
    static partial class Verify {
        // The old Windows app compiles this with the serializer of the .NET Framework, the core with its own one (Json.cs).
        // Both have to give the same expected texts, so both write and read every file the same way.
        static void JsonTests(string temp) {
            Func<object, string> write = v => new JavaScriptSerializer().Serialize(v);
            var file = new Dictionary<string, object> {
                { "schema", 1 }, { "label", "Tom & \"Jerry\" <1>\u00fc\u65e5\u672c" }, { "path", "C:\\Games\\Nioh3\\it's" }, { "on", true }, { "none", null }, { "bytes", 5000000000L }, { "scale", 0.1 }, { "whole", 2.0 },
                { "list", new object[] { "a", 1, false, new Dictionary<string, object>() } }, { "names", new List<string> { "x", "y" } }, { "map", new SortedDictionary<string, bool> { { "b", true }, { "a", false } } }
            };
            Check(write(file) == "{\"schema\":1,\"label\":\"Tom \\u0026 \\\"Jerry\\\" \\u003c1\\u003e\u00fc\u65e5\u672c\",\"path\":\"C:\\\\Games\\\\Nioh3\\\\it\\u0027s\",\"on\":true,\"none\":null,\"bytes\":5000000000,\"scale\":0.1,\"whole\":2,"
                + "\"list\":[\"a\",1,false,{}],\"names\":[\"x\",\"y\"],\"map\":{\"a\":false,\"b\":true}}", "JSON: a settings file is written the way it always was");
            Check(write("\0\u0001\u001f\r\n\t\b\f\u007f\u0085\u2028\u2029/'") == "\"\\u0000\\u0001\\u001f\\r\\n\\t\\b\\f\u007f\\u0085\\u2028\\u2029/\\u0027\"", "JSON: control characters");
            var numbers = new object[] { 0.0, -0.0, 1e21, 1e-7, 1.0 / 3, 0.1 + 0.2, double.MaxValue, 123456789012345680.0, 0.1f, 1f / 3, 1.10m, int.MinValue, ulong.MaxValue, (byte)7 };
            Check(write(numbers) == "[0,0,1E+21,1E-07,0.33333333333333331,0.30000000000000004,1.7976931348623157E+308,1.2345678901234568E+17,0.1,0.333333343,1.10,-2147483648,18446744073709551615,7]", "JSON: numbers: " + write(numbers));
            Check(write(new DateTime(2026, 12, 22, 3, 4, 5, 678, DateTimeKind.Utc)) == "\"\\/Date(1797908645678)\\/\"" && write(new Guid("0f8fad5b-d9cb-469f-a165-70867728950e")) == "\"0f8fad5b-d9cb-469f-a165-70867728950e\"" && write(DayOfWeek.Friday) == "5", "JSON: a date, an id, a choice");

            Func<string, string> read = text => Shape(new JavaScriptSerializer().DeserializeObject(text));
            Check(read(" { \"a\" : [ 1 , 2.50, 1e3, 5000000000, 99999999999999999999, -0.5 ], 'b' : 'it\\'s \\u00fc\\/', c : null, \"d\":{\"e\":true,\"e\":false} } ")
                == "{a=[Int32 1,Decimal 2.50,Double 408f400000000000,Int64 5000000000,Decimal 99999999999999999999,Decimal -0.5],b='it's \u00fc/',c=null,d={e=Boolean False}}", "JSON: what is read has the same types: " + read("[1,2.50,1e3]"));
            Check(read("\"\\/Date(1797908645678)\\/\"") == "DateTime 12/22/2026 03:04:05" && read("") == "null" && read("[]") == "[]", "JSON: a date, nothing, an empty list");
            foreach (string bad in new[] { "{", "[1,]", "[1", "{\"a\"}", "{\"a\":1", "\"x", "tru", "{\"a\":1}x", "\"\\x\"", "[,1]", "{:1}" })
                Check(ErrorOf(() => new JavaScriptSerializer().DeserializeObject(bad)) != null, "JSON: a broken file is refused: " + bad);
            Check(ErrorOf(() => write(new string('x', 2097152))) != null && ErrorOf(() => write(new string('x', 2097100))) == null, "JSON: the longest text");

            // Many made-up values, the same ones every time.
            var all = new StringBuilder();
            uint seed = 12345;
            for (int i = 0; i < 10000; i++) {
                string text = write(AnyValue(ref seed, 0));
                all.Append(text).Append('\n').Append(read(text)).Append('\n');
            }
            string made = all.ToString();
            if (Environment.GetEnvironmentVariable("FORGE_JSON_OUT") != null) System.IO.File.WriteAllText(Environment.GetEnvironmentVariable("FORGE_JSON_OUT"), made, new UTF8Encoding(false));
            string hash;
            using (var sha = SHA256.Create()) hash = BitConverter.ToString(sha.ComputeHash(new UTF8Encoding(false).GetBytes(made))).Replace("-", "").Substring(0, 16);
            Check(hash == "563E5CD80B3DC0DA", "JSON: 10000 made-up values are written and read the same by both: " + hash);
        }

        static string Shape(object v) {
            if (v == null) return "null";
            if (v is string) return "'" + v + "'";
            var list = v as object[];
            if (list != null) return "[" + string.Join(",", list.Select(Shape).ToArray()) + "]";
            var dict = v as Dictionary<string, object>;
            if (dict != null) return "{" + string.Join(",", dict.Select(e => e.Key + "=" + Shape(e.Value)).ToArray()) + "}";
            // the two systems print a double in their own ways; its bits are what counts
            if (v is double) return "Double " + BitConverter.DoubleToInt64Bits((double)v).ToString("x");
            return v.GetType().Name + " " + ((IConvertible)v).ToString(CultureInfo.InvariantCulture);
        }

        static uint Dice(ref uint seed, uint sides) {
            seed = unchecked(seed * 1664525 + 1013904223);
            return (seed >> 8) % sides;
        }

        static object AnyValue(ref uint seed, int depth) {
            uint kind = Dice(ref seed, depth > 3 ? 8u : 10u);
            if (kind == 0) return null;
            if (kind == 1) return Dice(ref seed, 2) == 0;
            if (kind == 2) return (int)Dice(ref seed, 1u << 23) - (1 << 22);
            if (kind == 3) return (long)Dice(ref seed, 1u << 23) * 1000003L * 977L;
            if (kind == 4) return (Dice(ref seed, 1u << 23) - 4000000.0) / (Dice(ref seed, 5000) + 1.0) * Math.Pow(10, (int)Dice(ref seed, 40) - 20);
            if (kind == 5 && Dice(ref seed, 2) == 0) return ((long)Dice(ref seed, 1u << 23) * (1 << 21) + Dice(ref seed, 1u << 21)) / (double)(1 << (int)Dice(ref seed, 16));  // often exactly between two short ones
            if (kind == 5) return (decimal)Dice(ref seed, 1u << 20) / 1000m;
            if (kind == 6) return (float)Dice(ref seed, 1u << 20) / 7f;
            if (kind == 7) return AnyText(ref seed);
            uint count = Dice(ref seed, 5);
            if (kind == 8) {
                var list = new List<object>();
                for (int i = 0; i < count; i++) list.Add(AnyValue(ref seed, depth + 1));
                return list;
            }
            var dict = new Dictionary<string, object>();
            for (int i = 0; i < count; i++) dict[AnyText(ref seed)] = AnyValue(ref seed, depth + 1);
            return dict;
        }

        static string AnyText(ref uint seed) {
            const string odd = "\"\\/'<>&\r\n\t\b\f\u0001\u0085\u2028\u00fc\u65e5 {}[]:,=;%";
            var s = new StringBuilder();
            for (uint n = Dice(ref seed, 12); n > 0; n--) s.Append(Dice(ref seed, 3) == 0 ? odd[(int)Dice(ref seed, (uint)odd.Length)] : (char)('a' + Dice(ref seed, 26)));
            return s.ToString();
        }
    }
}

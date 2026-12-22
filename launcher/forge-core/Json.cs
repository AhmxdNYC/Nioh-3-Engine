using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;

// The JSON layer of the shared library. Modern .NET has no JavaScriptSerializer, so this is the same class under the same
// name: every file Mod Forge writes comes out byte for byte as the old Windows app writes it (forge-core-tests compares both).
// The old csc build does not compile this file; it uses the one in System.Web.Extensions.
// Only what our files need: no type resolvers, no "__type", no custom converters.
namespace System.Web.Script.Serialization {
    public sealed class JavaScriptSerializer {
        const int Depth = 100;
        public int MaxJsonLength = 2097152;

        // ---- writing ----
        public string Serialize(object value) {
            var sb = new StringBuilder();
            Write(sb, value, 0, new List<object>());
            if (sb.Length > MaxJsonLength) throw new InvalidOperationException("The JSON text is longer than " + MaxJsonLength + " characters.");
            return sb.ToString();
        }

        static void Write(StringBuilder sb, object o, int depth, List<object> open) {
            if (++depth > Depth) throw new ArgumentException("The JSON is nested too deeply.");
            if (o == null || o is DBNull) { sb.Append("null"); return; }
            var text = o as string;
            if (text != null) { Quote(sb, text); return; }
            if (o is char) { if ((char)o == '\0') sb.Append("null"); else Quote(sb, o.ToString()); return; }
            if (o is bool) { sb.Append((bool)o ? "true" : "false"); return; }
            if (o is DateTime) { Date(sb, ((DateTime)o).ToUniversalTime()); return; }
            if (o is DateTimeOffset) { Date(sb, ((DateTimeOffset)o).UtcDateTime); return; }
            if (o is Guid) { sb.Append('"').Append(o).Append('"'); return; }
            var uri = o as Uri;
            if (uri != null) { sb.Append('"').Append(uri.GetComponents(UriComponents.SerializationInfoString, UriFormat.UriEscaped)).Append('"'); return; }
            if (o is double) { sb.Append(Real((double)o)); return; }
            if (o is float) { sb.Append(Real((float)o)); return; }
            if (o is Enum) { sb.Append(((Enum)o).ToString("D")); return; }
            if (o.GetType().IsPrimitive || o is decimal) { sb.Append(((IConvertible)o).ToString(CultureInfo.InvariantCulture)); return; }

            if (open.Any(x => ReferenceEquals(x, o))) throw new InvalidOperationException("The JSON refers to itself.");
            open.Add(o);
            try {
                var dict = o as IDictionary;
                var list = o as IEnumerable;
                bool first = true;
                if (dict != null) {
                    sb.Append('{');
                    foreach (DictionaryEntry e in dict) {
                        var key = e.Key as string;
                        if (key == null) throw new ArgumentException("A JSON object needs text keys.");
                        Member(sb, key, e.Value, depth, open, ref first);
                    }
                    sb.Append('}');
                } else if (list != null) {
                    sb.Append('[');
                    foreach (object item in list) {
                        if (!first) sb.Append(',');
                        first = false;
                        Write(sb, item, depth, open);
                    }
                    sb.Append(']');
                } else {
                    sb.Append('{');
                    foreach (var f in o.GetType().GetFields(BindingFlags.Public | BindingFlags.Instance)) Member(sb, f.Name, f.GetValue(o), depth, open, ref first);
                    foreach (var p in o.GetType().GetProperties(BindingFlags.Public | BindingFlags.Instance))
                        if (p.GetGetMethod() != null && p.GetIndexParameters().Length == 0) Member(sb, p.Name, p.GetValue(o, null), depth, open, ref first);
                    sb.Append('}');
                }
            } finally { open.RemoveAt(open.Count - 1); }
        }

        static void Member(StringBuilder sb, string name, object value, int depth, List<object> open, ref bool first) {
            if (!first) sb.Append(',');
            first = false;
            Quote(sb, name);
            sb.Append(':');
            Write(sb, value, depth, open);
        }

        static void Quote(StringBuilder sb, string s) {
            sb.Append('"');
            foreach (char c in s) {
                switch (c) {
                    case '\r': sb.Append("\\r"); break;
                    case '\t': sb.Append("\\t"); break;
                    case '"': sb.Append("\\\""); break;
                    case '\\': sb.Append("\\\\"); break;
                    case '\n': sb.Append("\\n"); break;
                    case '\b': sb.Append("\\b"); break;
                    case '\f': sb.Append("\\f"); break;
                    default:
                        if (c < 0x20 || c == '\'' || c == '<' || c == '>' || c == '&' || c == 0x85 || c == 0x2028 || c == 0x2029)
                            sb.Append("\\u").Append(((int)c).ToString("x4", CultureInfo.InvariantCulture));
                        else sb.Append(c);
                        break;
                }
            }
            sb.Append('"');
        }

        static void Date(StringBuilder sb, DateTime utc) {
            sb.Append("\"\\/Date(").Append(((utc.Ticks - UnixTicks) / 10000).ToString(CultureInfo.InvariantCulture)).Append(")\\/\"");
        }
        const long UnixTicks = 621355968000000000L;

        // The .NET Framework writes the short form when it reads back the same, else every digit; modern .NET would write the
        // shortest one that reads back the same, and "-0".
        static string Real(double d) {
            var c = CultureInfo.InvariantCulture;
            if (d == 0) return "0";
            if (double.IsNaN(d) || double.IsInfinity(d)) return d.ToString(c);
            string s = Digits(d, 15);
            return double.Parse(s, c) == d ? s : Digits(d, 17);
        }
        static string Real(float f) {
            var c = CultureInfo.InvariantCulture;
            if (f == 0) return "0";
            if (float.IsNaN(f) || float.IsInfinity(f)) return f.ToString(c);
            string s = Digits(f, 7);
            return float.Parse(s, c) == f ? s : Digits(f, 9);
        }
        // Modern .NET rounds a number exactly between two short ones to the even digit, the .NET Framework away from zero.
        static string Digits(double d, int count) {
            var c = CultureInfo.InvariantCulture;
            string all = Math.Abs(d).ToString("E40", c), n = all.Remove(1, 1);
            bool even = (n[count - 1] - '0') % 2 == 0;
            if (!even || n[count] != '5' || n.Substring(count + 1, 40 - count).Any(x => x != '0')) return d.ToString("G" + count, c);
            n = n.Substring(0, count - 1) + (char)(n[count - 1] + 1);  // an even digit: nothing to carry
            int e = int.Parse(all.Substring(43), NumberStyles.AllowLeadingSign, c);
            string sign = d < 0 ? "-" : "";
            if (e < -5 || e >= count) return sign + n[0] + "." + n.Substring(1) + "E" + (e < 0 ? "-" : "+") + Math.Abs(e).ToString("00", c);
            if (e < 0) return sign + "0." + new string('0', -e - 1) + n;
            return sign + n.Substring(0, e + 1) + (e + 1 < count ? "." + n.Substring(e + 1) : "");
        }

        // ---- reading: objects are Dictionary<string, object>, lists object[], numbers int, long, decimal or double ----
        public object DeserializeObject(string json) {
            if (json == null) throw new ArgumentNullException("json");
            if (json.Length > MaxJsonLength) throw new ArgumentException("The JSON text is longer than " + MaxJsonLength + " characters.");
            var r = new Reader { S = json };
            object v = r.Value(0);
            if (r.Next() != -1) throw r.Bad("Unexpected text after the value");
            return v;
        }

        public T Deserialize<T>(string json) { return (T)To(DeserializeObject(json), typeof(T)); }

        static object To(object v, Type t) {
            if (v == null) {
                if (t.IsValueType && Nullable.GetUnderlyingType(t) == null) throw new InvalidOperationException("Null where a value is needed.");
                return null;
            }
            if (t.IsInstanceOfType(v)) return v;
            var items = v as object[];
            if (items != null) {
                Type item = t.IsArray ? t.GetElementType() : t.IsGenericType && typeof(IList).IsAssignableFrom(t) ? t.GetGenericArguments()[0] : null;
                if (item == null) throw new InvalidOperationException("A list where " + t.Name + " is needed.");
                var made = (IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(item));
                foreach (object i in items) made.Add(To(i, item));
                if (!t.IsArray) return made;
                var arr = Array.CreateInstance(item, made.Count);
                made.CopyTo(arr, 0);
                return arr;
            }
            var dict = v as Dictionary<string, object>;
            if (dict != null) {
                if (t == typeof(string) || t.IsValueType || t.IsArray) throw new InvalidOperationException("An object where " + t.Name + " is needed.");
                object made = Activator.CreateInstance(t);
                const BindingFlags any = BindingFlags.Public | BindingFlags.Instance | BindingFlags.IgnoreCase;
                foreach (var kv in dict) {
                    var p = t.GetProperty(kv.Key, any);
                    if (p != null) { if (p.GetSetMethod() != null) p.SetValue(made, To(kv.Value, p.PropertyType), null); continue; }
                    var f = t.GetField(kv.Key, any);
                    if (f != null) f.SetValue(made, To(kv.Value, f.FieldType));
                }
                return made;
            }
            if (t == typeof(string)) return v is bool ? ((bool)v ? "true" : "false") : Convert.ToString(v, CultureInfo.InvariantCulture);
            if (t.IsEnum) return v is string ? Enum.Parse(t, (string)v, true) : Enum.ToObject(t, v);
            return Convert.ChangeType(v, Nullable.GetUnderlyingType(t) ?? t, CultureInfo.InvariantCulture);
        }

        sealed class Reader {
            public string S;
            int at;
            static readonly Regex DateRx = new Regex(@"\G""\\/Date\((-?[0-9]+)(?:[a-zA-Z]|(?:\+|-)[0-9]{4})?\)\\/""", RegexOptions.CultureInvariant);

            public ArgumentException Bad(string what) { return new ArgumentException(what + " (" + at + ")."); }

            // The next character that is not blank, without taking it; -1 at the end.
            public int Next() {
                while (at < S.Length && char.IsWhiteSpace(S[at])) at++;
                return at < S.Length ? S[at] : -1;
            }

            public object Value(int depth) {
                if (++depth > Depth) throw new ArgumentException("The JSON is nested too deeply.");
                int c = Next();
                if (c == -1) return null;
                if (c == '{') return Object(depth);
                if (c == '[') return List(depth);
                if (c == '"' || c == '\'') {
                    var d = DateRx.Match(S, at);
                    if (d.Success) {
                        at += d.Length;
                        return new DateTime(long.Parse(d.Groups[1].Value, CultureInfo.InvariantCulture) * 10000 + UnixTicks, DateTimeKind.Utc);
                    }
                    return Text();
                }
                return Bare();
            }

            Dictionary<string, object> Object(int depth) {
                var made = new Dictionary<string, object>();
                at++;
                while (true) {
                    int c = Next();
                    if (c == '}') break;
                    if (c == -1 || c == ':') throw Bad("A name is missing");
                    string name = c == '"' || c == '\'' ? Text() : Token();
                    if (Next() != ':') throw Bad("':' is missing");
                    at++;
                    made[name] = Value(depth);
                    c = Next();
                    if (c == '}') break;
                    if (c != ',') throw Bad("',' or '}' is missing");
                    at++;
                }
                at++;
                return made;
            }

            object[] List(int depth) {
                var made = new List<object>();
                at++;
                if (Next() == ']') { at++; return made.ToArray(); }
                while (true) {
                    int c = Next();
                    if (c == -1 || c == ']') throw Bad("A list ends too early");
                    made.Add(Value(depth));
                    c = Next();
                    at++;
                    if (c == ']') return made.ToArray();
                    if (c != ',') throw Bad("',' or ']' is missing");
                }
            }

            string Text() {
                char end = S[at++];
                var sb = new StringBuilder();
                while (at < S.Length) {
                    char c = S[at++];
                    if (c == end) return sb.ToString();
                    if (c != '\\') { sb.Append(c); continue; }
                    if (at >= S.Length) break;
                    c = S[at++];
                    switch (c) {
                        case '"': case '\'': case '/': case '\\': sb.Append(c); break;
                        case 'b': sb.Append('\b'); break;
                        case 'f': sb.Append('\f'); break;
                        case 'n': sb.Append('\n'); break;
                        case 'r': sb.Append('\r'); break;
                        case 't': sb.Append('\t'); break;
                        case 'u':
                            int code;
                            if (at + 4 > S.Length || !int.TryParse(S.Substring(at, 4), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out code)) throw Bad("A bad \\u code");
                            sb.Append((char)code);
                            at += 4;
                            break;
                        default: throw Bad("An unknown escape");
                    }
                }
                throw Bad("A text has no end");
            }

            string Token() {
                int from = at;
                while (at < S.Length && (char.IsLetterOrDigit(S[at]) || S[at] == '.' || S[at] == '-' || S[at] == '_' || S[at] == '+')) at++;
                return S.Substring(from, at - from);
            }

            object Bare() {
                string t = Token();
                if (t == "null") return null;
                if (t == "true") return true;
                if (t == "false") return false;
                var c = CultureInfo.InvariantCulture;
                int i; long l; decimal m; double d;
                if (t.IndexOf("e", StringComparison.OrdinalIgnoreCase) < 0) {
                    if (t.IndexOf('.') < 0) {
                        if (int.TryParse(t, NumberStyles.Integer, c, out i)) return i;
                        if (long.TryParse(t, NumberStyles.Integer, c, out l)) return l;
                    }
                    if (decimal.TryParse(t, NumberStyles.Number, c, out m)) return m;
                }
                if (double.TryParse(t, NumberStyles.Float, c, out d)) return d;
                throw Bad("Unknown value '" + t + "'");
            }
        }
    }
}

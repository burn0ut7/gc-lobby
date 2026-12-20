using System;
using System.IO;
using System.Text.RegularExpressions;
using System.Collections.Generic;

// Read immediate fields of saved Enfusion text containers. Quoted resource
// GUIDs, comments and fields in nested objects do not affect brace depth.
public sealed class GcNativeBlock
{
    static readonly Regex Tokens = new Regex(@"\G(?:\s+|//[^\n]*|/\*[\s\S]*?\*/|""(?:\\[\s\S]|[^""\\])*""|[{}]|[^\s{}""]+)", RegexOptions.Compiled);
    readonly List<string> tokens;
    readonly Dictionary<int, int> ends;
    readonly int first, end;

    GcNativeBlock(List<string> tokens, Dictionary<int, int> ends, int open)
    {
        this.tokens = tokens;
        this.ends = ends;
        first = open + 1;
        end = ends[open];
    }

    public static GcNativeBlock Read(string path, string type)
    {
        return ReadRoot(path, new[] { type });
    }

    public static GcNativeBlock ReadMissionHeader(string path)
    {
        return ReadRoot(path, new[] { "GC_MissionHeader", "GC_ScenarioFrameworkMissionHeader" });
    }

    static GcNativeBlock ReadRoot(string path, string[] types)
    {
        return ParseRoot(File.ReadAllText(path), path, types);
    }

    public static GcNativeBlock ParseMissionHeader(string source, string path)
    {
        return ParseRoot(source, path, new[] { "GC_MissionHeader", "GC_ScenarioFrameworkMissionHeader" });
    }

    static GcNativeBlock ParseRoot(string source, string path, string[] types)
    {
        var tokens = new List<string>();
        var stack = new Stack<int>();
        var ends = new Dictionary<int, int>();
        int pos = 0;
        foreach (Match match in Tokens.Matches(source))
        {
            pos += match.Length;
            string s = match.Value;
            if (Char.IsWhiteSpace(s[0]) || s.StartsWith("//")) continue;
            if (s.StartsWith("/*"))
            {
                if (!s.EndsWith("*/")) throw new InvalidDataException("Unclosed comment in " + path);
                continue;
            }
            if (s == "{") stack.Push(tokens.Count);
            if (s == "}")
            {
                if (stack.Count == 0) throw new InvalidDataException("Unexpected closing brace in " + path);
                ends.Add(stack.Pop(), tokens.Count);
            }
            tokens.Add(s);
        }
        // Inherited root containers can have dependency-bearing fields in the
        // parent. Require a self-contained saved header/project for this reader.
        if (pos != source.Length || stack.Count != 0 || tokens.Count < 3 ||
            Array.IndexOf(types, tokens[0]) < 0 || tokens[1] != "{" || ends[1] != tokens.Count - 1)
            throw new InvalidDataException("Expected self-contained " + string.Join(" or ", types) + " in " + path);
        return new GcNativeBlock(tokens, ends, 1);
    }

    int Field(string name)
    {
        int found = -1;
        for (int i = first; i < end; i++)
        {
            if (tokens[i] == "{") i = ends[i];
            else if (tokens[i] == name)
            {
                if (found >= 0) throw new InvalidDataException("Duplicate field " + name);
                found = i + 1;
            }
        }
        return found;
    }

    static string Value(string s)
    {
        if (s == "{" || s == "}") throw new InvalidDataException("Expected native scalar");
        return s.StartsWith("\"") ? s.Substring(1, s.Length - 2) : s;
    }

    public string Text(string name)
    {
        int i = Field(name);
        return i < 0 ? null : Value(tokens[i]);
    }

    public GcNativeBlock Object(string name, string type)
    {
        int i = Field(name);
        if (i < 0) return null;
        if (type != null && type.Length > 0)
        {
            if (tokens[i++] != type) throw new InvalidDataException("Unexpected type of " + name);
            if (tokens[i].StartsWith("\"")) i++;
        }
        if (tokens[i] != "{") throw new InvalidDataException("Expected container " + name);
        return new GcNativeBlock(tokens, ends, i);
    }

    public string[] Strings(string name)
    {
        var block = Object(name, null);
        var result = new List<string>();
        if (block != null)
            for (int i = block.first; i < block.end; i++) result.Add(Value(tokens[i]));
        return result.ToArray();
    }

    // Workshop projects such as Chernarus Minus contain empty dependency slots.
    // Keep all nonempty values for strict GUID validation during traversal.
    public string[] ProjectDependencies()
    {
        return Array.FindAll(Strings("Dependencies"), id => id.Length != 0);
    }

    public IEnumerable<GcNativeBlock> Rows(string type)
    {
        for (int i = first; i < end; i++)
        {
            if (tokens[i++] != type) throw new InvalidDataException("Expected " + type);
            if (tokens[i].StartsWith("\"")) i++;
            if (tokens[i] != "{") throw new InvalidDataException("Expected row");
            yield return new GcNativeBlock(tokens, ends, i);
            i = ends[i];
        }
    }
}


// Workshop PAC1 archives have big-endian chunk sizes, then a little-endian
// directory tree. Read only the catalogue and the selected header payload.
public static class GcPackedHeader
{
    static uint ChunkSize(BinaryReader reader)
    {
        var bytes = reader.ReadBytes(4);
        if (bytes.Length != 4) throw new EndOfStreamException();
        return ((uint)bytes[0] << 24) | ((uint)bytes[1] << 16) | ((uint)bytes[2] << 8) | bytes[3];
    }

    sealed class Entry { public uint offset, stored, size; public byte compression; }

    static void Visit(BinaryReader index, string parent, string wanted, int depth, ref Entry found)
    {
        if (depth > 128) throw new InvalidDataException("Invalid PAC1 directory depth");
        int kind = index.ReadByte();
        string name = System.Text.Encoding.UTF8.GetString(index.ReadBytes(index.ReadByte()));
        string path = parent.Length == 0 ? name : parent + "/" + name;
        if (kind == 0)
        {
            uint count = index.ReadUInt32();
            for (uint i = 0; i < count; i++) Visit(index, path, wanted, depth + 1, ref found);
            return;
        }
        if (kind != 1) throw new InvalidDataException("Unknown PAC1 directory entry");
        var entry = new Entry { offset = index.ReadUInt32(), stored = index.ReadUInt32(), size = index.ReadUInt32() };
        index.ReadUInt32();
        index.ReadUInt16();
        entry.compression = index.ReadByte();
        index.ReadByte();
        index.ReadUInt32();
        if (String.Equals(path, wanted, StringComparison.OrdinalIgnoreCase))
        {
            if (found != null) throw new InvalidDataException("Duplicate packed header: " + path);
            found = entry;
        }
    }

    public static byte[] Read(string archive, string wanted)
    {
        using (var r = new BinaryReader(File.OpenRead(archive)))
        {
            if (r.ReadUInt32() != 0x4D524F46) throw new InvalidDataException("Expected FORM");
            ChunkSize(r);
            if (r.ReadUInt32() != 0x31434150) throw new InvalidDataException("Expected PAC1");
            long start = 0, end = 0;
            Entry found = null;
            while (r.BaseStream.Position < r.BaseStream.Length)
            {
                uint tag = r.ReadUInt32(), length = ChunkSize(r);
                long next = r.BaseStream.Position + length;
                if (next > r.BaseStream.Length) throw new InvalidDataException("Invalid PAC1 chunk length");
                if (tag == 0x41544144) { start = r.BaseStream.Position; end = next; } // DATA
                if (tag == 0x454C4946) // FILE
                {
                    if (length > 64 * 1024 * 1024) throw new InvalidDataException("Oversized PAC1 index");
                    using (var index = new BinaryReader(new MemoryStream(r.ReadBytes((int)length))))
                        Visit(index, "", wanted, 0, ref found);
                }
                r.BaseStream.Position = next;
            }
            if (found == null || found.offset < start || (long)found.offset + found.stored > end ||
                found.stored > 32 * 1024 * 1024 || found.size > 32 * 1024 * 1024)
                throw new InvalidDataException("Invalid or missing packed header: " + wanted);
            r.BaseStream.Position = found.offset;
            byte[] data = r.ReadBytes((int)found.stored);
            if (found.compression == 0 && data.Length == found.size) return data;
            if (found.compression != 1 || data.Length < 6 || (data[0] & 15) != 8)
                throw new InvalidDataException("Unsupported packed header encoding");
            using (var input = new MemoryStream(data, 2, data.Length - 6))
            using (var inflater = new System.IO.Compression.DeflateStream(input, System.IO.Compression.CompressionMode.Decompress))
            using (var output = new BinaryReader(inflater))
            {
                byte[] result = output.ReadBytes((int)found.size);
                if (result.Length != found.size || inflater.ReadByte() != -1)
                    throw new InvalidDataException("Packed header size mismatch");
                uint a = 1, b = 0;
                foreach (byte value in result) { a = (a + value) % 65521; b = (b + a) % 65521; }
                int tail = data.Length - 4;
                uint checksum = ((uint)data[tail] << 24) | ((uint)data[tail + 1] << 16) |
                    ((uint)data[tail + 2] << 8) | data[tail + 3];
                if (checksum != ((b << 16) | a)) throw new InvalidDataException("Packed header checksum mismatch");
                return result;
            }
        }
    }
}

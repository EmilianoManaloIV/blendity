// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using System.Security.Cryptography;

namespace Blendity.LiveLink
{
    // One immutable local package per native GUID. Commit the package before asking
    // Unity to remove the imported file. A failed import or collision keeps it intact.
    internal static class RecoveryBundle
    {
        internal static void CheckPath(string path)
        {
            for (string p = Path.GetFullPath(path); p != null; p = Path.GetDirectoryName(p))
            {
                try
                {
                    if ((File.GetAttributes(p) & FileAttributes.ReparsePoint) != 0)
                        throw new IOException("Linked recovery path.");
                }
                catch (FileNotFoundException) { }
                catch (DirectoryNotFoundException) { }
            }
        }

        internal static string Digest(string path)
        {
            CheckPath(path);
            using (var input = File.OpenRead(path))
            using (var hash = SHA256.Create())
                return BitConverter.ToString(hash.ComputeHash(input)).Replace("-", "");
        }

        internal static bool Same(string path, string data, string meta)
        {
            return File.Exists(path) && File.Exists(path + ".meta") &&
                Digest(path) == data && Digest(path + ".meta") == meta;
        }

        internal static string Pack(string path, string bundle, string data, string meta)
        {
            CheckPath(bundle);
            if (!Same(path, data, meta)) throw new IOException("Changed Unity mesh.");
            Directory.CreateDirectory(Path.GetDirectoryName(bundle));
            string temp = bundle + "." + Guid.NewGuid().ToString("N");
            using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write))
            {
                using (var side = File.OpenRead(path + ".meta"))
                {
                    output.Write(BitConverter.GetBytes(side.Length), 0, 8);
                    side.CopyTo(output);
                }
                using (var asset = File.OpenRead(path)) asset.CopyTo(output);
                output.Flush(true);
            }
            string digest = Digest(temp);
            Verify(temp, digest, data, meta);
            File.Move(temp, bundle);
            return digest;
        }

        static void CopyPart(Stream input, long size, Stream output, string expected)
        {
            using (var hash = SHA256.Create())
            {
                var buffer = new byte[65536];
                while (size > 0)
                {
                    int read = input.Read(buffer, 0, (int)Math.Min(size, buffer.Length));
                    if (read == 0) throw new EndOfStreamException();
                    hash.TransformBlock(buffer, 0, read, null, 0);
                    output.Write(buffer, 0, read);
                    size -= read;
                }
                hash.TransformFinalBlock(Array.Empty<byte>(), 0, 0);
                if (BitConverter.ToString(hash.Hash).Replace("-", "") != expected)
                    throw new IOException("Changed recovery contents.");
            }
        }

        internal static void Verify(string bundle, string digest, string data, string meta,
            Stream asset = null, Stream side = null)
        {
            if (Digest(bundle) != digest) throw new IOException("Changed recovery package.");
            using (var input = File.OpenRead(bundle))
            using (var reader = new BinaryReader(input))
            {
                long length = reader.ReadInt64();
                if (length <= 0 || length >= input.Length - 8) throw new IOException("Bad recovery header.");
                CopyPart(input, length, side ?? Stream.Null, meta);
                CopyPart(input, input.Length - input.Position, asset ?? Stream.Null, data);
            }
        }

        internal static void Restore(string path, string bundle, string digest, string data, string meta)
        {
            CheckPath(path);
            CheckPath(path + ".meta");
            Verify(bundle, digest, data, meta);
            if (File.Exists(path) || File.Exists(path + ".meta") && Digest(path + ".meta") != meta)
                throw new IOException("Occupied restore target.");
            string temp = bundle + "." + Guid.NewGuid().ToString("N");
            using (var asset = new FileStream(temp, FileMode.CreateNew, FileAccess.Write))
            using (var side = new FileStream(temp + ".meta", FileMode.CreateNew, FileAccess.Write))
            {
                Verify(bundle, digest, data, meta, asset, side);
                asset.Flush(true);
                side.Flush(true);
            }
            // Publish metadata first. An interrupted publish can resume with the identical sidecar.
            if (!File.Exists(path + ".meta")) File.Move(temp + ".meta", path + ".meta");
            else File.Delete(temp + ".meta");
            if (Digest(path + ".meta") != meta) throw new IOException("Changed restore target.");
            File.Move(temp, path);
        }

        internal static bool Expire(string bundle, string digest, long since, long now, int days,
            Func<bool> authorized, Func<bool> current = null)
        {
            if (since <= 0 || now < since || days < 0 || now - since < 86400L * days ||
                Digest(bundle) != digest || !authorized() || Digest(bundle) != digest ||
                current != null && !current()) return false;
            File.Delete(bundle);
            return true;
        }
    }
}

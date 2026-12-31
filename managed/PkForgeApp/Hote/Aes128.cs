// AES pour PKHeX, qui prévoit qu'une plateforme fournisse le sien (IAesCryptographyProvider) :
// celui de la BCL passe par Java dans le pack android. Il sert aux saves de 7e génération
// (MemeCrypto, ECB) et aux fichiers de Pokémon HOME (CBC). Clés de 128, 192 ou 256 bits, sans
// remplissage : ce que PKHeX demande, et rien d'autre.
using System.Security.Cryptography;
using PKHeX.Core;

namespace PKForge.App.Hote;

public sealed class Aes128 : IAesCryptographyProvider
{
    public static void Installer() => RuntimeCryptographyProvider.Aes = new Aes128();

    public IAesCryptographyProvider.IAes Create(byte[] key, CipherMode mode, PaddingMode padding, byte[]? iv = null) =>
        padding == PaddingMode.None ? new Session(key, iv) : throw new NotSupportedException($"AES : remplissage {padding}");

    private static readonly byte[] S = new byte[256], Inverse = new byte[256];

    static Aes128()
    {
        // La table S : l'inverse dans GF(2^8), puis la transformation affine.
        byte p = 1, q = 1;
        do
        {
            p = (byte)(p ^ (p << 1) ^ ((p & 0x80) != 0 ? 0x1B : 0));
            q ^= (byte)(q << 1); q ^= (byte)(q << 2); q ^= (byte)(q << 4);
            if ((q & 0x80) != 0) q ^= 0x09;
            S[p] = (byte)(q ^ Rol(q, 1) ^ Rol(q, 2) ^ Rol(q, 3) ^ Rol(q, 4) ^ 0x63);
        } while (p != 1);
        S[0] = 0x63;
        for (int i = 0; i < 256; i++) Inverse[S[i]] = (byte)i;
        static byte Rol(byte x, int n) => (byte)((x << n) | (x >> (8 - n)));
    }

    private sealed class Session : IAesCryptographyProvider.IAes
    {
        private readonly byte[] _cles;
        private readonly byte[] _iv;
        private readonly int _tours;

        public Session(byte[] cle, byte[]? iv)
        {
            if (cle.Length is not (16 or 24 or 32)) throw new ArgumentException($"AES : clé de {cle.Length} octets");
            int n = cle.Length / 4;
            _tours = n + 6;
            _iv = iv ?? new byte[16];
            _cles = new byte[16 * (_tours + 1)];
            cle.CopyTo(_cles, 0);
            byte rcon = 1;
            Span<byte> t = stackalloc byte[4];
            for (int i = n; i < _cles.Length / 4; i++)
            {
                _cles.AsSpan(4 * i - 4, 4).CopyTo(t);
                if (i % n == 0)
                {
                    (t[0], t[1], t[2], t[3]) = ((byte)(S[t[1]] ^ rcon), S[t[2]], S[t[3]], S[t[0]]);
                    rcon = Deux(rcon);
                }
                else if (n > 6 && i % n == 4) for (int k = 0; k < 4; k++) t[k] = S[t[k]];
                for (int k = 0; k < 4; k++) _cles[4 * i + k] = (byte)(_cles[4 * (i - n) + k] ^ t[k]);
            }
        }

        public void Dispose() { }

        public void EncryptEcb(ReadOnlySpan<byte> plaintext, Span<byte> destination)
        {
            for (int i = Verifier(plaintext) - 16; i >= 0; i -= 16) Chiffrer(plaintext.Slice(i, 16), destination.Slice(i, 16));
        }

        public void DecryptEcb(ReadOnlySpan<byte> ciphertext, Span<byte> destination)
        {
            for (int i = Verifier(ciphertext) - 16; i >= 0; i -= 16) Dechiffrer(ciphertext.Slice(i, 16), destination.Slice(i, 16));
        }

        public void EncryptCbc(ReadOnlySpan<byte> plaintext, Span<byte> destination)
        {
            Span<byte> x = stackalloc byte[16];
            _iv.CopyTo(x);
            int n = Verifier(plaintext);
            for (int i = 0; i < n; i += 16)
            {
                for (int k = 0; k < 16; k++) x[k] ^= plaintext[i + k];
                Chiffrer(x, x);
                x.CopyTo(destination[i..]);
            }
        }

        public void DecryptCbc(ReadOnlySpan<byte> ciphertext, Span<byte> destination)
        {
            // Par la fin : la source et la destination peuvent être le même tampon.
            Span<byte> x = stackalloc byte[16];
            for (int i = Verifier(ciphertext) - 16; i >= 0; i -= 16)
            {
                Dechiffrer(ciphertext.Slice(i, 16), x);
                var avant = i == 0 ? _iv : ciphertext.Slice(i - 16, 16);
                for (int k = 0; k < 16; k++) destination[i + k] = (byte)(x[k] ^ avant[k]);
            }
        }

        private static int Verifier(ReadOnlySpan<byte> s) =>
            s.Length % 16 == 0 ? s.Length : throw new CryptographicException($"AES : {s.Length} octets, pas un multiple de 16");

        private static byte Deux(byte x) => (byte)((x << 1) ^ ((x & 0x80) != 0 ? 0x1B : 0));

        private void Cle(Span<byte> e, int tour) { for (int i = 0; i < 16; i++) e[i] ^= _cles[16 * tour + i]; }

        private void Chiffrer(ReadOnlySpan<byte> source, Span<byte> sortie)
        {
            Span<byte> e = stackalloc byte[16], t = stackalloc byte[16];
            source.CopyTo(e);
            Cle(e, 0);
            for (int tour = 1; tour <= _tours; tour++)
            {
                for (int i = 0; i < 16; i++) t[i] = S[e[(i + 4 * (i % 4)) % 16]];
                if (tour < _tours) Melanger(t);
                Cle(t, tour);
                t.CopyTo(e);
            }
            e.CopyTo(sortie);
        }

        private void Dechiffrer(ReadOnlySpan<byte> source, Span<byte> sortie)
        {
            Span<byte> e = stackalloc byte[16], t = stackalloc byte[16];
            source.CopyTo(e);
            for (int tour = _tours; tour > 0; tour--)
            {
                Cle(e, tour);
                // L'inverse de MixColumns est MixColumns appliqué trois fois.
                if (tour < _tours) for (int k = 0; k < 3; k++) Melanger(e);
                for (int i = 0; i < 16; i++) t[(i + 4 * (i % 4)) % 16] = Inverse[e[i]];
                t.CopyTo(e);
            }
            Cle(e, 0);
            e.CopyTo(sortie);
        }

        private static void Melanger(Span<byte> e)
        {
            for (int c = 0; c < 16; c += 4)
            {
                byte a = e[c], b = e[c + 1], g = e[c + 2], d = e[c + 3], tout = (byte)(a ^ b ^ g ^ d);
                e[c] ^= (byte)(tout ^ Deux((byte)(a ^ b)));
                e[c + 1] ^= (byte)(tout ^ Deux((byte)(b ^ g)));
                e[c + 2] ^= (byte)(tout ^ Deux((byte)(g ^ d)));
                e[c + 3] ^= (byte)(tout ^ Deux((byte)(d ^ a)));
            }
        }
    }
}

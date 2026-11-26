#include "cryptoengine.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>
#include <array>
#include <cstdint>
#include <cstring>

namespace WinDrop::Security {

namespace {

constexpr char VAULT_MAGIC[4] = {'W', 'D', 'V', '2'};
constexpr int SALT_SIZE = 16;
constexpr int NONCE_SIZE = 12;
constexpr int MAC_SIZE = 32;
constexpr int PBKDF2_ITERATIONS = 60000;

inline uint32_t rotl32(uint32_t v, int c) { return (v << c) | (v >> (32 - c)); }

inline uint32_t load32LE(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline void store32LE(uint8_t *p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}

inline void chachaQuarterRound(uint32_t &a, uint32_t &b, uint32_t &c, uint32_t &d) {
    a += b; d ^= a; d = rotl32(d, 16);
    c += d; b ^= c; b = rotl32(b, 12);
    a += b; d ^= a; d = rotl32(d, 8);
    c += d; b ^= c; b = rotl32(b, 7);
}

void chacha20Block(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t out[64]) {
    uint32_t state[16] = {
        0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u,
        load32LE(key + 0),  load32LE(key + 4),  load32LE(key + 8),  load32LE(key + 12),
        load32LE(key + 16), load32LE(key + 20), load32LE(key + 24), load32LE(key + 28),
        counter, load32LE(nonce + 0), load32LE(nonce + 4), load32LE(nonce + 8)
    };
    uint32_t x[16];
    std::memcpy(x, state, sizeof(state));

    for (int i = 0; i < 10; ++i) {
        chachaQuarterRound(x[0], x[4], x[8],  x[12]);
        chachaQuarterRound(x[1], x[5], x[9],  x[13]);
        chachaQuarterRound(x[2], x[6], x[10], x[14]);
        chachaQuarterRound(x[3], x[7], x[11], x[15]);
        chachaQuarterRound(x[0], x[5], x[10], x[15]);
        chachaQuarterRound(x[1], x[6], x[11], x[12]);
        chachaQuarterRound(x[2], x[7], x[8],  x[13]);
        chachaQuarterRound(x[3], x[4], x[9],  x[14]);
    }
    for (int i = 0; i < 16; ++i) {
        store32LE(out + i * 4, x[i] + state[i]);
    }
}

bool constantTimeEqual(const QByteArray &a, const QByteArray &b) {
    if (a.size() != b.size()) return false;
    uint8_t diff = 0;
    for (int i = 0; i < a.size(); ++i) {
        diff |= static_cast<uint8_t>(a[i]) ^ static_cast<uint8_t>(b[i]);
    }
    return diff == 0;
}

// =========================================================================
// Компактная кроссплатформенная реализация Ed25519 (RFC 8032 / TweetNaCl math)
// Работает идентично на Windows (x86_64) и Android (arm64-v8a / armv7 / x86_64)
// =========================================================================
using gf = int64_t[16];

constexpr gf gf0 = {0};
constexpr gf gf1 = {1};
constexpr gf D   = {0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                    0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
constexpr gf D2  = {0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                    0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
constexpr gf X_B = {0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                    0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
constexpr gf Y_B = {0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                    0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
constexpr gf I_SQRT = {0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                       0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};

constexpr uint64_t L_ORDER[32] = {
    0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58,
    0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
    0,    0,    0,    0,    0,    0,    0,    0,
    0,    0,    0,    0,    0,    0,    0,    0x10
};

void set25519(gf r, const gf a) {
    for (int i = 0; i < 16; ++i) r[i] = a[i];
}

void car25519(gf o) {
    for (int i = 0; i < 16; ++i) {
        o[i] += (1LL << 16);
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}

void sel25519(gf p, gf q, int b) {
    int64_t c = ~(b - 1);
    for (int i = 0; i < 16; ++i) {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

void pack25519(uint8_t *o, const gf n) {
    gf m, t;
    for (int i = 0; i < 16; ++i) t[i] = n[i];
    car25519(t);
    car25519(t);
    car25519(t);
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = static_cast<int>((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for (int i = 0; i < 16; ++i) {
        o[2 * i] = static_cast<uint8_t>(t[i] & 0xff);
        o[2 * i + 1] = static_cast<uint8_t>(t[i] >> 8);
    }
}

void unpack25519(gf o, const uint8_t *n) {
    for (int i = 0; i < 16; ++i) {
        o[i] = static_cast<int64_t>(n[2 * i]) + (static_cast<int64_t>(n[2 * i + 1]) << 8);
    }
    o[15] &= 0x7fff;
}

void A(gf o, const gf a, const gf b) {
    for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i];
}

void Z(gf o, const gf a, const gf b) {
    for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i];
}

void M(gf o, const gf a, const gf b) {
    int64_t t[31] = {0};
    for (int i = 0; i < 16; ++i) {
        for (int j = 0; j < 16; ++j) {
            t[i + j] += a[i] * b[j];
        }
    }
    for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; ++i) o[i] = t[i];
    car25519(o);
    car25519(o);
}

void S(gf o, const gf a) { M(o, a, a); }

void inv25519(gf o, const gf i) {
    gf c;
    set25519(c, i);
    for (int a = 253; a >= 0; --a) {
        S(c, c);
        if (a != 2 && a != 4) M(c, c, i);
    }
    set25519(o, c);
}

void pow2523(gf o, const gf i) {
    gf c;
    set25519(c, i);
    for (int a = 250; a >= 0; --a) {
        S(c, c);
        if (a != 1) M(c, c, i);
    }
    set25519(o, c);
}

int neq25519(const gf a, const gf b) {
    uint8_t c[32], d[32];
    pack25519(c, a);
    pack25519(d, b);
    uint8_t diff = 0;
    for (int i = 0; i < 32; ++i) diff |= c[i] ^ d[i];
    return diff != 0;
}

uint8_t par25519(const gf a) {
    uint8_t d[32];
    pack25519(d, a);
    return d[0] & 1;
}

void edAdd(gf p[4], gf q[4]) {
    gf a, b, c, d, t, e, f, g, h;
    Z(a, p[1], p[0]);
    Z(t, q[1], q[0]);
    M(a, a, t);
    A(b, p[0], p[1]);
    A(t, q[0], q[1]);
    M(b, b, t);
    M(c, p[3], q[3]);
    M(c, c, D2);
    M(d, p[2], q[2]);
    A(d, d, d);
    Z(e, b, a);
    Z(f, d, c);
    A(g, d, c);
    A(h, b, a);
    M(p[0], e, f);
    M(p[1], h, g);
    M(p[2], g, f);
    M(p[3], e, h);
}

void cswap(gf p[4], gf q[4], uint8_t b) {
    for (int i = 0; i < 4; ++i) sel25519(p[i], q[i], b);
}

void packPoint(uint8_t r[32], gf p[4]) {
    gf tx, ty, zi;
    inv25519(zi, p[2]);
    M(tx, p[0], zi);
    M(ty, p[1], zi);
    pack25519(r, ty);
    r[31] ^= static_cast<uint8_t>(par25519(tx) << 7);
}

void scalarMult(gf p[4], gf q[4], const uint8_t *s) {
    set25519(p[0], gf0);
    set25519(p[1], gf1);
    set25519(p[2], gf1);
    set25519(p[3], gf0);
    for (int i = 255; i >= 0; --i) {
        uint8_t b = (s[i / 8] >> (i & 7)) & 1;
        cswap(p, q, b);
        edAdd(q, p);
        edAdd(p, p);
        cswap(p, q, b);
    }
}

void scalarBase(gf p[4], const uint8_t *s) {
    gf q[4];
    set25519(q[0], X_B);
    set25519(q[1], Y_B);
    set25519(q[2], gf1);
    M(q[3], X_B, Y_B);
    scalarMult(p, q, s);
}

void modL(uint8_t *r, int64_t x[64]) {
    for (int i = 63; i >= 32; --i) {
        int64_t carry = 0;
        for (int j = i - 32; j < i - 12; ++j) {
            x[j] += carry - 16 * x[i] * static_cast<int64_t>(L_ORDER[j - (i - 32)]);
            carry = (x[j] + 128) >> 8;
            x[j] -= carry << 8;
        }
        x[i - 12] += carry;
        x[i] = 0;
    }
    int64_t carry = 0;
    for (int j = 0; j < 32; ++j) {
        x[j] += carry - (x[31] >> 4) * static_cast<int64_t>(L_ORDER[j]);
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for (int j = 0; j < 32; ++j) {
        x[j] -= carry * static_cast<int64_t>(L_ORDER[j]);
    }
    for (int i = 0; i < 32; ++i) {
        x[i + 1] += x[i] >> 8;
        r[i] = static_cast<uint8_t>(x[i] & 255);
    }
}

void reduce64(uint8_t r[64]) {
    int64_t x[64];
    for (int i = 0; i < 64; ++i) x[i] = r[i];
    for (int i = 0; i < 64; ++i) r[i] = 0;
    modL(r, x);
}

bool unpackNeg(gf r[4], const uint8_t p[32]) {
    gf t, chk, num, den, den2, den4, den6;
    set25519(r[2], gf1);
    unpack25519(r[1], p);
    S(num, r[1]);
    M(den, num, D);
    Z(num, num, r[2]);
    A(den, r[2], den);

    S(den2, den);
    S(den4, den2);
    M(den6, den4, den2);
    M(t, den6, num);
    M(t, t, den);

    pow2523(t, t);
    M(t, t, num);
    M(t, t, den);
    M(t, t, den);
    M(r[0], t, den);

    S(chk, r[0]);
    M(chk, chk, den);
    if (neq25519(chk, num)) M(r[0], r[0], I_SQRT);

    S(chk, r[0]);
    M(chk, chk, den);
    if (neq25519(chk, num)) return false;

    if (par25519(r[0]) == (p[31] >> 7)) Z(r[0], gf0, r[0]);
    M(r[3], r[0], r[1]);
    return true;
}

} // namespace

// =========================================================================
// CryptoEngine Public API
// =========================================================================

QByteArray CryptoEngine::randomBytes(int length) {
    if (length <= 0) return {};
    QByteArray out(length, Qt::Uninitialized);
    auto *rng = QRandomGenerator::system();
    int offset = 0;
    while (offset < length) {
        uint32_t v = rng->generate();
        int chunk = std::min(4, length - offset);
        std::memcpy(out.data() + offset, &v, static_cast<size_t>(chunk));
        offset += chunk;
    }
    return out;
}

QByteArray CryptoEngine::sha256(const QByteArray &data) {
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256);
}

QByteArray CryptoEngine::sha512(const QByteArray &data) {
    return QCryptographicHash::hash(data, QCryptographicHash::Sha512);
}

bool CryptoEngine::generateIdentity(IdentityKeyPair &outIdentity) {
    const QByteArray seed = randomBytes(32);
    if (seed.size() != 32) return false;

    QByteArray d = sha512(seed);
    auto *db = reinterpret_cast<uint8_t *>(d.data());
    db[0] &= 248;
    db[31] &= 127;
    db[31] |= 64;

    gf p[4];
    scalarBase(p, db);
    QByteArray pub(32, Qt::Uninitialized);
    packPoint(reinterpret_cast<uint8_t *>(pub.data()), p);

    QByteArray priv;
    priv.reserve(64);
    priv.append(seed);
    priv.append(pub);

    outIdentity.publicKeyBlob = pub;
    outIdentity.privateKeyBlob = priv;
    outIdentity.deviceId = deriveDeviceId(pub);
    return true;
}

QString CryptoEngine::deriveDeviceId(const QByteArray &publicKeyBlob) {
    if (publicKeyBlob.isEmpty()) return {};
    const QByteArray hash = sha256(publicKeyBlob);
    if (hash.size() < 4) return {};
    const QString hex = hash.left(4).toHex().toUpper();
    return QStringLiteral("WD-%1-%2").arg(hex.left(4), hex.mid(4, 4));
}

QString CryptoEngine::computeSafetyCode(const QByteArray &pubKeyA, const QByteArray &pubKeyB) {
    if (pubKeyA.isEmpty() || pubKeyB.isEmpty()) return QStringLiteral("000 000");

    QByteArray combined = (pubKeyA < pubKeyB) ? (pubKeyA + pubKeyB) : (pubKeyB + pubKeyA);
    const QByteArray digest = sha256(combined);
    if (digest.size() < 4) return QStringLiteral("000 000");

    uint32_t num = (static_cast<uint8_t>(digest[0]) << 24) |
                   (static_cast<uint8_t>(digest[1]) << 16) |
                   (static_cast<uint8_t>(digest[2]) << 8) |
                   (static_cast<uint8_t>(digest[3]));
    uint32_t code = num % 1000000;
    const QString six = QStringLiteral("%1").arg(code, 6, 10, QLatin1Char('0'));
    return six.left(3) + QLatin1Char(' ') + six.mid(3, 3);
}

QByteArray CryptoEngine::signData(const QByteArray &privateKeyBlob, const QByteArray &data) {
    if (privateKeyBlob.size() != 64) return {};

    const QByteArray seed = privateKeyBlob.left(32);
    const QByteArray pub = privateKeyBlob.mid(32, 32);

    QByteArray d = sha512(seed);
    auto *db = reinterpret_cast<uint8_t *>(d.data());
    db[0] &= 248;
    db[31] &= 127;
    db[31] |= 64;

    QByteArray rInput;
    rInput.reserve(32 + data.size());
    rInput.append(d.mid(32, 32));
    rInput.append(data);
    QByteArray rHash = sha512(rInput);
    reduce64(reinterpret_cast<uint8_t *>(rHash.data()));

    gf p[4];
    scalarBase(p, reinterpret_cast<const uint8_t *>(rHash.constData()));
    QByteArray R(32, Qt::Uninitialized);
    packPoint(reinterpret_cast<uint8_t *>(R.data()), p);

    QByteArray hramInput;
    hramInput.reserve(64 + data.size());
    hramInput.append(R);
    hramInput.append(pub);
    hramInput.append(data);
    QByteArray hram = sha512(hramInput);
    reduce64(reinterpret_cast<uint8_t *>(hram.data()));

    int64_t x[64] = {0};
    for (int i = 0; i < 32; ++i) x[i] = static_cast<uint8_t>(rHash[i]);
    for (int i = 0; i < 32; ++i) {
        for (int j = 0; j < 32; ++j) {
            x[i + j] += static_cast<int64_t>(static_cast<uint8_t>(hram[i])) *
                        static_cast<int64_t>(db[j]);
        }
    }

    QByteArray S_bytes(32, Qt::Uninitialized);
    modL(reinterpret_cast<uint8_t *>(S_bytes.data()), x);

    QByteArray sig;
    sig.reserve(64);
    sig.append(R);
    sig.append(S_bytes);
    return sig;
}

bool CryptoEngine::verifySignature(const QByteArray &publicKeyBlob,
                                   const QByteArray &data,
                                   const QByteArray &signature) {
    if (publicKeyBlob.size() != 32 || signature.size() != 64) return false;

    const auto *pk = reinterpret_cast<const uint8_t *>(publicKeyBlob.constData());
    const auto *sig = reinterpret_cast<const uint8_t *>(signature.constData());

    gf q[4];
    if (!unpackNeg(q, pk)) return false;

    QByteArray hInput;
    hInput.reserve(64 + data.size());
    hInput.append(signature.left(32));
    hInput.append(publicKeyBlob);
    hInput.append(data);
    QByteArray h = sha512(hInput);
    reduce64(reinterpret_cast<uint8_t *>(h.data()));

    gf p[4], r[4];
    scalarMult(p, q, reinterpret_cast<const uint8_t *>(h.constData()));
    scalarBase(r, sig + 32);
    edAdd(p, r);

    uint8_t checkR[32];
    packPoint(checkR, p);
    uint8_t diff = 0;
    for (int i = 0; i < 32; ++i) diff |= checkR[i] ^ sig[i];
    return diff == 0;
}

QByteArray CryptoEngine::deriveKeysPBKDF2(const QString &password,
                                          const QByteArray &salt,
                                          int keyLenBytes) {
    const QByteArray pwd = password.toUtf8();
    const int hashLen = 32;
    const int blocks = (keyLenBytes + hashLen - 1) / hashLen;
    QByteArray dk;
    dk.reserve(blocks * hashLen);

    for (int b = 1; b <= blocks; ++b) {
        QByteArray saltBlock = salt;
        uint8_t be[4] = {
            static_cast<uint8_t>((b >> 24) & 0xFF),
            static_cast<uint8_t>((b >> 16) & 0xFF),
            static_cast<uint8_t>((b >> 8) & 0xFF),
            static_cast<uint8_t>(b & 0xFF)
        };
        saltBlock.append(reinterpret_cast<const char *>(be), 4);

        QByteArray u = QMessageAuthenticationCode::hash(saltBlock, pwd, QCryptographicHash::Sha256);
        QByteArray t = u;
        for (int iter = 1; iter < PBKDF2_ITERATIONS; ++iter) {
            u = QMessageAuthenticationCode::hash(u, pwd, QCryptographicHash::Sha256);
            for (int j = 0; j < hashLen; ++j) {
                t[j] = static_cast<char>(static_cast<uint8_t>(t[j]) ^ static_cast<uint8_t>(u[j]));
            }
        }
        dk.append(t);
    }

    dk.truncate(keyLenBytes);
    return dk;
}

QByteArray CryptoEngine::chacha20Xor(const QByteArray &input,
                                      const QByteArray &key32,
                                      const QByteArray &nonce12,
                                      uint32_t counter) {
    QByteArray out(input.size(), Qt::Uninitialized);
    const auto *inPtr = reinterpret_cast<const uint8_t *>(input.constData());
    auto *outPtr = reinterpret_cast<uint8_t *>(out.data());
    const auto *kPtr = reinterpret_cast<const uint8_t *>(key32.constData());
    const auto *nPtr = reinterpret_cast<const uint8_t *>(nonce12.constData());

    uint8_t ks[64];
    qsizetype pos = 0;
    while (pos < input.size()) {
        chacha20Block(kPtr, counter++, nPtr, ks);
        const qsizetype n = std::min<qsizetype>(64, input.size() - pos);
        for (qsizetype i = 0; i < n; ++i) {
            outPtr[pos + i] = inPtr[pos + i] ^ ks[i];
        }
        pos += n;
    }
    std::memset(ks, 0, sizeof(ks));
    return out;
}

bool CryptoEngine::deriveVaultSessionKeys(const QString &password,
                                          QByteArray &outSalt16,
                                          QByteArray &outEncKey32,
                                          QByteArray &outMacKey32) {
    outSalt16 = randomBytes(SALT_SIZE);
    if (outSalt16.size() != SALT_SIZE) return false;
    QByteArray keys = deriveKeysPBKDF2(password, outSalt16, 64);
    if (keys.size() != 64) return false;
    outEncKey32 = keys.left(32);
    outMacKey32 = keys.mid(32, 32);
    keys.fill('\0');
    return true;
}

QByteArray CryptoEngine::encryptVaultWithKeys(const QByteArray &plaintext,
                                              const QByteArray &salt16,
                                              const QByteArray &encKey32,
                                              const QByteArray &macKey32) {
    if (salt16.size() != SALT_SIZE || encKey32.size() != 32 || macKey32.size() != 32) return {};
    const QByteArray nonce = randomBytes(NONCE_SIZE);
    if (nonce.size() != NONCE_SIZE) return {};

    const QByteArray ciphertext = chacha20Xor(plaintext, encKey32, nonce, 1);

    QByteArray authData;
    authData.reserve(4 + SALT_SIZE + NONCE_SIZE + ciphertext.size());
    authData.append(VAULT_MAGIC, 4);
    authData.append(salt16);
    authData.append(nonce);
    authData.append(ciphertext);

    const QByteArray mac = QMessageAuthenticationCode::hash(authData, macKey32, QCryptographicHash::Sha256);

    QByteArray result;
    result.reserve(4 + SALT_SIZE + NONCE_SIZE + MAC_SIZE + ciphertext.size());
    result.append(VAULT_MAGIC, 4);
    result.append(salt16);
    result.append(nonce);
    result.append(mac);
    result.append(ciphertext);
    return result;
}

bool CryptoEngine::decryptVaultWithKeys(const QByteArray &encryptedBlob,
                                        const QByteArray &encKey32,
                                        const QByteArray &macKey32,
                                        QByteArray &outPlaintext) {
    const int headerSize = 4 + SALT_SIZE + NONCE_SIZE + MAC_SIZE;
    if (encryptedBlob.size() < headerSize || encKey32.size() != 32 || macKey32.size() != 32) return false;
    if (std::memcmp(encryptedBlob.constData(), VAULT_MAGIC, 4) != 0) return false;

    const QByteArray salt = encryptedBlob.mid(4, SALT_SIZE);
    const QByteArray nonce = encryptedBlob.mid(4 + SALT_SIZE, NONCE_SIZE);
    const QByteArray storedMac = encryptedBlob.mid(4 + SALT_SIZE + NONCE_SIZE, MAC_SIZE);
    const QByteArray ciphertext = encryptedBlob.mid(headerSize);

    QByteArray authData;
    authData.reserve(4 + SALT_SIZE + NONCE_SIZE + ciphertext.size());
    authData.append(VAULT_MAGIC, 4);
    authData.append(salt);
    authData.append(nonce);
    authData.append(ciphertext);

    const QByteArray expectedMac = QMessageAuthenticationCode::hash(authData, macKey32, QCryptographicHash::Sha256);
    if (!constantTimeEqual(storedMac, expectedMac)) return false;

    outPlaintext = chacha20Xor(ciphertext, encKey32, nonce, 1);
    return true;
}

QByteArray CryptoEngine::encryptVault(const QByteArray &plaintext, const QString &password) {
    QByteArray salt, encKey, macKey;
    if (!deriveVaultSessionKeys(password, salt, encKey, macKey)) return {};
    QByteArray result = encryptVaultWithKeys(plaintext, salt, encKey, macKey);
    encKey.fill('\0');
    macKey.fill('\0');
    return result;
}

bool CryptoEngine::decryptVault(const QByteArray &encryptedBlob,
                                const QString &password,
                                QByteArray &outPlaintext,
                                QByteArray *outSalt16,
                                QByteArray *outEncKey32,
                                QByteArray *outMacKey32) {
    const int headerSize = 4 + SALT_SIZE + NONCE_SIZE + MAC_SIZE;
    if (encryptedBlob.size() < headerSize) return false;
    if (std::memcmp(encryptedBlob.constData(), VAULT_MAGIC, 4) != 0) return false;

    const QByteArray salt = encryptedBlob.mid(4, SALT_SIZE);
    const QByteArray nonce = encryptedBlob.mid(4 + SALT_SIZE, NONCE_SIZE);
    const QByteArray storedMac = encryptedBlob.mid(4 + SALT_SIZE + NONCE_SIZE, MAC_SIZE);
    const QByteArray ciphertext = encryptedBlob.mid(headerSize);

    QByteArray keys = deriveKeysPBKDF2(password, salt, 64);
    const QByteArray encKey = keys.left(32);
    const QByteArray macKey = keys.mid(32, 32);

    QByteArray authData;
    authData.reserve(4 + SALT_SIZE + NONCE_SIZE + ciphertext.size());
    authData.append(VAULT_MAGIC, 4);
    authData.append(salt);
    authData.append(nonce);
    authData.append(ciphertext);

    const QByteArray expectedMac = QMessageAuthenticationCode::hash(authData, macKey, QCryptographicHash::Sha256);
    if (!constantTimeEqual(storedMac, expectedMac)) {
        keys.fill('\0');
        return false;
    }

    outPlaintext = chacha20Xor(ciphertext, encKey, nonce, 1);
    if (outSalt16) *outSalt16 = salt;
    if (outEncKey32) *outEncKey32 = encKey;
    if (outMacKey32) *outMacKey32 = macKey;
    keys.fill('\0');
    return true;
}

} // namespace WinDrop::Security

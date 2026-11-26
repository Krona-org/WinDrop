#pragma once

#include <QByteArray>
#include <QString>

namespace WinDrop::Security {

struct IdentityKeyPair {
    QByteArray publicKeyBlob;  // Кроссплатформенный Ed25519 public key (32 байта)
    QByteArray privateKeyBlob; // Кроссплатформенный Ed25519 private key (64 байта: seed || pub)
    QString deviceId;          // Короткий детерминированный ID: "WD-XXXX-XXXX"
};

class CryptoEngine {
public:
    // Генерация новой пары ключей Ed25519 (одинаковый бинарный формат на Windows и Android)
    static bool generateIdentity(IdentityKeyPair &outIdentity);

    // Вычисление короткого читаемого ID устройства из публичного ключа ("WD-7F3A-9C12")
    static QString deriveDeviceId(const QByteArray &publicKeyBlob);

    // Вычисление 6-значного кода безопасности (TOFU) для пары публичных ключей ("482 915")
    static QString computeSafetyCode(const QByteArray &pubKeyA, const QByteArray &pubKeyB);

    // Криптографическая подпись данных (Ed25519, 64 байта)
    static QByteArray signData(const QByteArray &privateKeyBlob, const QByteArray &data);

    // Проверка подписи (Ed25519)
    static bool verifySignature(const QByteArray &publicKeyBlob,
                                const QByteArray &data,
                                const QByteArray &signature);

    // Шифрование локального хранилища: PBKDF2-HMAC-SHA256 + ChaCha20 + HMAC-SHA256 (Encrypt-then-MAC)
    // Формат: "WDV2" (4B) | salt (16B) | nonce (12B) | mac (32B) | ciphertext
    static QByteArray encryptVault(const QByteArray &plaintext, const QString &password);

    // Быстрое перешифрование с уже вычисленными при входе ключами (новый случайный nonce, <1 мс)
    static bool deriveVaultSessionKeys(const QString &password,
                                       QByteArray &outSalt16,
                                       QByteArray &outEncKey32,
                                       QByteArray &outMacKey32);
    static QByteArray encryptVaultWithKeys(const QByteArray &plaintext,
                                           const QByteArray &salt16,
                                           const QByteArray &encKey32,
                                           const QByteArray &macKey32);
    static bool decryptVaultWithKeys(const QByteArray &encryptedBlob,
                                     const QByteArray &encKey32,
                                     const QByteArray &macKey32,
                                     QByteArray &outPlaintext);

    // Расшифровка и проверка подлинности (с возвратом ключей сессии для быстрого сохранения)
    static bool decryptVault(const QByteArray &encryptedBlob,
                             const QString &password,
                             QByteArray &outPlaintext,
                             QByteArray *outSalt16 = nullptr,
                             QByteArray *outEncKey32 = nullptr,
                             QByteArray *outMacKey32 = nullptr);

    // Криптостойкие случайные байты и SHA-256 / SHA-512
    static QByteArray randomBytes(int length);
    static QByteArray sha256(const QByteArray &data);
    static QByteArray sha512(const QByteArray &data);

private:
    static QByteArray deriveKeysPBKDF2(const QString &password,
                                       const QByteArray &salt,
                                       int keyLenBytes);
    static QByteArray chacha20Xor(const QByteArray &input,
                                  const QByteArray &key32,
                                  const QByteArray &nonce12,
                                  uint32_t counter = 1);
};

} // namespace WinDrop::Security

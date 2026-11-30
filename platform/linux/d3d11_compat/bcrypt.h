#pragma once
// Linux (DXVK-native): BCryptHash with BCRYPT_SHA256_ALG_HANDLE, as the
// renderer's shader cache uses it, on OpenSSL's SHA-256.
#include <windows.h>
#include <openssl/sha.h>
typedef void *BCRYPT_ALG_HANDLE;
#define BCRYPT_SHA256_ALG_HANDLE ((BCRYPT_ALG_HANDLE)0x00000041)
inline LONG BCryptHash(BCRYPT_ALG_HANDLE alg, unsigned char *, ULONG, unsigned char *input, ULONG input_bytes,
                       unsigned char *output, ULONG output_bytes) {
    if (alg != BCRYPT_SHA256_ALG_HANDLE || output_bytes != 32) return -1;
    SHA256(input, input_bytes, output);
    return 0;
}
#define BCRYPT_SHA256_ALGORITHM L"SHA256"
inline LONG BCryptOpenAlgorithmProvider(BCRYPT_ALG_HANDLE *alg, const wchar_t *, const wchar_t *, ULONG) {
    *alg = BCRYPT_SHA256_ALG_HANDLE;
    return 0;
}
inline LONG BCryptCloseAlgorithmProvider(BCRYPT_ALG_HANDLE, ULONG) { return 0; }

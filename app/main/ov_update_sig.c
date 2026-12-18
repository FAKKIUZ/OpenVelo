/* openvelo: see ov_update_sig.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include "mbedtls/pk.h"
#include "ov_sha256.h"
#include "ov_update_key.h"
#include "ov_update_sig.h"

bool ov_update_sig_ok(const void *msg, size_t len, const void *sig, size_t sig_len)
{
    static const unsigned char key[] = OV_UPDATE_PUBKEY;
    uint8_t hash[32];
    ov_sha256_t h;
    ov_sha256_init(&h);
    ov_sha256_update(&h, msg, len);
    ov_sha256_finish(&h, hash);
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool ok = mbedtls_pk_parse_public_key(&pk, key, sizeof key) == 0 &&
              mbedtls_pk_can_do(&pk, MBEDTLS_PK_ECDSA) && mbedtls_pk_get_bitlen(&pk) == 256 &&
              mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof hash, sig, sig_len) == 0;
    mbedtls_pk_free(&pk);
    return ok;
}

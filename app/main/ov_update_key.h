/* openvelo: the public key that release manifests are checked against (docs/adr/010-self-update.md). The private key is not
 * in the repository. Also read by tools/release_fw.py. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#define OV_UPDATE_PUBKEY \
    "-----BEGIN PUBLIC KEY-----\n" \
    "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAETl+iGXmy2soCT3zItXLB+g5vVyXA\n" \
    "Qa/qTBzn7oKQAae0L43ZAIK7sQRRWsC3dL++VfiEZ8KOBaEJNwHJWDSBRw==\n" \
    "-----END PUBLIC KEY-----\n"

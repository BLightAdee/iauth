// SPDX-License-Identifier: GPL-3.0-or-later
//
// In-place CodeDirectory main code-slot hash refresh for FairPlay-decrypted
// Mach-O binaries.
//
// FairPlay decryption flips LC_ENCRYPTION_INFO*.cryptid to 0 and decrypts the
// protected pages, invalidating the original CodeDirectory main hash slots.
// Rewriting only those mismatched main code-slot hashes in place preserves file
// size, flags, TeamID, SigningID, special-slot hashes (Info.plist, resources,
// XML/DER entitlements), requirements, pre-encryption table, and CMS blob so
// kernel page validation (CS_VALID) and csops entitlement queries succeed.
#pragma once

#include <CommonCrypto/CommonDigest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <set>

namespace idroid::codesign {

struct RefreshStats {
  size_t updated_slices = 0;
  size_t updated_cds = 0;
  size_t updated_slots = 0;
};

namespace detail {

inline uint32_t le32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}

inline uint32_t be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) |
         uint32_t(p[3]);
}

inline uint64_t be64(const uint8_t* p) {
  return (uint64_t(be32(p)) << 32) | uint64_t(be32(p + 4));
}

inline bool add_fits(uint64_t a, uint64_t b, uint64_t limit) {
  return a <= limit && b <= limit - a;
}

inline bool mul_fits(uint64_t a, uint64_t b, uint64_t* out) {
  if (a != 0 && b > UINT64_MAX / a) return false;
  *out = a * b;
  return true;
}

inline bool compute_page_hash(uint8_t hash_type, const uint8_t* data, size_t len,
                              uint8_t out[48], size_t* out_size) {
  if (len > UINT32_MAX) return false;
  switch (hash_type) {
    case 1:  // CS_HASHTYPE_SHA1
      CC_SHA1(data, static_cast<CC_LONG>(len), out);
      *out_size = 20;
      return true;
    case 2:  // CS_HASHTYPE_SHA256
      CC_SHA256(data, static_cast<CC_LONG>(len), out);
      *out_size = 32;
      return true;
    case 3:  // CS_HASHTYPE_SHA256_TRUNCATED
      CC_SHA256(data, static_cast<CC_LONG>(len), out);
      *out_size = 20;
      return true;
    case 4:  // CS_HASHTYPE_SHA384
      CC_SHA384(data, static_cast<CC_LONG>(len), out);
      *out_size = 48;
      return true;
    default:
      return false;
  }
}

inline size_t expected_hash_size(uint8_t hash_type) {
  switch (hash_type) {
    case 1:
    case 3:
      return 20;
    case 2:
      return 32;
    case 4:
      return 48;
    default:
      return 0;
  }
}

inline bool refresh_codedirectory(uint8_t* slice, uint64_t sig_off, uint8_t* cd,
                                  uint64_t cd_len, size_t* out_updated_slots) {
  constexpr uint32_t kCodeDirectoryMagic = 0xfade0c02u;
  if (cd_len < 44 || be32(cd) != kCodeDirectoryMagic) return false;
  uint32_t declared_len = be32(cd + 4);
  if (declared_len < 44 || declared_len > cd_len) return false;
  cd_len = declared_len;

  uint32_t version = be32(cd + 8);
  uint64_t header_size = 44;
  if (version >= 0x20100u) {
    header_size = 48;
    if (cd_len < header_size || be32(cd + 44) != 0) return false;
  }
  if (version >= 0x20200u) header_size = 52;
  uint64_t code_limit = be32(cd + 32);
  if (version >= 0x20300u) {
    header_size = 64;
    if (cd_len < header_size) return false;
    if (code_limit == 0) code_limit = be64(cd + 56);
  }
  if (version >= 0x20400u) header_size = 88;
  if (version >= 0x20500u) header_size = 96;
  if (version >= 0x20600u) header_size = 108;
  if (cd_len < header_size) return false;

  uint32_t hash_offset = be32(cd + 16);
  uint32_t n_code = be32(cd + 28);
  uint8_t hash_size = cd[36];
  uint8_t hash_type = cd[37];
  uint8_t page_shift = cd[39];

  size_t need_hash_size = expected_hash_size(hash_type);
  if (need_hash_size == 0 || hash_size != need_hash_size || page_shift > 30) return false;
  if (code_limit == 0 || code_limit > sig_off) return false;

  uint64_t page_size = (page_shift == 0) ? code_limit : (uint64_t(1) << page_shift);
  if (page_size == 0) return false;
  uint64_t need_slots = code_limit / page_size + ((code_limit % page_size) != 0 ? 1 : 0);
  if (n_code != need_slots) return false;

  uint64_t table_bytes = 0;
  if (!mul_fits(n_code, hash_size, &table_bytes)) return false;
  if (hash_offset < header_size || !add_fits(hash_offset, table_bytes, cd_len)) return false;

  uint8_t digest[48];
  size_t digest_len = 0;
  size_t updated = 0;
  uint8_t* table = cd + hash_offset;
  for (uint32_t slot = 0; slot < n_code; ++slot) {
    uint64_t start = uint64_t(slot) * page_size;
    uint64_t chunk = std::min<uint64_t>(page_size, code_limit - start);
    if (!compute_page_hash(hash_type, slice + start, static_cast<size_t>(chunk),
                           digest, &digest_len) ||
        digest_len != hash_size) {
      return false;
    }
    uint8_t* dst = table + uint64_t(slot) * hash_size;
    if (std::memcmp(dst, digest, hash_size) != 0) {
      std::memcpy(dst, digest, hash_size);
      ++updated;
    }
  }
  *out_updated_slots = updated;
  return true;
}

inline bool refresh_slice(uint8_t* slice, size_t slice_size, RefreshStats* stats) {
  constexpr uint32_t kMhMagic = 0xfeedfaceu;
  constexpr uint32_t kMhMagic64 = 0xfeedfacfu;
  constexpr uint32_t kLcCodeSignature = 0x1du;
  constexpr uint32_t kLcEncryptionInfo = 0x21u;
  constexpr uint32_t kLcEncryptionInfo64 = 0x2cu;
  constexpr uint32_t kEmbeddedSignatureMagic = 0xfade0cc0u;
  constexpr uint32_t kCodeDirectoryMagic = 0xfade0c02u;

  if (slice_size < 28) return false;
  uint32_t magic = le32(slice);
  size_t header_size = 0;
  if (magic == kMhMagic) {
    header_size = 28;
  } else if (magic == kMhMagic64) {
    header_size = 32;
  } else {
    return false;
  }
  if (slice_size < header_size) return false;

  uint32_t ncmds = le32(slice + 16);
  uint32_t sizeofcmds = le32(slice + 20);
  if (sizeofcmds > (16u << 20) || !add_fits(header_size, sizeofcmds, slice_size)) return false;

  bool has_enc = false;
  uint32_t crypt_id = 1;
  bool has_sig = false;
  uint64_t sig_off = 0;
  uint64_t sig_size = 0;

  size_t off = header_size;
  size_t end = header_size + sizeofcmds;
  for (uint32_t i = 0; i < ncmds; ++i) {
    if (end - off < 8) return false;
    uint32_t cmd = le32(slice + off);
    uint32_t cmdsize = le32(slice + off + 4);
    if (cmdsize < 8 || cmdsize > end - off) return false;
    if (cmd == kLcEncryptionInfo && cmdsize >= 20) {
      has_enc = true;
      crypt_id = le32(slice + off + 16);
    } else if (cmd == kLcEncryptionInfo64 && cmdsize >= 24) {
      has_enc = true;
      crypt_id = le32(slice + off + 16);
    } else if (cmd == kLcCodeSignature && cmdsize >= 16) {
      has_sig = true;
      sig_off = le32(slice + off + 8);
      sig_size = le32(slice + off + 12);
    }
    off += cmdsize;
  }

  // Only refresh slices with LC_ENCRYPTION_INFO* decrypted to cryptid == 0.
  if (!has_enc || crypt_id != 0 || !has_sig || sig_size < 12) return false;
  if (!add_fits(sig_off, sig_size, slice_size)) return false;

  uint8_t* sig = slice + sig_off;
  if (be32(sig) != kEmbeddedSignatureMagic) return false;
  uint32_t sb_total = be32(sig + 4);
  uint32_t sb_count = be32(sig + 8);
  if (sb_total < 12 || sb_total > sig_size || sb_count > 1024 ||
      sb_count > (sb_total - 12) / 8) {
    return false;
  }
  uint64_t index_end = 12 + uint64_t(sb_count) * 8;

  std::set<uint32_t> seen_offsets;
  size_t slice_cds = 0;
  size_t slice_slots = 0;
  for (uint32_t i = 0; i < sb_count; ++i) {
    uint32_t blob_off = be32(sig + 16 + size_t(i) * 8);
    if (blob_off < index_end || !add_fits(blob_off, 8, sb_total)) continue;
    uint32_t blob_magic = be32(sig + blob_off);
    uint32_t blob_len = be32(sig + blob_off + 4);
    if (blob_magic != kCodeDirectoryMagic) continue;
    if (blob_len < 44 || !add_fits(blob_off, blob_len, sb_total)) continue;
    if (!seen_offsets.insert(blob_off).second) continue;

    size_t cd_slots = 0;
    if (refresh_codedirectory(slice, sig_off, sig + blob_off, blob_len, &cd_slots) &&
        cd_slots > 0) {
      ++slice_cds;
      slice_slots += cd_slots;
    }
  }
  if (slice_cds == 0) return false;
  if (stats) {
    ++stats->updated_slices;
    stats->updated_cds += slice_cds;
    stats->updated_slots += slice_slots;
  }
  return true;
}

}  // namespace detail

// Refresh main code-slot hashes inside every decrypted (cryptid == 0) Mach-O
// slice in `data`. Returns true when at least one slot was updated.
inline bool refresh_macho_codesign_hashes(uint8_t* data, size_t size,
                                          RefreshStats* out_stats = nullptr) {
  constexpr uint32_t kFatMagicBE = 0xcafebabeu;
  constexpr uint32_t kFatMagic64BE = 0xcafebabfu;

  if (!data || size < 28) return false;
  RefreshStats stats{};
  uint32_t be_magic = detail::be32(data);
  if (be_magic == kFatMagicBE || be_magic == kFatMagic64BE) {
    const bool is64 = (be_magic == kFatMagic64BE);
    const uint64_t arch_size = is64 ? 32 : 20;
    uint32_t nfat = detail::be32(data + 4);
    uint64_t table_bytes = 0;
    if (nfat == 0 || nfat > 64 || !detail::mul_fits(nfat, arch_size, &table_bytes) ||
        !detail::add_fits(8, table_bytes, size)) {
      return false;
    }
    uint64_t table_end = 8 + table_bytes;
    for (uint32_t i = 0; i < nfat; ++i) {
      const uint8_t* entry = data + 8 + uint64_t(i) * arch_size;
      uint64_t slice_off = is64 ? detail::be64(entry + 8) : detail::be32(entry + 8);
      uint64_t slice_sz = is64 ? detail::be64(entry + 16) : detail::be32(entry + 12);
      if (slice_off < table_end || slice_sz < 28 ||
          !detail::add_fits(slice_off, slice_sz, size)) {
        continue;
      }
      detail::refresh_slice(data + slice_off, static_cast<size_t>(slice_sz), &stats);
    }
  } else {
    detail::refresh_slice(data, size, &stats);
  }
  if (out_stats) *out_stats = stats;
  return stats.updated_slots > 0;
}

}  // namespace idroid::codesign

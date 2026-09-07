// =============================================================================
// J30V2 闭源功能授权校验（设备指纹激活）—— ECID 版
//
//   闭源 diff_planner 程序启动时调用本模块校验授权：
//     1. 定位并读取授权文件 license.key（JSON，含 device_id / fingerprint / mac）；
//     2. 用厂商密钥（二进制内混淆存储）验证 HMAC-SHA256 签名，防止授权被篡改
//        或从一台设备移植到另一台设备；
//     3. 实时读取本机 SoC 的 ECID（Embedded Chip ID，eFuse 出厂烧录、芯片级
//        唯一、不可修改），计算当前指纹，与授权文件内指纹逐一比对，
//        仅 J30V2 且指纹一致的设备放行。
//
//   指纹 = SHA-256(ECID 文件原始字节)。ECID 由芯片 eFuse 熔断而成，不受
//   重启/换电/网卡枚举影响，也无法通过改写 EEPROM 伪造，是比网卡 MAC、
//   eMMC CID、DT 序列号更可靠的授权绑定依据（多候选路径兼容各 JetPack
//   版本，见 ReadEcid()）。
//
//   本文件自包含（仅标准 C++），无第三方依赖，方便在无 ROS 环境下单独测试；
//   校验逻辑编译进闭源二进制，无法通过修改外部脚本绕过。
//
//   ⚠️ 与 closed/generate_fingerprint.sh 的候选路径顺序和哈希算法必须一致，
//      否则授权校验将失败。修改任一侧时须同步修改另一侧。
//
//   错误码：
//     kOk                    = 0 校验通过
//     kLicenseNotFound       = 1 未找到授权文件
//     kLicenseParseError     = 2 授权文件格式错误
//     kMacMismatch           = 3 授权签名校验失败（被篡改或伪造）
//     kFingerprintMismatch   = 4 授权与当前设备指纹不一致（非本机授权）
//     kHardwareUnavailable   = 5 无法读取 ECID（非 Jetson 平台）
// =============================================================================
#ifndef PLAN_MANAGE_LICENSE_CHECK_H_
#define PLAN_MANAGE_LICENSE_CHECK_H_

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace j30v2_license {

enum {
  kOk = 0,
  kLicenseNotFound = 1,
  kLicenseParseError = 2,
  kMacMismatch = 3,
  kFingerprintMismatch = 4,
  kHardwareUnavailable = 5,
};

struct LicenseInfo {
  std::string device_id;    // 授权绑定的设备 ID，如 J30V2-XXXXXXXX
  std::string fingerprint;  // 授权绑定的设备指纹（64 位小写十六进制）
  std::string mac;          // HMAC-SHA256 签名（64 位小写十六进制）
};

// -----------------------------------------------------------------------------
// SHA-256（标准算法，无外部依赖）
// -----------------------------------------------------------------------------
namespace {

const uint32_t kSha256K[64] = {
    0x428a2f98UL, 0x71374491UL, 0xb5c0fbcfUL, 0xe9b5dba5UL, 0x3956c25bUL,
    0x59f111f1UL, 0x923f82a4UL, 0xab1c5ed5UL, 0xd807aa98UL, 0x12835b01UL,
    0x243185beUL, 0x550c7dc3UL, 0x72be5d74UL, 0x80deb1feUL, 0x9bdc06a7UL,
    0xc19bf174UL, 0xe49b69c1UL, 0xefbe4786UL, 0x0fc19dc6UL, 0x240ca1ccUL,
    0x2de92c6fUL, 0x4a7484aaUL, 0x5cb0a9dcUL, 0x76f988daUL, 0x983e5152UL,
    0xa831c66dUL, 0xb00327c8UL, 0xbf597fc7UL, 0xc6e00bf3UL, 0xd5a79147UL,
    0x06ca6351UL, 0x14292967UL, 0x27b70a85UL, 0x2e1b2138UL, 0x4d2c6dfcUL,
    0x53380d13UL, 0x650a7354UL, 0x766a0abbUL, 0x81c2c92eUL, 0x92722c85UL,
    0xa2bfe8a1UL, 0xa81a664bUL, 0xc24b8b70UL, 0xc76c51a3UL, 0xd192e819UL,
    0xd6990624UL, 0xf40e3585UL, 0x106aa070UL, 0x19a4c116UL, 0x1e376c08UL,
    0x2748774cUL, 0x34b0bcb5UL, 0x391c0cb3UL, 0x4ed8aa4aUL, 0x5b9cca4fUL,
    0x682e6ff3UL, 0x748f82eeUL, 0x78a5636fUL, 0x84c87814UL, 0x8cc70208UL,
    0x90befffaUL, 0xa4506cebUL, 0xbef9a3f7UL, 0xc67178f2UL};

class Sha256 {
 public:
  Sha256() { Init(); }

  void Init() {
    state_[0] = 0x6a09e667UL; state_[1] = 0xbb67ae85UL;
    state_[2] = 0x3c6ef372UL; state_[3] = 0xa54ff53aUL;
    state_[4] = 0x510e527fUL; state_[5] = 0x9b05688cUL;
    state_[6] = 0x1f83d9abUL; state_[7] = 0x5be0cd19UL;
    total_bytes_ = 0;
    buf_len_ = 0;
  }

  void Update(const void* data, size_t len) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    total_bytes_ += len;
    while (len > 0) {
      const size_t take = (64 - buf_len_ < len) ? 64 - buf_len_ : len;
      memcpy(buf_ + buf_len_, p, take);
      buf_len_ += take;
      p += take;
      len -= take;
      if (buf_len_ == 64) {
        Transform(buf_);
        buf_len_ = 0;
      }
    }
  }

  void Final(uint8_t digest[32]) {
    const uint64_t bits = total_bytes_ * 8;
    const uint8_t one = 0x80;
    Update(&one, 1);
    uint8_t zero = 0;
    while (buf_len_ != 56) Update(&zero, 1);
    uint8_t len_be[8];
    for (int i = 0; i < 8; ++i) len_be[i] = static_cast<uint8_t>(bits >> (56 - 8 * i));
    Update(len_be, 8);
    for (int i = 0; i < 8; ++i) {
      digest[4 * i]     = static_cast<uint8_t>(state_[i] >> 24);
      digest[4 * i + 1] = static_cast<uint8_t>(state_[i] >> 16);
      digest[4 * i + 2] = static_cast<uint8_t>(state_[i] >> 8);
      digest[4 * i + 3] = static_cast<uint8_t>(state_[i]);
    }
  }

 private:
  static uint32_t Rotr(uint32_t v, int n) { return (v >> n) | (v << (32 - n)); }

  void Transform(const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = (uint32_t(block[4 * i]) << 24) | (uint32_t(block[4 * i + 1]) << 16) |
             (uint32_t(block[4 * i + 2]) << 8) | uint32_t(block[4 * i + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      const uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
    uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
    for (int i = 0; i < 64; ++i) {
      const uint32_t s1 = Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25);
      const uint32_t ch = (e & f) ^ (~e & g);
      const uint32_t t1 = h + s1 + ch + kSha256K[i] + w[i];
      const uint32_t s0 = Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t t2 = s0 + maj;
      h = g; g = f; f = e; e = d + t1;
      d = c; c = b; b = a; a = t1 + t2;
    }
    state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
    state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
  }

  uint32_t state_[8];
  uint64_t total_bytes_;
  uint8_t buf_[64];
  size_t buf_len_;
};

// 厂商密钥：二进制内混淆存储（异或轮转），防止肉眼/字符串工具直接读出。
// 生产环境更换密钥时，用以下方式重新生成数组并替换：
//   python3 -c "
//   s=b'<新密钥>'; key=bytes([0xA5,0x3C,0x7E,0x1B])
//   print(', '.join('0x%02X'%(b^key[i%4]) for i,b in enumerate(s)))"
// 注意：新密钥必须与厂商侧 generate_license.py 使用的密钥一致。
const uint8_t kObfuscatedSecret[] = {
    0xCF, 0x0F, 0x4E, 0x6D, 0x97, 0x11, 0x1A, 0x7E, 0xD3, 0x11, 0x0D, 0x7E,
    0xC6, 0x4E, 0x1B, 0x6F, 0x88, 0x5F, 0x16, 0x7A, 0xCB, 0x5B, 0x1B, 0x36,
    0xC8, 0x59};
const uint8_t kObfuscationKey[4] = {0xA5, 0x3C, 0x7E, 0x1B};

std::string DecodeSecret() {
  std::string out;
  for (size_t i = 0; i < sizeof(kObfuscatedSecret); ++i) {
    out += static_cast<char>(kObfuscatedSecret[i] ^ kObfuscationKey[i % 4]);
  }
  return out;
}

std::string ToHex(const uint8_t* data, size_t len) {
  static const char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; ++i) {
    out += kHex[data[i] >> 4];
    out += kHex[data[i] & 0x0F];
  }
  return out;
}

bool IsHexLower(const std::string& s) {
  for (char c : s) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return !s.empty();
}

// 去首尾空白与 NUL（与脚本 A 的 trim / tr -d '\000' 行为一致）
void Trim(std::string* s) {
  size_t b = 0;
  while (b < s->size() && (s->at(b) == '\0' || (s->at(b) >= 0x01 && s->at(b) <= ' '))) ++b;
  size_t e = s->size();
  while (e > b && (s->at(e - 1) == '\0' || (s->at(e - 1) >= 0x01 && s->at(e - 1) <= ' '))) --e;
  *s = s->substr(b, e - b);
}

}  // namespace

// -----------------------------------------------------------------------------
// 对外接口
// -----------------------------------------------------------------------------

std::string Sha256Hex(const std::string& data) {
  Sha256 ctx;
  ctx.Update(data.data(), data.size());
  uint8_t digest[32];
  ctx.Final(digest);
  return ToHex(digest, 32);
}

std::string HmacSha256Hex(const std::string& key, const std::string& message) {
  uint8_t k[64];
  if (key.size() > 64) {
    Sha256 ctx;
    ctx.Update(key.data(), key.size());
    ctx.Final(k);
  } else {
    memcpy(k, key.data(), key.size());
    memset(k + key.size(), 0, 64 - key.size());
  }
  uint8_t ipad[64], opad[64];
  for (int i = 0; i < 64; ++i) {
    ipad[i] = k[i] ^ 0x36;
    opad[i] = k[i] ^ 0x5C;
  }
  Sha256 inner;
  inner.Update(ipad, 64);
  inner.Update(message.data(), message.size());
  uint8_t inner_digest[32];
  inner.Final(inner_digest);

  Sha256 outer;
  outer.Update(opad, 64);
  outer.Update(inner_digest, 32);
  uint8_t digest[32];
  outer.Final(digest);
  return ToHex(digest, 32);
}

// ECID（Embedded Chip ID）候选路径，顺序与 generate_fingerprint.sh 完全一致：
//   $J30V2_ECID_PATH            （环境变量覆盖，测试/调试用）
//   /proc/device-tree/chosen/ecid             (JetPack 4)
//   /sys/devices/platform/efuse-burn/ecid     (JetPack 5)
//   /sys/devices/platform/tegra-fuse/ecid
//   /sys/module/tegra_fuse/parameters/tegra_chip_uid
//   /sys/module/fuse_burn/parameters/tegra_chip_uid
// ECID 为芯片 eFuse 出厂烧录的唯一标识（不可修改），作为授权绑定的硬件依据。
// 取第一个可读且非空的文件，原始字节逐字参与指纹哈希（不裁剪、不转码）。
bool ReadEcid(std::string* content) {
  const char* kEcidPaths[] = {
      "/proc/device-tree/chosen/ecid",
      "/sys/devices/platform/efuse-burn/ecid",
      "/sys/devices/platform/tegra-fuse/ecid",
      "/sys/module/tegra_fuse/parameters/tegra_chip_uid",
      "/sys/module/fuse_burn/parameters/tegra_chip_uid",
  };
  const char* env = getenv("J30V2_ECID_PATH");
  std::vector<std::string> candidates;
  if (env && *env) candidates.push_back(env);
  for (const char* p : kEcidPaths) candidates.push_back(p);

  for (const std::string& path : candidates) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) continue;
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (bytes.empty()) continue;
    *content = bytes;
    return true;
  }
  return false;
}

// 采集本机硬件指纹原材料：ECID 原始字节（与 generate_fingerprint.sh 一致）。
// 全部候选路径不可读返回 false。
bool CollectHardwareRaw(std::string* raw) {
  std::string ecid;
  if (!ReadEcid(&ecid)) return false;
  *raw = ecid;
  return true;
}

// 由规范化原材料推导指纹与设备 ID（与 generate_fingerprint.sh 一致）：
//   fingerprint = sha256(raw) 小写十六进制
//   device_id   = "J30V2-" + fingerprint 前 8 位大写
void DeriveIds(const std::string& raw, std::string* fingerprint, std::string* device_id) {
  const std::string fp = Sha256Hex(raw);
  std::string head = fp.substr(0, 8);
  for (char& c : head) {
    if (c >= 'a' && c <= 'f') c -= ('a' - 'A');
  }
  *fingerprint = fp;
  *device_id = "J30V2-" + head;
}

// 从授权文件 JSON 中提取字符串字段（容忍键后任意空白，键值须被双引号包裹）
bool FindJsonString(const std::string& json, const std::string& key, std::string* value) {
  const std::string needle = "\"" + key + "\"";
  size_t pos = json.find(needle);
  if (pos == std::string::npos) return false;
  pos += needle.size();
  while (pos < json.size() && (json[pos] == ':' || json[pos] == ' ' || json[pos] == '\t' ||
                               json[pos] == '\r' || json[pos] == '\n')) {
    ++pos;
  }
  if (pos >= json.size() || json[pos] != '"') return false;
  ++pos;
  const size_t end = json.find('"', pos);
  if (end == std::string::npos) return false;
  *value = json.substr(pos, end - pos);
  return true;
}

// 常量时间比较，避免简单的时序侧信道
bool ConstantTimeEqual(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < a.size(); ++i) diff |= static_cast<uint8_t>(a[i]) ^ static_cast<uint8_t>(b[i]);
  return diff == 0;
}

// 校验单个授权文件，返回错误码。out 非空且校验通过时回填解析结果。
int VerifyLicenseFile(const std::string& path, LicenseInfo* out) {
  std::ifstream f(path, std::ios::binary);
  if (!f.is_open()) return kLicenseNotFound;
  std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  Trim(&content);
  if (content.empty()) return kLicenseParseError;

  LicenseInfo info;
  if (!FindJsonString(content, "device_id", &info.device_id) ||
      !FindJsonString(content, "fingerprint", &info.fingerprint) ||
      !FindJsonString(content, "mac", &info.mac)) {
    return kLicenseParseError;
  }
  if (info.device_id.compare(0, 6, "J30V2-") != 0 ||
      info.fingerprint.size() != 64 || !IsHexLower(info.fingerprint) ||
      info.mac.size() != 64 || !IsHexLower(info.mac)) {
    return kLicenseParseError;
  }

  // 1) HMAC-SHA256 验签：防止授权被篡改或从一台设备移植到另一台设备
  const std::string message = "device_id=" + info.device_id + "&fingerprint=" + info.fingerprint;
  const std::string expect_mac = HmacSha256Hex(DecodeSecret(), message);
  if (!ConstantTimeEqual(expect_mac, info.mac)) return kMacMismatch;

  // 2) 实时采集本机硬件，计算当前指纹
  std::string raw;
  if (!CollectHardwareRaw(&raw)) return kHardwareUnavailable;
  std::string local_fingerprint, local_device_id;
  DeriveIds(raw, &local_fingerprint, &local_device_id);

  // 3) 指纹与设备 ID 逐一比对，仅本机授权放行
  if (info.fingerprint != local_fingerprint || info.device_id != local_device_id) {
    return kFingerprintMismatch;
  }

  if (out) *out = info;
  return kOk;
}

// 默认授权文件搜索路径（优先级从高到低）：
//   1. 环境变量 J30V2_LICENSE_PATH 指定的路径
//   2. 需求文档约定路径 /Diff-Navigation/closed/license.key
//   3. ~/Diff-Navigation/closed/license.key
//   4. 相对当前工作目录 ./closed/license.key
//   5. 相对当前工作目录 ./license.key
//   6. 旧版静态授权路径 /opt/j30v2/license.key（兼容历史部署）
// 每个路径同时尝试 .key 与 .dat 两种扩展名。
std::vector<std::string> DefaultLicensePaths() {
  std::vector<std::string> bases;
  const char* env = getenv("J30V2_LICENSE_PATH");
  if (env && *env) bases.push_back(env);
  bases.push_back("/Diff-Navigation/closed/license.key");
  const char* home = getenv("HOME");
  if (home && *home) bases.push_back(std::string(home) + "/Diff-Navigation/closed/license.key");
  bases.push_back("./closed/license.key");
  bases.push_back("./license.key");
  bases.push_back("/opt/j30v2/license.key");

  std::vector<std::string> paths;
  for (const std::string& base : bases) {
    paths.push_back(base);
    if (base.size() > 4 && base.compare(base.size() - 4, 4, ".key") == 0) {
      paths.push_back(base.substr(0, base.size() - 4) + ".dat");
    }
  }
  return paths;
}

// 依次尝试候选路径，返回首个「文件存在但校验失败」的错误码；
// 全部不存在返回 kLicenseNotFound。
int VerifyLicense(const std::vector<std::string>& paths, LicenseInfo* out = nullptr) {
  for (const std::string& path : paths) {
    const int rc = VerifyLicenseFile(path, out);
    if (rc != kLicenseNotFound) return rc;
  }
  return kLicenseNotFound;
}

}  // namespace j30v2_license

#endif  // PLAN_MANAGE_LICENSE_CHECK_H_

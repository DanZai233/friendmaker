#include "gamepad_tls.h"

#include <LittleFS.h>
#include <esp_system.h>
#include <mbedtls/oid.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>
#include <time.h>

namespace {
constexpr char kCaPath[] = "/gamepad-ca.pem";
constexpr char kKeyPath[] = "/gamepad-ca-key.pem";
String caPem;
String caKeyPem;
String leafKeyPem;
String leafPem;

String loadPem(const char *path) {
  File file = LittleFS.open(path);
  if (!file || file.size() > 1536) return {};
  return file.readString();
}

bool savePem(const char *path, const String &data) {
  File file = LittleFS.open(path, FILE_WRITE);
  return file && file.print(data) == data.length();
}

int randomBytes(void *, unsigned char *out, size_t size) {
  esp_fill_random(out, size);
  return 0;
}

bool dates(char *start, char *end, unsigned days) {
  // Use the firmware build date so certificate issuance also works on the offline hotspot.
  const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char buildDate[] = __DATE__;
  const char month[] = {buildDate[0], buildDate[1], buildDate[2], 0};
  const char *found = strstr(months, month);
  if (!found) return false;
  struct tm calendar = {};
  calendar.tm_mon = (found - months) / 3;
  calendar.tm_mday = atoi(buildDate + 4);
  calendar.tm_year = atoi(buildDate + 7) - 1900;
  time_t first = mktime(&calendar) - 14 * 86400;
  time_t last = first + time_t(days) * 86400;
  struct tm utc;
  return gmtime_r(&first, &utc) && strftime(start, 16, "%Y%m%d%H%M%S", &utc) &&
      gmtime_r(&last, &utc) && strftime(end, 16, "%Y%m%d%H%M%S", &utc);
}

String makeCertificate(mbedtls_pk_context &subjectKey, mbedtls_pk_context &issuerKey, IPAddress address, bool root) {
  mbedtls_x509write_cert certificate;
  mbedtls_mpi serial;
  mbedtls_x509write_crt_init(&certificate);
  mbedtls_mpi_init(&serial);
  uint8_t serialBytes[16];
  randomBytes(nullptr, serialBytes, sizeof(serialBytes));
  serialBytes[0] &= 0x7f;
  serialBytes[0] |= 1;
  mbedtls_x509write_crt_set_version(&certificate, MBEDTLS_X509_CRT_VERSION_3);
  mbedtls_x509write_crt_set_md_alg(&certificate, MBEDTLS_MD_SHA256);
  mbedtls_x509write_crt_set_subject_key(&certificate, &subjectKey);
  mbedtls_x509write_crt_set_issuer_key(&certificate, &issuerKey);
  constexpr char caName[] = "CN=Friend Maker S3 Local CA";
  const auto subject = root ? String(caName) : String("CN=") + address.toString();
  char start[16], end[16];
  int result = dates(start, end, root ? 3650 : 397) ? 0 : -1;
  if (!result) result = mbedtls_mpi_read_binary(&serial, serialBytes, sizeof(serialBytes));
  if (!result) result = mbedtls_x509write_crt_set_serial(&certificate, &serial);
  if (!result) result = mbedtls_x509write_crt_set_subject_name(&certificate, subject.c_str());
  if (!result) result = mbedtls_x509write_crt_set_issuer_name(&certificate, caName);
  if (!result) result = mbedtls_x509write_crt_set_validity(&certificate, start, end);
  if (!result) result = mbedtls_x509write_crt_set_basic_constraints(&certificate, root, root ? 0 : -1);
  if (!result) result = mbedtls_x509write_crt_set_key_usage(&certificate,
      root ? MBEDTLS_X509_KU_KEY_CERT_SIGN | MBEDTLS_X509_KU_CRL_SIGN : MBEDTLS_X509_KU_DIGITAL_SIGNATURE);
  if (!root && !result) {
    // The iPAddress GeneralName is an implicitly tagged octet string.
    const uint8_t san[] = {0x30, 12, 0x87, 4, address[0], address[1], address[2], address[3],
                            0x87, 4, 192, 168, 4, 1};
    const uint8_t serverAuth[] = {0x30, 10, 0x06, 8, 0x2b, 6, 1, 5, 5, 7, 3, 1};
    result = mbedtls_x509write_crt_set_extension(&certificate,
        MBEDTLS_OID_SUBJECT_ALT_NAME, MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME), 0, san, sizeof(san));
    if (!result) result = mbedtls_x509write_crt_set_extension(&certificate,
        MBEDTLS_OID_EXTENDED_KEY_USAGE, MBEDTLS_OID_SIZE(MBEDTLS_OID_EXTENDED_KEY_USAGE), 0,
        serverAuth, sizeof(serverAuth));
  }
  unsigned char pem[1536];
  if (!result) result = mbedtls_x509write_crt_pem(&certificate, pem, sizeof(pem), randomBytes, nullptr);
  mbedtls_mpi_free(&serial);
  mbedtls_x509write_crt_free(&certificate);
  return result ? String() : String(reinterpret_cast<const char *>(pem));
}

int generateKey(mbedtls_pk_context &key, String &pem) {
  int result = mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
  if (!result) result = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), randomBytes, nullptr);
  unsigned char encoded[512];
  if (!result) result = mbedtls_pk_write_key_pem(&key, encoded, sizeof(encoded));
  if (!result) pem = reinterpret_cast<const char *>(encoded);
  return result;
}
}

bool GamepadTls::prepare(IPAddress address) {
  mbedtls_pk_context issuer, leaf;
  mbedtls_pk_init(&issuer);
  mbedtls_pk_init(&leaf);
  if (caPem.isEmpty()) caPem = loadPem(kCaPath);
  if (caKeyPem.isEmpty()) caKeyPem = loadPem(kKeyPath);
  int result = -1;
  if (!caKeyPem.isEmpty() && !caPem.isEmpty()) {
    result = mbedtls_pk_parse_key(&issuer, reinterpret_cast<const unsigned char *>(caKeyPem.c_str()),
                                  caKeyPem.length() + 1, nullptr, 0);
  }
  if (result) {
    mbedtls_pk_free(&issuer);
    mbedtls_pk_init(&issuer);
    result = generateKey(issuer, caKeyPem);
    if (!result) {
      caPem = makeCertificate(issuer, issuer, address, true);
      if (caPem.isEmpty() || !savePem(kKeyPath, caKeyPem) || !savePem(kCaPath, caPem)) {
        caKeyPem = "";
        caPem = "";
        result = -1;
      }
    }
  }
  if (!result) result = generateKey(leaf, leafKeyPem);
  if (!result) leafPem = makeCertificate(leaf, issuer, address, false);
  mbedtls_pk_free(&leaf);
  mbedtls_pk_free(&issuer);
  if (result || leafPem.isEmpty()) return false;
  leafPem += caPem;
  return true;
}

const String &GamepadTls::ca() { return caPem; }
const String &GamepadTls::certificate() { return leafPem; }
const String &GamepadTls::privateKey() { return leafKeyPem; }

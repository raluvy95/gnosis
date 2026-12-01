/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ephy-engine-origin.h"
#include <gio/gio.h>
#include <string>
#include <vector>

struct _EphyEngineOrigin {
  gatomicrefcount refs;
  std::string scheme, host, serialized;
  guint16 port;
};

static std::string ascii_lower(std::string value) {
  for (auto& c : value) c = g_ascii_tolower(c);
  return value;
}

static bool is_default_port(const std::string& scheme, long port) {
  if (scheme == "http" || scheme == "ws") return port == 80;
  if (scheme == "https" || scheme == "wss") return port == 443;
  if (scheme == "ftp") return port == 21;
  return false;
}

// Accepts only dotted-quad IPv4 literals with canonical decimal octets.
static bool is_strict_ipv4(const std::string& host) {
  std::vector<std::string> parts;
  std::string part;
  for (char c : host) {
    if (c == '.') {
      parts.push_back(part);
      part.clear();
    } else {
      part += c;
    }
  }
  parts.push_back(part);
  if (parts.size() != 4) return false;
  for (const auto& octet : parts) {
    if (octet.empty() || octet.size() > 3) return false;
    if (octet.size() > 1 && octet[0] == '0') return false;
    unsigned value = 0;
    for (char c : octet) {
      if (!g_ascii_isdigit(c)) return false;
      value = value * 10 + static_cast<unsigned>(c - '0');
    }
    if (value > 255) return false;
  }
  return true;
}

// Returns an empty string whenever the host is not confidently canonical.
static std::string normalize_host(const char *raw) {
  std::string host(raw);
  if (host.empty()) return {};

  const bool bracketed = host.front() == '[';
  if (bracketed) {
    if (host.size() < 3 || host.back() != ']') return {};
    host = host.substr(1, host.size() - 2);
  }

  // IPv6 literal: hex digits, colons and embedded IPv4 dots only (no zone IDs).
  if (host.find(':') != std::string::npos) {
    for (char c : host)
      if (!g_ascii_isxdigit(c) && c != ':' && c != '.') return {};
    // Round-trip so equivalent spellings share one permission record.
    g_autoptr(GInetAddress) address = g_inet_address_new_from_string(host.c_str());
    if (!address || g_inet_address_get_family(address) != G_SOCKET_FAMILY_IPV6) return {};
    g_autofree char *text = g_inet_address_to_string(address);
    return "[" + ascii_lower(text) + "]";
  }
  if (bracketed) return {};

  // Percent-escapes, userinfo, separators and whitespace are never valid in a registered host.
  for (unsigned char c : host)
    if (c <= 0x20 || c == 0x7f || c == '%' || c == '\\' || c == '[' || c == ']' || c == '@') return {};

  g_autofree char *ascii = g_hostname_to_ascii(host.c_str());
  if (!ascii || !*ascii) return {};
  std::string canonical = ascii_lower(ascii);

  // Numeric-looking hosts may be IPv4 shorthand or hex forms that need WHATWG parsing; reject unless strict.
  std::string trimmed = canonical;
  if (trimmed.back() == '.') trimmed.pop_back();
  auto last = trimmed.substr(trimmed.rfind('.') == std::string::npos ? 0 : trimmed.rfind('.') + 1);
  bool numeric_tail = last.empty() || last.rfind("0x", 0) == 0 ||
    last.find_first_not_of("0123456789") == std::string::npos;
  if (numeric_tail && !is_strict_ipv4(trimmed)) return {};

  return canonical;
}

EphyEngineOrigin *ephy_engine_origin_new_for_uri(const char *uri) {
  if (!uri) return nullptr;
  std::string url(uri);
  // Blob and filesystem documents inherit the embedded URL's origin.
  if (g_ascii_strncasecmp(uri, "blob:", 5) == 0) url.erase(0, 5);
  else if (g_ascii_strncasecmp(uri, "filesystem:", 11) == 0) url.erase(0, 11);

  // Control characters are invalid here; a browser would strip or reinterpret them.
  for (unsigned char c : url)
    if (c < 0x20 || c == 0x7f) return nullptr;

  g_autoptr(GUri) parsed = g_uri_parse(url.c_str(), static_cast<GUriFlags>(G_URI_FLAGS_PARSE_RELAXED | G_URI_FLAGS_ENCODED), nullptr);
  if (!parsed) return nullptr;

  const char *raw_scheme = g_uri_get_scheme(parsed);
  const char *raw_host = g_uri_get_host(parsed);
  if (!raw_scheme || !raw_host || !*raw_host) return nullptr;
  auto scheme = ascii_lower(raw_scheme);
  // Opaque/local origins must never share a persistent permission record.
  if (scheme == "file") return nullptr;

  // The authority must be exactly what the URI says; backslashes and spaces are ambiguous.
  auto authority_start = url.find("//");
  if (authority_start == std::string::npos) return nullptr;
  auto authority_end = url.find_first_of("/?#", authority_start + 2);
  auto authority = url.substr(authority_start + 2, authority_end == std::string::npos ? std::string::npos : authority_end - authority_start - 2);
  if (authority.find_first_of(" \\") != std::string::npos) return nullptr;

  auto host = normalize_host(raw_host);
  if (host.empty()) return nullptr;

  // g_uri_get_port() returns -1 when no port is present.
  const gint port = g_uri_get_port(parsed);
  if (port == 0 || port > 65535) return nullptr;
  const bool explicit_port = port > 0 && !is_default_port(scheme, port);

  auto *origin = new EphyEngineOrigin;
  g_atomic_ref_count_init(&origin->refs);
  origin->scheme = scheme;
  origin->host = host;
  origin->port = explicit_port ? static_cast<guint16>(port) : 0;
  origin->serialized = scheme + "://" + host;
  if (explicit_port) origin->serialized += ":" + std::to_string(port);
  return origin;
}

EphyEngineOrigin *ephy_engine_origin_new(const char *scheme, const char *host, guint16 port) {
  if (!scheme || !host || !*host) return nullptr;
  std::string hostname(host);
  if (hostname.find(':') != std::string::npos && hostname.front() != '[') hostname = "[" + hostname + "]";
  return ephy_engine_origin_new_for_uri((std::string(scheme) + "://" + hostname + (port ? ":" + std::to_string(port) : "") + "/").c_str());
}

EphyEngineOrigin *ephy_engine_origin_ref(EphyEngineOrigin *origin) {
  g_return_val_if_fail(origin, nullptr);
  g_atomic_ref_count_inc(&origin->refs);
  return origin;
}

void ephy_engine_origin_unref(EphyEngineOrigin *origin) {
  if (origin && g_atomic_ref_count_dec(&origin->refs)) delete origin;
}

const char *ephy_engine_origin_get_protocol(EphyEngineOrigin *origin) { return origin ? origin->scheme.c_str() : nullptr; }
const char *ephy_engine_origin_get_host(EphyEngineOrigin *origin) { return origin ? origin->host.c_str() : nullptr; }
guint16 ephy_engine_origin_get_port(EphyEngineOrigin *origin) { return origin ? origin->port : 0; }
char *ephy_engine_origin_to_string(EphyEngineOrigin *origin) { return origin ? g_strdup(origin->serialized.c_str()) : nullptr; }

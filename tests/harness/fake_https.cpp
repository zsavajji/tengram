// The engine's HTTPS calls (https.h), answered here: nothing leaves the Mac. Every call is traced (ftrace) with its host, path,
// headers (the value of a key or token header masked) and body, then answered from a canned body chosen by host and path.
// FAKE_HTTPS_STATUS=<n> answers every call with that status (0: no answer) and FAKE_HTTPS_BODY as its body, FAKE_HTTPS_RETRY_AFTER
// as its Retry-After. Called from worker threads.
#include "https.h"
#include "trace.h"

#include <td/utils/JsonBuilder.h>
#include <td/utils/Slice.h>

#include <cstdlib>
#include <string>
#include <vector>

namespace {

std::string masked(const std::string &header) {
  const std::size_t colon = header.find(':');
  std::string name = colon == std::string::npos ? header : header.substr(0, colon), lower;
  for (char c : name) {
    lower += static_cast<char>(tolower(static_cast<unsigned char>(c)));
  }
  const bool secret = lower.find("key") != std::string::npos || lower.find("auth") != std::string::npos ||
                      lower.find("token") != std::string::npos;
  return secret && colon != std::string::npos ? name + ": ***" : header;
}

void trace(const char *verb, const std::string &host, const std::string &path, const std::vector<std::string> &headers,
           const std::string &body) {
  std::string h;
  for (const std::string &x : headers) {
    h += (h.empty() ? "" : " | ") + masked(x);
  }
  ftrace("https %s %s%s headers=[%s] body=%s", verb, host.c_str(), path.c_str(), h.c_str(), body.c_str());
}

bool forced(HttpsAnswer &a) {
  const char *status = getenv("FAKE_HTTPS_STATUS");
  if (!status) {
    return false;
  }
  a.status = atoi(status);
  a.body = getenv("FAKE_HTTPS_BODY") ? getenv("FAKE_HTTPS_BODY") : "";
  a.retry_after = getenv("FAKE_HTTPS_RETRY_AFTER") ? atoi(getenv("FAKE_HTTPS_RETRY_AFTER")) : 0;
  return true;
}

// Google's v2 translation: each text of `q` comes back as "<target>: <text>" (the text itself when it holds "SAME"), its source
// language "it" for a text holding "ciao" and "en" for the rest.
std::string google_body(std::string body) {
  auto parsed = td::json_decode(td::MutableSlice(body));
  std::string target = "xx";
  std::vector<std::string> texts;
  if (parsed.is_ok() && parsed.ok_ref().type() == td::JsonValue::Type::Object) {
    auto &o = parsed.ok_ref().get_object();
    td::JsonValue t = o.extract_field(td::Slice("target")), q = o.extract_field(td::Slice("q"));
    if (t.type() == td::JsonValue::Type::String) {
      target = t.get_string().str();
    }
    if (q.type() == td::JsonValue::Type::Array) {
      for (auto &x : q.get_array()) {
        texts.push_back(x.type() == td::JsonValue::Type::String ? x.get_string().str() : std::string());
      }
    }
  }
  return td::json_encode<std::string>(td::json_object([&](auto &r) {
    r("data", td::json_object([&](auto &d) {
      d("translations", td::json_array([&](auto &list) {
        for (const std::string &t : texts) {
          list(td::json_object([&](auto &one) {
            one("translatedText", t.find("SAME") != std::string::npos ? t : target + ": " + t);
            one("detectedSourceLanguage", std::string(t.find("ciao") != std::string::npos ? "it" : "en"));
          }));
        }
      }));
    }));
  }));
}

}  // namespace

HttpsAnswer https_post(const std::string &host, const std::string &path, const std::vector<std::string> &headers,
                       const std::string &body, int) {
  trace("POST", host, path, headers, body);
  HttpsAnswer a;
  if (forced(a)) {
    return a;
  }
  if (host == "translation.googleapis.com" && path == "/language/translate/v2") {
    a.status = 200;
    a.body = google_body(body);
  } else {
    a.status = 404;
  }
  return a;
}

HttpsAnswer https_get(const std::string &host, const std::string &path, const std::vector<std::string> &headers, int) {
  trace("GET", host, path, headers, "");
  HttpsAnswer a;
  if (forced(a)) {
    return a;
  }
  if (host == "nominatim.openstreetmap.org" && path.rfind("/search?", 0) == 0) {
    a.status = 200;
    // a query holding "nothing" finds nothing; the others get two places and the two a client must skip
    a.body = path.find("nothing") != std::string::npos
                 ? "[]"
                 : R"([{"display_name":"Duomo, Milano, Italia","lat":"45.4642","lon":"9.19"},)"
                   R"({"display_name":"","lat":"1","lon":"2"},)"
                   R"({"display_name":"Nowhere","lat":"95","lon":"2"},)"
                   R"({"display_name":"Colosseo, Roma, Italia","lat":"41.8902","lon":"12.4922"}])";
  } else {
    a.status = 404;
  }
  return a;
}

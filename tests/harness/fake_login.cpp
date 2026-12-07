// The fake TDLib's login beyond what fake_client.cpp answers (its phone numbers 391..., code 12345, 99999, password pw): the other
// code types, e-mail, registration, premium, resends, the QR confirmation, a start-up that TDLib refuses, the country, and the
// authorization and connection states pushed on command. The phone numbers the engine sends are digits only:
//   5550<n>   the code goes by type n: 1 Telegram app (next SMS), 2 missed call (prefix 3912), 3 call, 4 flash call, 5 Fragment,
//             6 Firebase Android, 7 Firebase iOS, 8 SMS word, 9 SMS phrase, 0 a type TDLib has no name for
//   5551      a number that goes straight to the e-mail state; 5552 straight to the premium state
// The codes (link.code): 11111 registration, 22222 login e-mail, 33333 premium purchase, 44444 a 429 (retry after 7), 55555 the code
// again, by SMS with no next way. link.email: "bad@x" is refused, any other address asks for its code (the pattern "b***@x.com",
// 6 digits); link.emailCode: 123456 ready, 111111 registration, 222222 a code to the phone, any other is refused. link.register:
// the first name "Fail" is refused. link.resend: the first is answered, the second is a 429 (retry after 3). link.password "pw" is
// fake_client's. Env of the engine: FAKE_COUNTRY=<name> (getCountryCode answers it; "err" an error), FAKE_PARAMS_401=1 (TDLib's
// database is not under the engine's key: the first setTdlibParameters is refused with 401, the second is taken), FAKE_PARAMS_FAIL=1
// (setTdlibParameters refused with 500), FAKE_KEY_FAIL=1 (setDatabaseEncryptionKey refused). The stdin commands are
//   auth <state>   pushes the authorization state: phone code password email emailcode register premium qr ready closing logout
//   conn <state>   pushes the connection state: waiting connecting proxy updating ready
// Every command ends with the line "FAKE login ack <cmd>" on stderr, which the drive waits for before it goes on.
#include "fake.h"

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>

namespace {

namespace T = td::td_api;
using fake::Ctx;
template <class X> using P = T::object_ptr<X>;
template <class X, class... A> P<X> mk(A &&...a) { return T::make_object<X>(std::forward<A>(a)...); }

std::mutex mu;
int resends = 0, params = 0;

P<T::AuthenticationCodeType> code_type(int n, std::string &prefix) {
  switch (n) {
    case 1: return mk<T::authenticationCodeTypeTelegramMessage>(5);
    case 2: { auto t = mk<T::authenticationCodeTypeMissedCall>(); t->phone_number_prefix_ = "3912"; t->length_ = 6; prefix = t->phone_number_prefix_; return t; }
    case 3: return mk<T::authenticationCodeTypeCall>(4);
    case 4: { auto t = mk<T::authenticationCodeTypeFlashCall>(); t->pattern_ = "+3912*"; return t; }
    case 5: { auto t = mk<T::authenticationCodeTypeFragment>(); t->url_ = "https://fragment.example/"; t->length_ = 5; return t; }
    case 6: { auto t = mk<T::authenticationCodeTypeFirebaseAndroid>(); t->length_ = 6; return t; }
    case 7: { auto t = mk<T::authenticationCodeTypeFirebaseIos>(); t->length_ = 7; return t; }
    case 8: { auto t = mk<T::authenticationCodeTypeSmsWord>(); t->first_letter_ = "a"; return t; }
    case 9: { auto t = mk<T::authenticationCodeTypeSmsPhrase>(); t->first_word_ = "apple"; return t; }
    default: return nullptr;
  }
}

P<T::AuthorizationState> wait_code(const std::string &phone, int n, bool with_next, int timeout) {
  std::string prefix;
  auto next = with_next ? (n == 2 ? mk<T::authenticationCodeTypeCall>(4) : P<T::AuthenticationCodeType>(mk<T::authenticationCodeTypeSms>(5))) : nullptr;
  return mk<T::authorizationStateWaitCode>(mk<T::authenticationCodeInfo>(phone, code_type(n, prefix), std::move(next), timeout));
}

P<T::AuthorizationState> state_named(const std::string &name) {
  if (name == "phone") return mk<T::authorizationStateWaitPhoneNumber>();
  if (name == "code") return wait_code("391", 0, false, 0);
  if (name == "password") return mk<T::authorizationStateWaitPassword>("pet", false, false, "");
  if (name == "email") return mk<T::authorizationStateWaitEmailAddress>(false, false);
  if (name == "emailcode") {
    auto info = mk<T::emailAddressAuthenticationCodeInfo>();
    info->email_address_pattern_ = "b***@x.com";
    info->length_ = 6;
    return mk<T::authorizationStateWaitEmailCode>(false, false, std::move(info), nullptr);
  }
  if (name == "register") return mk<T::authorizationStateWaitRegistration>(mk<T::termsOfService>(fake::text("Be nice."), 18, false));
  if (name == "premium") return mk<T::authorizationStateWaitPremiumPurchase>("prem", 7, "help@x.com", "help");
  if (name == "qr") return mk<T::authorizationStateWaitOtherDeviceConfirmation>("tg://login?token=xyz");
  if (name == "ready") return mk<T::authorizationStateReady>();
  if (name == "closing") return mk<T::authorizationStateClosing>();
  if (name == "logout") return mk<T::authorizationStateLoggingOut>();
  return nullptr;
}

bool request(T::Function &f, Ctx &ctx) {
  switch (f.get_id()) {
    case T::setTdlibParameters::ID: {
      std::lock_guard<std::mutex> l(mu);
      const bool refuse = getenv("FAKE_PARAMS_FAIL") || (getenv("FAKE_PARAMS_401") && params == 0);
      if (!refuse && !getenv("FAKE_PARAMS_401")) return false;
      ++params;
      if (refuse) {
        return ctx.error(getenv("FAKE_PARAMS_FAIL") ? 500 : 401, getenv("FAKE_PARAMS_FAIL") ? "Internal" : "Wrong database key"), true;
      }
      ctx.ok();  // the second try, with TDLib's default key
      ctx.update(mk<T::updateConnectionState>(mk<T::connectionStateReady>()));
      ctx.update(mk<T::updateAuthorizationState>(getenv("FAKE_READY") ? P<T::AuthorizationState>(mk<T::authorizationStateReady>())
                                                                     : P<T::AuthorizationState>(mk<T::authorizationStateWaitPhoneNumber>())));
      return true;
    }
    case T::setDatabaseEncryptionKey::ID:
      if (getenv("FAKE_KEY_FAIL")) return ctx.error(500, "Key refused"), true;
      ctx.ok();
      return true;
    case T::getCountryCode::ID:
      if (!getenv("FAKE_COUNTRY")) return false;
      if (std::string(getenv("FAKE_COUNTRY")) == "err") return ctx.error(500, "No country"), true;
      ctx.reply(mk<T::text>(getenv("FAKE_COUNTRY")));
      return true;
    case T::setAuthenticationPhoneNumber::ID: {
      const std::string &phone = static_cast<T::setAuthenticationPhoneNumber &>(f).phone_number_;
      if (phone.rfind("5550", 0) == 0 && phone.size() == 5) {
        { std::lock_guard<std::mutex> l(mu); resends = 0; }
        ctx.ok();
        const int n = phone[4] - '0';
        ctx.update(mk<T::updateAuthorizationState>(wait_code(phone, n, n == 1 || n == 2, 60)));
        return true;
      }
      if (phone == "5551" || phone == "5552") {
        ctx.ok();
        ctx.update(mk<T::updateAuthorizationState>(state_named(phone == "5551" ? "email" : "premium")));
        return true;
      }
      return false;
    }
    case T::checkAuthenticationCode::ID: {
      const std::string &code = static_cast<T::checkAuthenticationCode &>(f).code_;
      if (code == "44444") return ctx.error(429, "Too Many Requests: retry after 7"), true;
      const char *to = code == "11111" ? "register" : code == "22222" ? "email" : code == "33333" ? "premium" : nullptr;
      if (code == "55555") {
        ctx.ok();
        ctx.update(mk<T::updateAuthorizationState>(wait_code("391", 0, false, 0)));
        return true;
      }
      if (!to) return false;
      ctx.ok();
      ctx.update(mk<T::updateAuthorizationState>(state_named(to)));
      return true;
    }
    case T::setAuthenticationEmailAddress::ID: {
      if (static_cast<T::setAuthenticationEmailAddress &>(f).email_address_ == "bad@x") return ctx.error(400, "EMAIL_ADDRESS_INVALID"), true;
      ctx.ok();
      ctx.update(mk<T::updateAuthorizationState>(state_named("emailcode")));
      return true;
    }
    case T::checkAuthenticationEmailCode::ID: {
      auto &p = static_cast<T::checkAuthenticationEmailCode &>(f);
      std::string code;
      if (p.code_ && p.code_->get_id() == T::emailAddressAuthenticationCode::ID) code = static_cast<T::emailAddressAuthenticationCode &>(*p.code_).code_;
      const char *to = code == "123456" ? "ready" : code == "111111" ? "register" : code == "222222" ? "code" : nullptr;
      if (!to) return ctx.error(400, "CODE_INVALID"), true;
      ctx.ok();
      ctx.update(mk<T::updateAuthorizationState>(state_named(to)));
      return true;
    }
    case T::registerUser::ID: {
      if (static_cast<T::registerUser &>(f).first_name_ == "Fail") return ctx.error(400, "FIRSTNAME_INVALID"), true;
      ctx.ok();
      ctx.update(mk<T::updateAuthorizationState>(state_named("ready")));
      return true;
    }
    case T::resendAuthenticationCode::ID: {
      std::lock_guard<std::mutex> l(mu);
      if (++resends > 1) return ctx.error(429, "Too Many Requests: retry after 3"), true;
      ctx.ok();
      ctx.update(mk<T::updateAuthorizationState>(wait_code("391", 0, false, 30)));
      return true;
    }
    default:
      return false;
  }
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  std::string what;
  if (cmd == "auth") {
    in >> what;
    auto s = state_named(what);
    if (s) ctx.update(mk<T::updateAuthorizationState>(std::move(s)));
    else if (what == "closed") ctx.update(mk<T::updateAuthorizationState>(mk<T::authorizationStateClosed>()));
  } else if (cmd == "conn") {
    in >> what;
    P<T::ConnectionState> s;
    if (what == "waiting") s = mk<T::connectionStateWaitingForNetwork>();
    else if (what == "connecting") s = mk<T::connectionStateConnecting>();
    else if (what == "proxy") s = mk<T::connectionStateConnectingToProxy>();
    else if (what == "updating") s = mk<T::connectionStateUpdating>();
    else s = mk<T::connectionStateReady>();
    ctx.update(mk<T::updateConnectionState>(std::move(s)));
  } else {
    return false;
  }
  fprintf(stderr, "FAKE login ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command};

}  // namespace

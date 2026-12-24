// The "nohub" variant: the log backend of the Hub says there is no Hub (hub_open() false), in place of hub_log.cpp.
#include "engine.h"
#include "hub.h"
bool hublog_open() { return false; }
void hublog_account(bool) {}
void hublog_item(const HubItem &, bool) {}
void hublog_remove(std::int64_t, bool, std::int64_t) {}

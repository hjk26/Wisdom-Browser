#pragma once
#include <string>
#include <vector>
namespace W {
// Safari-style content blocker JSON (WebKitUserContentFilter). allowHosts get ignore-previous-rules.
std::string shieldRulesJson(const std::vector<std::string>& allowHosts, bool banners, const std::string& userListPath);
// Removes click-tracking query parameters. Returns the same string if nothing was removed.
std::string stripTrackingParams(const std::string& url);
// Number of built-in blocked domains (for the settings page)
size_t shieldDomainCount();
}

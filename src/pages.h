#pragma once
#include <string>
#include "wisdom.h"
namespace W {
extern std::string apiToken;
// HTML for wisdom://<name>?query. Returns "" for an unknown page.
std::string renderInternal(const std::string& name, const std::string& query);
std::string errorPage(const std::string& url, const std::string& message, bool tlsProblem);
}

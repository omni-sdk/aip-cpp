#pragma once

#include <string>
#include <any>
#include <map>
#include <mutex>

namespace aip {
namespace configure {

bool load(const std::string& configDir = "./config");
bool isLoaded();

std::string getString(const std::string& key);
int getInt(const std::string& key);
bool getBool(const std::string& key);
void set(const std::string& key, const std::any& value);

std::map<std::string, std::any> exportAll();

} // namespace configure
} // namespace aip
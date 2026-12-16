#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace kestrel {
namespace ublock {
namespace uri {

// Returns the registered domain (e.g. "example.com" from "sub.example.com").
std::string domainFromHostname(std::string_view hostname);

// Returns the entity (eTLD+1) from hostname + domain context.
std::string entityFromHostname(std::string_view hostname,
                               std::string_view domain);

// Splits a hostname into its domain parts (e.g. "a.b.c.com" -> {"com","c","b","a"}).
void decomposeHostname(std::string_view hostname,
                       std::vector<std::string>& parts);

// Checks whether host1 is a subdomain or equal to host2.
bool isDomainOf(std::string_view host, std::string_view parent);

}  // namespace uri
}  // namespace ublock
}  // namespace kestrel

#include "text_format.h"

std::string whp::joinNonEmpty(const std::vector<std::string>& parts, const char* separator) {
    std::string result;
    for (const auto& part : parts) {
        if (part.empty()) continue;
        if (!result.empty()) result += separator;
        result += part;
    }
    return result;
}

std::string whp::addressSummary(const gedcomx::Address& a) {
    return joinNonEmpty({ a.street, a.city, joinNonEmpty({ a.stateOrProvince, a.postalCode }, " "), a.country }, ", ");
}
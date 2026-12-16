#include "ditto/core/script.h"

#include <algorithm>
#include <cctype>
#include <sstream>

#include <chaiscript/chaiscript.hpp>

#include "ditto/core/error.h"

namespace ditto::core {
namespace {

std::string trimString(const std::string& value) {
    size_t begin = 0;
    while (begin < value.size() && std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    size_t end = value.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(begin, end - begin);
}

std::string toUpperString(std::string value) {
    for (char& c : value) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return value;
}

std::string toLowerString(std::string value) {
    for (char& c : value) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return value;
}

std::string replaceAllString(std::string value, const std::string& from, const std::string& to) {
    if (from.empty()) {
        return value;
    }
    size_t pos = 0;
    while ((pos = value.find(from, pos)) != std::string::npos) {
        value.replace(pos, from.size(), to);
        pos += to.size();
    }
    return value;
}

std::string quoteChaiString(const std::string& value) {
    std::string out = "\"";
    for (char c : value) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c); break;
        }
    }
    out.push_back('"');
    return out;
}

} // namespace

struct ScriptEngine::Impl {};

ScriptEngine::ScriptEngine() : impl_(std::make_unique<Impl>()) {}

ScriptEngine::~ScriptEngine() = default;

std::string ScriptEngine::transform(const std::string& script, const std::string& text) const {
    // A fresh ChaiScript engine per evaluation avoids global variable clashes
    // between successive on-copy runs.
    chaiscript::ChaiScript chai;
    chai.add(chaiscript::fun(&trimString), "dittoTrim");
    chai.add(chaiscript::fun(&toUpperString), "dittoToUpper");
    chai.add(chaiscript::fun(&toLowerString), "dittoToLower");
    chai.add(chaiscript::fun(&replaceAllString), "dittoReplaceAll");

    std::string code = "var text = " + quoteChaiString(text) + ";\n" + script + "\ntext";
    try {
        return chai.eval<std::string>(code);
    } catch (const std::exception& e) {
        throw DittoError(std::string("Script error: ") + e.what());
    } catch (...) {
        throw DittoError("Script error: ChaiScript evaluation failed");
    }
}

std::string builtinTrimScript() {
    return "text = dittoTrim(text);";
}

std::string builtinUppercaseScript() {
    return "text = dittoToUpper(text);";
}

std::string builtinLowercaseScript() {
    return "text = dittoToLower(text);";
}

} // namespace ditto::core

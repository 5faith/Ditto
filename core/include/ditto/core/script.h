#pragma once

#include <memory>
#include <string>

namespace ditto::core {

// ChaiScript based "on copy" hook. The script sees a mutable string variable
// named `text` and helper functions dittoTrim(), dittoToUpper(),
// dittoToLower(), dittoReplaceAll(). After evaluation, the resulting `text`
// value is returned as the transformed clip text.
class ScriptEngine {
public:
    ScriptEngine();
    ~ScriptEngine();

    ScriptEngine(const ScriptEngine&) = delete;
    ScriptEngine& operator=(const ScriptEngine&) = delete;

    // Throws DittoError when the script fails to compile or throws at runtime.
    std::string transform(const std::string& script, const std::string& text) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Built-in script presets that work without user-authored scripts.
std::string builtinTrimScript();
std::string builtinUppercaseScript();
std::string builtinLowercaseScript();

} // namespace ditto::core

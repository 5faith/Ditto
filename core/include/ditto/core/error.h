#pragma once

#include <stdexcept>
#include <string>

namespace ditto::core {

class DittoError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

} // namespace ditto::core

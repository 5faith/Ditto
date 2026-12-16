#pragma once

#include <memory>

#include "ditto/platform/network.h"
#include "ditto/platform/platform.h"

namespace ditto::platform {

std::unique_ptr<INetwork> createTcpNetwork();
std::unique_ptr<ISecretStore> createFileSecretStore(const std::string& directory);

// Backend factory helpers implemented per platform.
std::unique_ptr<PlatformBackend> createWindowsBackend();
std::unique_ptr<PlatformBackend> createMacBackend();
std::unique_ptr<PlatformBackend> createX11Backend();

} // namespace ditto::platform

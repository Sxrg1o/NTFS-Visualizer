// Systems without a supported way to ask for access (macOS...): the user gets
// the "permission denied" message with the alternatives.
#include "platform/device_access.h"

namespace platform {

GrantResult request_device_access(const std::string& /*path*/, void* /*parent_window*/) {
    GrantResult result;
    result.status = GrantStatus::Unavailable;
    return result;
}

} // namespace platform

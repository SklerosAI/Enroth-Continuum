#pragma once

#include "Utility/Exception.h"

namespace mm8 {

/** Required content is unavailable/incompatible. An older backup must not silently replace the selected session. */
class SessionCompatibilityError : public Exception {
 public:
    using Exception::Exception;
};

} // namespace mm8

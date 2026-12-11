#include "oko/build_info.hpp"

namespace oko {
std::string_view core_version() noexcept {
    return OKO_CORE_VERSION;
}
}

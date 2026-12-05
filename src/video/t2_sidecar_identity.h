/**
 * @file src/video/t2_sidecar_identity.h
 * @brief Match Linux Sidecar identity without confusing sysfs and V4L2 card names.
 */
#pragma once
#include <string_view>

namespace video {
  // Prefer the bound driver. Fall back to exact names on older kernels.
  constexpr bool is_t2_sidecar_identity(std::string_view sysfs_name, std::string_view driver_name) {
    if (!driver_name.empty()) {
      return driver_name == "t2-sidecar";
    }
    return sysfs_name == "t2-sidecar" || sysfs_name == "Apple T2 Sidecar Encoder";
  }
}  // namespace video

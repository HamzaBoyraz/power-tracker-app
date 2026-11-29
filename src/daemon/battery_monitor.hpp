#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "types.hpp"

namespace powertracker {

// monitors laptop battery status and discharge power using Linux ACPI
// works automatically when plugged in or unplugged; returns empty on desktop PCs
class BatteryMonitor {
 public:
  BatteryMonitor();

  bool has_battery() const noexcept { return battery_dir_.has_value(); }
  std::string battery_name() const;

  // reads current battery state; discharge_watts is only filled while on battery
  std::optional<BatteryStatus> read() const;

 private:
  std::optional<std::filesystem::path> battery_dir_;
};

}  // namespace powertracker
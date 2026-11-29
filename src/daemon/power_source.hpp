#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "types.hpp"

namespace powertracker {

// abstract base class for all power sources
class IPowerSource {
 public:
  // virtual destructor
  virtual ~IPowerSource() = default;

  // '= 0' marks a pure virtual function (must be implemented by subclasses)
  // 'const' tells the method will not modify the object's fields
  // 'noexcept' tells the method will not throw exceptions
  virtual PowerSourceType type() const noexcept = 0;
  virtual std::string description() const = 0;

  // std::optional<double> represents a value that may or may not exist (safer than returning -1 or null)
  virtual std::optional<double> read_power_watts(double cpu_utilization) = 0;
};

// read real CPU package energy (/sys/class/powercap)
class RaplPowerSource : public IPowerSource {
 public:
  // 'explicit' prevents accidental implicit conversions
  explicit RaplPowerSource(std::filesystem::path domain_dir);

  // std::unique_ptr is a smart pointer with single ownership; frees memory automatically when out of scope
  static std::unique_ptr<RaplPowerSource> try_create();

  // 'override' asks the compiler to verify this matches a virtual function in the base class
  // like @Override annotation in Java
  PowerSourceType type() const noexcept override { return PowerSourceType::RAPL; }
  std::string description() const override;
  std::optional<double> read_power_watts(double cpu_utilization) override;

 private:
  std::optional<uint64_t> read_energy_uj() const;

  std::filesystem::path energy_path_;
  uint64_t max_energy_range_uj_ = 0;
  uint64_t last_energy_uj_ = 0;
  std::chrono::steady_clock::time_point last_time_;
  bool initialized_ = false;
};

// estimates power using CPU utilization, frequency scaling, and a base TDP when hardware sensors are unavailable
class HeuristicPowerSource : public IPowerSource {
 public:
  // C++ supports default parameter values directly in the declaration
  explicit HeuristicPowerSource(double base_tdp_watts = 35.0, double idle_watts = 4.0);

  static std::unique_ptr<HeuristicPowerSource> try_create();

  PowerSourceType type() const noexcept override {
    return PowerSourceType::Heuristic;
  }
  std::string description() const override;
  std::optional<double> read_power_watts(double cpu_utilization) override;

 private:
  double read_frequency_scale() const;

  double base_tdp_watts_;
  double idle_watts_;
};

// factory design pattern
std::unique_ptr<IPowerSource> create_best_power_source();

}  // namespace powertracker
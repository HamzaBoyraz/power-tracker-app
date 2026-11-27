#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "types.hpp"

namespace powertracker {

class IPowerSource {
 public:
  virtual ~IPowerSource() = default;
  virtual PowerSourceType type() const noexcept = 0;
  virtual std::string description() const = 0;
  virtual std::optional<double> read_power_watts(double cpu_utilization) = 0;
};

class RaplPowerSource : public IPowerSource {
 public:
  explicit RaplPowerSource(std::filesystem::path domain_dir);

  static std::unique_ptr<RaplPowerSource> try_create();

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

class AcpiPowerSource : public IPowerSource {
 public:
  explicit AcpiPowerSource(std::filesystem::path battery_dir);

  static std::unique_ptr<AcpiPowerSource> try_create();

  PowerSourceType type() const noexcept override { return PowerSourceType::ACPI; }
  std::string description() const override;
  std::optional<double> read_power_watts(double cpu_utilization) override;

 private:
  std::filesystem::path battery_dir_;
};

class HeuristicPowerSource : public IPowerSource {
 public:
  explicit HeuristicPowerSource(double base_tdp_watts = 35.0,
                                double idle_watts = 4.0);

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

std::unique_ptr<IPowerSource> create_best_power_source();

}  // namespace powertracker

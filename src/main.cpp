// Writes the trajectories, efficient frontiers and simulation check as CSV files.
// Usage: almgren-chriss [OUT_DIR]

#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

#include "execution.hpp"

namespace {

// Parameters of the example in Almgren & Chriss (2000).
constexpr double kShares = 1e6;
const exec::Market kLinear{0.95, 2.5e-6, 1.0, 2.5e-7};
// Square root impact, set to cost the same as the linear model when selling evenly.
const exec::Market kRoot{0.95, 2.5e-6 * std::sqrt(kShares / 5), 0.5, 2.5e-7};

std::ofstream open(const std::filesystem::path& path) {
  std::ofstream file(path);
  if (!file) throw std::runtime_error("cannot write " + path.string());
  file.precision(10);
  return file;
}

}  // namespace

int main(int argc, char** argv) try {
  const std::filesystem::path out = argc > 1 ? argv[1] : "out";
  std::filesystem::create_directories(out);
  const exec::Order order{kShares, 5, 50};

  auto trajectories = open(out / "trajectories.csv");
  trajectories << "impact,risk_aversion,day,holdings\n";
  auto simulated = open(out / "simulation.csv");
  simulated << "impact,risk_aversion,formula_mean,simulated_mean,mean_error,formula_sd,simulated_sd\n";
  std::printf("%-8s %-9s %12s %12s %10s %12s %12s\n", "impact", "risk", "expected $", "simulated $",
              "+/-", "sd $", "simulated $");
  for (const auto& [name, market] : {std::pair{"linear", kLinear}, std::pair{"root", kRoot}})
    for (const double risk : {1e-8, 2.5e-7, 1e-6, 4e-6}) {
      const exec::Schedule x = exec::optimise(market, order, risk);
      for (int k = 0; k <= order.steps; ++k)
        trajectories << name << ',' << risk << ',' << k * order.tau() << ',' << x[k] << '\n';
      const exec::Cost c = exec::evaluate(x, market, order);
      const exec::Sample s = exec::simulate(x, market, order, 200000, 42);
      simulated << name << ',' << risk << ',' << c.expected << ',' << s.mean << ',' << s.mean_error
                << ',' << std::sqrt(c.variance) << ',' << std::sqrt(s.variance) << '\n';
      std::printf("%-8s %-9.2g %12.0f %12.0f %10.0f %12.0f %12.0f\n", name, risk, c.expected, s.mean,
                  s.mean_error, std::sqrt(c.variance), std::sqrt(s.variance));
    }

  auto frontier = open(out / "frontier.csv");
  frontier << "impact,plan,risk_aversion,expected,sd\n";
  for (int i = 0; i <= 60; ++i) {
    const double risk = std::pow(10.0, -8 + i * 0.05);
    const auto row = [&](const char* impact, const char* plan, const exec::Market& market,
                         const exec::Schedule& x) {
      const exec::Cost c = exec::evaluate(x, market, order);
      frontier << impact << ',' << plan << ',' << risk << ',' << c.expected << ','
               << std::sqrt(c.variance) << '\n';
    };
    const exec::Schedule linear = exec::closed_form(kLinear, order, risk);
    row("linear", "optimal", kLinear, linear);
    row("root", "optimal", kRoot, exec::optimise(kRoot, order, risk));
    // What it costs to plan with the linear model when impact follows a square root.
    row("root", "linear plan", kRoot, linear);
  }
  std::cout << "wrote " << out.string() << '\n';
} catch (const std::exception& e) {
  std::cerr << "error: " << e.what() << '\n';
  return 1;
}

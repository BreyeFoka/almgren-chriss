// Optimal liquidation: how to sell a large position at the lowest risk-adjusted cost.
#pragma once

#include <cstdint>
#include <vector>

namespace exec {

// Temporary impact: selling at rate v (shares a day) lowers the price you get by
// eta * v^power. power = 1 is Almgren-Chriss, power = 0.5 is the square root law.
struct Market {
  double sigma;  // daily price volatility, in dollars per share
  double eta;    // temporary impact coefficient
  double power;  // temporary impact exponent, in (0, 1]
  double gamma;  // permanent impact, dollars per share for each share sold
};

struct Order {
  double shares;  // X, the position to sell
  double days;    // T, the time allowed
  int steps;      // N, the number of equal trading periods
  double tau() const { return days / steps; }
};

struct Cost {
  double expected;  // expected shortfall against the starting price, in dollars
  double variance;  // variance of that shortfall
};

// A schedule is the holdings x_0 = X, x_1, ..., x_N = 0.
using Schedule = std::vector<double>;

// Cost of any schedule that never buys.
Cost evaluate(const Schedule& holdings, const Market& market, const Order& order);

// The exact discrete-time Almgren-Chriss solution. Needs power = 1.
Schedule closed_form(const Market& market, const Order& order, double risk_aversion);

// Minimise expected + risk_aversion * variance for any power, by Newton's method
// with a tridiagonal Hessian.
Schedule optimise(const Market& market, const Order& order, double risk_aversion);

struct Sample {
  double mean, variance;
  double mean_error;  // standard error of the mean
};

// Sell along the schedule on simulated random-walk prices and measure the shortfall.
Sample simulate(const Schedule& holdings, const Market& market, const Order& order, int paths,
                std::uint64_t seed);

}  // namespace exec

#include "execution.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>
#include <thread>

namespace exec {
namespace {

void check(const Market& m, const Order& o) {
  if (!(m.sigma >= 0 && m.eta > 0 && m.gamma >= 0 && m.power > 0 && m.power <= 1))
    throw std::invalid_argument("market parameters out of range");
  if (!(o.shares > 0 && o.days > 0 && o.steps >= 1))
    throw std::invalid_argument("order parameters out of range");
}

// Solve a symmetric positive definite tridiagonal system in place (Thomas algorithm).
std::vector<double> solve_tridiagonal(std::vector<double> diag, const std::vector<double>& off,
                                      std::vector<double> rhs) {
  const std::size_t n = diag.size();
  for (std::size_t i = 1; i < n; ++i) {
    const double w = off[i - 1] / diag[i - 1];
    diag[i] -= w * off[i - 1];
    rhs[i] -= w * rhs[i - 1];
  }
  for (std::size_t i = n; i-- > 0;) {
    if (i + 1 < n) rhs[i] -= off[i] * rhs[i + 1];
    rhs[i] /= diag[i];
  }
  return rhs;
}

}  // namespace

Cost evaluate(const Schedule& x, const Market& m, const Order& o) {
  check(m, o);
  if (x.size() != static_cast<std::size_t>(o.steps) + 1)
    throw std::invalid_argument("schedule has the wrong length");
  const double tau = o.tau();
  Cost cost{0, 0};
  for (int k = 1; k <= o.steps; ++k) {
    const double sold = x[k - 1] - x[k];
    if (sold < -1e-9 * o.shares) throw std::invalid_argument("schedule buys shares");
    const double n = std::max(sold, 0.0);
    cost.expected += m.gamma * n * x[k] + m.eta * n * std::pow(n / tau, m.power);
    cost.variance += m.sigma * m.sigma * tau * x[k] * x[k];
  }
  return cost;
}

Schedule closed_form(const Market& m, const Order& o, double risk_aversion) {
  check(m, o);
  if (m.power != 1) throw std::invalid_argument("closed form needs linear impact");
  if (risk_aversion < 0) throw std::invalid_argument("risk aversion must not be negative");
  const double tau = o.tau();
  // Discrete time shifts eta by the part of permanent impact a trade causes itself.
  const double eta = m.eta - 0.5 * m.gamma * tau;
  if (eta <= 0) throw std::invalid_argument("permanent impact too large for this time step");

  // cosh(kappa tau) = 1 + tau^2 kappa~^2 / 2, written with asinh so that a tiny
  // risk aversion does not lose its digits.
  const double kappa_tilde2 = risk_aversion * m.sigma * m.sigma / eta;
  const double kappa = 2 / tau * std::asinh(0.5 * tau * std::sqrt(kappa_tilde2));

  Schedule x(o.steps + 1);
  for (int k = 0; k <= o.steps; ++k) {
    const double left = o.days - k * tau;
    if (kappa * o.days < 1e-8) {
      x[k] = o.shares * left / o.days;
    } else {
      // sinh(kappa left) / sinh(kappa T), rearranged so that it cannot overflow.
      x[k] = o.shares * std::exp(-kappa * (o.days - left)) * -std::expm1(-2 * kappa * left) /
             -std::expm1(-2 * kappa * o.days);
    }
  }
  x.back() = 0;
  return x;
}

Schedule optimise(const Market& m, const Order& o, double risk_aversion) {
  check(m, o);
  if (risk_aversion < 0) throw std::invalid_argument("risk aversion must not be negative");
  const int free = o.steps - 1;  // x_0 and x_N are fixed
  Schedule x(o.steps + 1);
  for (int k = 0; k <= o.steps; ++k) x[k] = static_cast<double>(o.steps - k) / o.steps;
  if (free == 0) {
    x[0] = o.shares;
    return x;
  }

  // Work in fractions of the order, and divide the objective by the cost of an even
  // schedule, so every number is near one. Permanent impact is
  //   gamma * sum n_k x_k = gamma / 2 * (X^2 - sum n_k^2),
  // and only its second part depends on the schedule.
  const double tau = o.tau(), p1 = m.power + 1;
  const double impact = m.eta * std::pow(o.shares, p1) * std::pow(tau, -m.power);
  const double unit = impact * o.steps * std::pow(1.0 / o.steps, p1);
  const double a = impact / unit;
  const double b = 0.5 * m.gamma * o.shares * o.shares / unit;
  const double c = risk_aversion * m.sigma * m.sigma * tau * o.shares * o.shares / unit;

  // Trade cost f(n) = a n^p1 - b n^2. It has to be convex up to a full sale at once.
  if (a * p1 * m.power <= 2 * b)
    throw std::invalid_argument("permanent impact too large for this time step");

  // n^p1 has an infinite second derivative at zero when power < 1, and the best plan
  // may stop early. A log barrier keeps every trade positive; its weight goes to zero.
  const auto objective = [&](const Schedule& s, double mu) {
    double total = 0;
    for (int k = 1; k <= o.steps; ++k) {
      const double n = s[k - 1] - s[k];
      if (!(n > 0)) return std::numeric_limits<double>::infinity();
      total += a * std::pow(n, p1) - b * n * n - mu * std::log(n) + c * s[k] * s[k];
    }
    return total;
  };

  std::vector<double> d1(o.steps + 1), d2(o.steps + 1);
  std::vector<double> diag(free), off(free), rhs(free);
  for (double mu = 1e-1; mu > 1e-13; mu *= 0.2) {
    for (int iteration = 0; iteration < 100; ++iteration) {
      for (int k = 1; k <= o.steps; ++k) {
        const double n = x[k - 1] - x[k];
        d1[k] = a * p1 * std::pow(n, m.power) - 2 * b * n - mu / n;
        d2[k] = a * p1 * m.power * std::pow(n, m.power - 1) - 2 * b + mu / (n * n);
      }
      for (int k = 1; k <= free; ++k) {
        rhs[k - 1] = d1[k] - d1[k + 1] - 2 * c * x[k];
        diag[k - 1] = d2[k] + d2[k + 1] + 2 * c;
        off[k - 1] = -d2[k + 1];
      }
      const std::vector<double> step = solve_tridiagonal(diag, off, rhs);
      double decrement = 0;
      for (int i = 0; i < free; ++i) decrement += rhs[i] * step[i];
      if (decrement < 1e-18) break;

      const double before = objective(x, mu);
      double size = 1;
      Schedule next = x;
      bool moved = false;
      for (; size > 1e-12; size *= 0.5) {
        for (int i = 0; i < free; ++i) next[i + 1] = x[i + 1] + size * step[i];
        if (objective(next, mu) <= before - 1e-4 * size * decrement) {
          moved = true;
          break;
        }
      }
      if (!moved) break;  // at the limit of double precision
      x = next;
    }
  }
  for (double& v : x) v *= o.shares;
  return x;
}

Sample simulate(const Schedule& x, const Market& m, const Order& o, int paths,
                std::uint64_t seed) {
  check(m, o);
  if (paths < 2) throw std::invalid_argument("need at least two paths");
  const double tau = o.tau();

  // A fixed number of batches, each with its own seed: the answer is the same on any
  // machine, whatever the number of threads.
  constexpr int kBatches = 64;
  struct Sum {
    double total = 0, squares = 0;
  };
  std::vector<Sum> sums(kBatches);
  const double centre = evaluate(x, m, o).expected;  // keeps the squares small
  const auto run_batch = [&](int batch) {
    std::seed_seq seq{static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32),
                      static_cast<std::uint32_t>(batch)};
    std::mt19937_64 rng(seq);
    std::normal_distribution<double> normal;
    const int count = paths / kBatches + (batch < paths % kBatches ? 1 : 0);
    Sum sum;
    for (int i = 0; i < count; ++i) {
      double drift = 0;  // price minus starting price, before temporary impact
      double shortfall = 0;
      for (int k = 1; k <= o.steps; ++k) {
        const double n = x[k - 1] - x[k];
        shortfall -= n * (drift - m.eta * std::pow(std::max(n, 0.0) / tau, m.power));
        drift += m.sigma * std::sqrt(tau) * normal(rng) - m.gamma * n;
      }
      const double c = shortfall - centre;
      sum.total += c;
      sum.squares += c * c;
    }
    sums[batch] = sum;
  };
  const int workers = static_cast<int>(std::clamp(std::thread::hardware_concurrency(), 1u, 4u));
  std::vector<std::jthread> pool;
  for (int w = 0; w < workers; ++w)
    pool.emplace_back([&, w] {
      for (int batch = w; batch < kBatches; batch += workers) run_batch(batch);
    });
  pool.clear();  // joins

  Sum all;
  for (const Sum& s : sums) {
    all.total += s.total;
    all.squares += s.squares;
  }
  const double mean = all.total / paths;
  const double variance = (all.squares - paths * mean * mean) / (paths - 1);
  return {centre + mean, variance, std::sqrt(variance / paths)};
}

}  // namespace exec

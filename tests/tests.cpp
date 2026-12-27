#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>

#include "execution.hpp"

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
  std::cout << (ok ? "ok    " : "FAIL  ") << what << '\n';
  if (!ok) ++failures;
}

bool near(double a, double b, double relative) {
  return std::abs(a - b) <= relative * std::max(std::abs(a), std::abs(b));
}

double largest_gap(const exec::Schedule& a, const exec::Schedule& b) {
  double gap = 0;
  for (std::size_t i = 0; i < a.size(); ++i) gap = std::max(gap, std::abs(a[i] - b[i]));
  return gap;
}

bool throws(const std::function<void()>& f) {
  try {
    f();
  } catch (const std::invalid_argument&) {
    return true;
  }
  return false;
}

double objective(const exec::Schedule& x, const exec::Market& m, const exec::Order& o, double l) {
  const exec::Cost c = exec::evaluate(x, m, o);
  return c.expected + l * c.variance;
}

}  // namespace

int main() {
  // The example of the Almgren-Chriss (2000) paper: a $50 stock, 1M shares, 5 days.
  const exec::Market paper{0.95, 2.5e-6, 1.0, 2.5e-7};
  const exec::Order order{1e6, 5, 5};

  const exec::Schedule even = exec::closed_form(paper, order, 0);
  check(near(even[1], 8e5, 1e-12) && near(even[4], 2e5, 1e-12), "no risk aversion sells evenly");

  // By hand: gamma sum n x = 2.5e-7 * 2e5 * 2e6 = 1e5, eta sum n^2 / tau = 5e5,
  // variance = 0.95^2 * (0.64 + 0.36 + 0.16 + 0.04) * 1e12.
  const exec::Cost cost = exec::evaluate(even, paper, order);
  check(near(cost.expected, 6e5, 1e-12), "expected cost matches a hand calculation");
  check(near(cost.variance, 1.083e12, 1e-12), "variance matches a hand calculation");

  // The paper works with kappa of about 0.6 a day at this risk aversion.
  const exec::Schedule x = exec::closed_form(paper, order, 1e-6);
  const double kappa = std::acosh((x[0] + x[2]) / (2 * x[1]));
  check(std::abs(kappa - 0.6) < 0.02, "kappa is about 0.6, as in the paper");

  for (const int steps : {1, 2, 5, 50, 400})
    for (const double risk : {0.0, 1e-7, 1e-6, 1e-5}) {
      const exec::Order o{1e6, 5, steps};
      const double gap = largest_gap(exec::closed_form(paper, o, risk), exec::optimise(paper, o, risk));
      check(gap < 1.0, "optimiser within one share of the formula, steps " + std::to_string(steps) +
                           ", risk " + std::to_string(risk * 1e6) + "e-6");
    }

  const exec::Market root{0.95, 2.5e-6 * std::sqrt(2e5), 0.5, 2.5e-7};
  const exec::Order fine{1e6, 5, 50};
  for (const double risk : {0.0, 1e-6, 1e-5}) {
    const exec::Schedule best = exec::optimise(root, fine, risk);
    bool falling = best.front() == fine.shares && best.back() == 0;
    for (std::size_t i = 1; i < best.size(); ++i) falling = falling && best[i] <= best[i - 1];
    check(falling, "square root schedule only sells");
    // The problem is convex, so no feasible move may improve on the optimum.
    const double value = objective(best, root, fine, risk);
    bool optimal = true;
    for (std::size_t i = 1; i + 1 < best.size(); ++i)
      for (const double move : {-0.3, 0.3}) {
        exec::Schedule other = best;
        other[i] += move * (move < 0 ? best[i] - best[i + 1] : best[i - 1] - best[i]);
        optimal = optimal && objective(other, root, fine, risk) >= value * (1 - 1e-9);
      }
    check(optimal, "no single move improves the square root schedule");
    check(value <= objective(exec::closed_form(paper, fine, risk), root, fine, risk) * (1 + 1e-9),
          "it is at least as good as the linear schedule");
  }

  const exec::Schedule nervous = exec::closed_form(paper, {1e6, 5, 5}, 1e3);
  check(std::isfinite(nervous[1]) && nervous[1] < 1, "huge risk aversion sells at once");

  const exec::Sample s = exec::simulate(x, paper, order, 400000, 1);
  const exec::Cost c = exec::evaluate(x, paper, order);
  check(std::abs(s.mean - c.expected) < 4 * s.mean_error, "simulated mean agrees with the formula");
  check(near(s.variance, c.variance, 0.01), "simulated variance agrees with the formula");

  check(throws([&] { exec::closed_form(root, fine, 1e-6); }), "closed form refuses other powers");
  check(throws([&] { exec::evaluate({1e6, 0}, paper, order); }), "wrong length is refused");
  check(throws([&] { exec::optimise({0.95, 1e-9, 1, 1e-3}, order, 1e-6); }),
        "non-convex problem is refused");

  std::cout << (failures ? "some tests failed\n" : "all tests passed\n");
  return failures ? 1 : 0;
}

# Almgren-Chriss

You have to sell a million shares in five days. Sell fast and you push the price down. Sell slowly and the price may fall on its own while you wait. This C++ project finds the best schedule, for the standard model and for a more realistic one.

![Selling schedules](docs/trajectories.png)

## The model

The schedule minimises

    expected cost + λ × variance of cost

where λ says how much you dislike risk. If impact grows linearly with speed there is an exact formula, from Almgren and Chriss (2000). A patient trader sells evenly, a nervous one sells most of it early.

Real impact grows more like the square root of speed. There is no simple formula for that, so I solve it numerically with Newton's method. Each trade only affects its neighbours, so the Hessian is tridiagonal and each step takes time proportional to the number of trades.

## What changes with square root impact

- The best plan sells more at the start. Trading fast is punished less, so getting rid of risk early is cheaper.
- Low risk gets much cheaper. Cutting the standard deviation of cost to $600,000 costs about $1.5 million under linear impact, and $0.9 million under square root impact.
- Using the shape of the linear plan in a square root world costs surprisingly little: 0.9% more at that same risk, and less at higher risk. The real mistake is the wrong λ. For the same λ, the two models choose very different amounts of risk.

![Efficient frontier](docs/frontier.png)

Both models are set to cost the same when selling evenly. The parameters are the example from the paper: a $50 stock with a daily volatility of $0.95.

## How I know it is right

- Costs match a calculation done by hand.
- With linear impact, the optimiser lands within one share of the exact formula, from 1 to 400 trades and for all tested λ.
- With square root impact, nudging any single point of the schedule never improves it.
- 200,000 simulated price paths per schedule agree with the predicted mean and variance.
- The tests also run with the address and undefined behaviour sanitizers.

## Limits

- The impact parameters come from the paper. They are not fitted to real trades.
- Volatility and liquidity are constant, while real markets are busier at the open and the close.
- The schedule is fixed at the start and does not react to the price.

## Run it

    cmake -S . -B build && cmake --build build
    ctest --test-dir build
    ./build/almgren-chriss       # results in out/

    pip install -r requirements.txt
    python3 scripts/plot.py      # charts in docs/

Needs CMake 3.20 and a C++20 compiler. No other libraries.

## Reference

Almgren and Chriss (2000), Optimal execution of portfolio transactions

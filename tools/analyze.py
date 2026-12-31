"""Charts the output of balance_sim.

    pip install pandas matplotlib
    python tools/analyze.py results
"""
import sys
from math import sqrt
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

COLOURS = ["#2a78d6", "#d9622b"]


def wilson(wins, n, z=1.96):
    """95% interval for a win rate. Unlike the textbook formula it behaves near 0% and 100%."""
    p = wins / n
    centre = (p + z * z / (2 * n)) / (1 + z * z / n)
    half = z * sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / (1 + z * z / n)
    return centre - half, centre + half


def main():
    folder = Path(sys.argv[1] if len(sys.argv) > 1 else "results")
    duels = pd.read_csv(folder / "duels.csv")
    guns = pd.read_csv(folder / "weapons.csv")

    rows = []
    for distance, group in duels.groupby("distance"):
        for gun in guns.itertuples():
            wins = group[group.winner == gun.weapon]
            low, high = wilson(len(wins), len(group))
            rows.append({
                "distance": distance, "weapon": gun.weapon,
                "win_rate": len(wins) / len(group), "low": low, "high": high,
                "accuracy": group[f"{gun.weapon}_hits"].sum() / group[f"{gun.weapon}_shots"].sum(),
                "median_win_seconds": wins.seconds.median(),
                "ttk_perfect": gun.ttk_perfect,
            })
    table = pd.DataFrame(rows)
    print(table.round(3).to_string(index=False))
    table.to_csv(folder / "summary.csv", index=False)

    fig, (left, right) = plt.subplots(1, 2, figsize=(11, 4.2), constrained_layout=True)
    for colour, (weapon, g) in zip(COLOURS, table.groupby("weapon", sort=False)):
        left.plot(g.distance, g.win_rate * 100, "o-", color=colour, lw=2, label=weapon)
        left.fill_between(g.distance, g.low * 100, g.high * 100, color=colour, alpha=0.2, lw=0)
        right.plot(g.distance, g.median_win_seconds, "o-", color=colour, lw=2, label=f"{weapon}, simulated")
        right.axhline(g.ttk_perfect.iloc[0], color=colour, ls="--", lw=1.2, label=f"{weapon}, perfect aim")
    left.axhline(50, color="#888", lw=1)
    left.set(title="Win rate by distance (band: 95% interval)", xlabel="Distance (m)", ylabel="Duels won (%)", ylim=(0, 100))
    right.set(title="Time to win a duel", xlabel="Distance (m)", ylabel="Seconds")
    right.set_ylim(bottom=0)
    for ax in (left, right):
        ax.spines[["top", "right"]].set_visible(False)
        ax.grid(axis="y", color="#e5e5e5")
        ax.set_axisbelow(True)
        ax.legend(frameon=False)
    fig.savefig(folder / "balance.png", dpi=150)
    print(f"\nSaved {folder / 'balance.png'}")


if __name__ == "__main__":
    main()

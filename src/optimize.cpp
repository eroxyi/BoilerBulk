#include "optimize.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>

namespace {

constexpr int kMaxServings = 4;
constexpr double kEps = 1e-9;

// prioritize hitting protein, then keep dining calories low to leave flex room
constexpr double kProteinWeight = 20.0;
constexpr double kCalorieWeight = 0.005;
constexpr double kExcessCalorieWeight = 5.0;

const std::vector<PlanItem> kNoItems;

struct Chunk {
  const PlanItem *item;
  int servings;
  double protein;
  int calories;
};

// Knapsack table for one meal: dp[j][c] is the most protein you can get from
// the first j chunks using at most c calories.
struct MealTable {
  std::vector<Chunk> chunks;
  std::vector<std::vector<double>> dp;
  const std::vector<double> &frontier() const { return dp.back(); }
};

MealTable solveMeal(const std::vector<PlanItem> &items, int maxCal) {
  MealTable t;

  // Split each item's servings into chunks of 1, 2, 4, ... so this stays a
  // plain 0/1 knapsack.
  for (const PlanItem &item : items) {
    int remaining = kMaxServings;
    for (int k = 1; remaining > 0; k *= 2) {
      int take = std::min(k, remaining);
      remaining -= take;
      if (item.calories * take > maxCal)
        continue;
      t.chunks.push_back(
          {&item, take, item.protein * take, item.calories * take});
    }
  }

  t.dp.assign(t.chunks.size() + 1, std::vector<double>(maxCal + 1, 0.0));
  for (size_t j = 1; j <= t.chunks.size(); ++j) {
    const Chunk &ch = t.chunks[j - 1];
    for (int c = 0; c <= maxCal; ++c) {
      t.dp[j][c] = t.dp[j - 1][c];
      if (c >= ch.calories)
        t.dp[j][c] =
            std::max(t.dp[j][c], t.dp[j - 1][c - ch.calories] + ch.protein);
    }
  }
  return t;
}

// Walk the table backwards to find which items make up the best meal that
// fits in `budget` calories.
Servings backtrackMeal(const MealTable &t, int budget) {
  std::map<std::string, std::pair<PlanItem, int>> picked;
  int c = budget;
  for (size_t j = t.chunks.size(); j >= 1; --j) {
    if (t.dp[j][c] != t.dp[j - 1][c]) {
      const Chunk &ch = t.chunks[j - 1];
      auto &entry = picked[ch.item->id];
      entry.first = *ch.item;
      entry.second += ch.servings;
      c -= ch.calories;
    }
  }

  Servings out;
  for (auto &[id, entry] : picked)
    out.push_back(entry);
  return out;
}

// Best protein for every calorie total when splitting calories between two
// frontiers. split[c] remembers how many of those calories went to A.
std::vector<double> convolve(const std::vector<double> &A,
                             const std::vector<double> &B,
                             std::vector<int> &split, int maxCal) {
  std::vector<double> R(maxCal + 1, 0.0);
  split.assign(maxCal + 1, 0);
  for (int c = 0; c <= maxCal; ++c) {
    double best = -1.0;
    for (int c1 = 0; c1 <= c; ++c1) {
      double v = A[c1] + B[c - c1];
      if (v > best) {
        best = v;
        split[c] = c1;
      }
    }
    R[c] = best;
  }
  return R;
}

// Score a plan: hit the protein target with minimal dining calories,
// and penalize going over the daily calorie limit.
double planCost(const Profile &p, double protein, int calories) {
  double missingProtein = std::max(0.0, p.remainingProteinTarget - protein);
  double excessCalories = std::max(0, calories - p.remainingCalorieTarget);
  return kProteinWeight * missingProtein + kCalorieWeight * calories +
         kExcessCalorieWeight * excessCalories;
}

const char *goalName(Goal g) {
  switch (g) {
  case Goal::Cut:
    return "cut";
  case Goal::Maintain:
    return "maintain";
  case Goal::Bulk:
    return "bulk";
  }
  return "";
}

// Merge the per-meal frontiers into one for the whole day. splits[m] records
// how calories were divided at each step so we can unwind it later.
std::vector<double>
combineMeals(const std::vector<std::vector<double>> &frontiers,
             std::vector<std::vector<int>> &splits, int maxCal) {
  splits.assign(frontiers.size(), std::vector<int>());
  std::vector<double> F = frontiers[0];
  for (size_t m = 1; m < frontiers.size(); ++m)
    F = convolve(F, frontiers[m], splits[m], maxCal);
  return F;
}

// Pick the daily calorie total with the lowest cost.
int bestTarget(const std::vector<double> &F, const Profile &profile) {
  int target = 0;
  double bestCost = planCost(profile, F[0], 0);
  for (int c = 1; c < static_cast<int>(F.size()); ++c) {
    double cost = planCost(profile, F[c], c);
    if (cost < bestCost - kEps) {
      bestCost = cost;
      target = c;
    }
  }
  return target;
}

// Undo combineMeals: how many calories does each meal get?
std::vector<int> splitBudget(const std::vector<std::vector<int>> &splits,
                             int target) {
  std::vector<int> budget(splits.size(), 0);
  int c = target;
  for (size_t m = splits.size() - 1; m >= 1; --m) {
    int upTo = splits[m][c];
    budget[m] = c - upTo;
    c = upTo;
  }
  budget[0] = c;
  return budget;
}

void totalUp(DayPlan &plan, const std::vector<std::string> &meals,
             const Profile &profile) {
  for (const std::string &meal : meals) {
    for (const auto &[item, n] : plan.meals[meal]) {
      plan.protein += item.protein * n;
      plan.calories += item.calories * n;
    }
  }
  plan.cost = planCost(profile, plan.protein, plan.calories);
  plan.flexCalories =
      std::max(0, profile.remainingCalorieTarget - plan.calories);
}

// Best day if every meal has to come from this one court.
DayPlan planCourt(const std::string &court, const CourtMenu &menu,
                  const std::vector<std::string> &meals,
                  const Profile &profile) {
  const int maxCal = profile.maxCalories();

  std::vector<MealTable> tables;
  std::vector<std::vector<double>> frontiers;
  for (const std::string &meal : meals) {
    auto it = menu.find(meal);
    tables.push_back(
        solveMeal(it == menu.end() ? kNoItems : it->second, maxCal));
    frontiers.push_back(tables.back().frontier());
  }

  std::vector<std::vector<int>> splits;
  std::vector<double> F = combineMeals(frontiers, splits, maxCal);
  int target = bestTarget(F, profile);
  std::vector<int> budget = splitBudget(splits, target);

  DayPlan plan;
  plan.court = court;
  plan.reached = F[target] >= profile.remainingProteinTarget - kEps;
  for (size_t m = 0; m < meals.size(); ++m) {
    plan.meals[meals[m]] = backtrackMeal(tables[m], budget[m]);
    if (!plan.meals[meals[m]].empty())
      plan.mealCourts[meals[m]] = court;
  }
  totalUp(plan, meals, profile);
  return plan;
}

bool better(const DayPlan &a, const DayPlan &b) {
  if (std::abs(a.cost - b.cost) > kEps)
    return a.cost < b.cost;
  return a.calories < b.calories;
}

} // namespace

std::optional<DayPlan> planBestCourt(const CourtMenus &courts,
                                     const std::vector<std::string> &meals,
                                     const Profile &profile) {
  if (meals.empty())
    return std::nullopt;

  std::optional<DayPlan> best;
  for (const auto &[court, menu] : courts) {
    DayPlan p = planCourt(court, menu, meals, profile);
    if (!best || better(p, *best))
      best = std::move(p);
  }
  return best;
}

// Like planBestCourt, but each meal can come from a different court.
std::optional<DayPlan> planOptimalDay(const CourtMenus &courts,
                                      const std::vector<std::string> &meals,
                                      const Profile &profile) {
  if (meals.empty() || courts.empty())
    return std::nullopt;

  const int maxCal = profile.maxCalories();

  struct Option {
    std::string court;
    MealTable table;
  };

  std::vector<std::vector<Option>> options(meals.size());
  std::vector<std::vector<double>> frontiers(meals.size());
  std::vector<std::vector<int>> chosen(meals.size());

  for (size_t m = 0; m < meals.size(); ++m) {
    for (const auto &[court, menu] : courts) {
      auto it = menu.find(meals[m]);
      if (it != menu.end() && !it->second.empty())
        options[m].push_back({court, solveMeal(it->second, maxCal)});
    }
    if (options[m].empty())
      options[m].push_back({"", solveMeal(kNoItems, maxCal)});

    // at each calorie budget, use whichever court gives the most protein
    frontiers[m].assign(maxCal + 1, 0.0);
    chosen[m].assign(maxCal + 1, 0);
    for (int c = 0; c <= maxCal; ++c) {
      double bestProtein = -1.0;
      for (size_t i = 0; i < options[m].size(); ++i) {
        double p = options[m][i].table.frontier()[c];
        if (p > bestProtein) {
          bestProtein = p;
          chosen[m][c] = static_cast<int>(i);
        }
      }
      frontiers[m][c] = bestProtein;
    }
  }

  std::vector<std::vector<int>> splits;
  std::vector<double> F = combineMeals(frontiers, splits, maxCal);
  int target = bestTarget(F, profile);
  std::vector<int> budget = splitBudget(splits, target);

  DayPlan plan;
  plan.reached = F[target] >= profile.remainingProteinTarget - kEps;

  std::set<std::string> usedCourts;
  for (size_t m = 0; m < meals.size(); ++m) {
    const Option &opt = options[m][chosen[m][budget[m]]];
    Servings &servings = plan.meals[meals[m]];
    servings = backtrackMeal(opt.table, budget[m]);
    if (!servings.empty() && !opt.court.empty()) {
      plan.mealCourts[meals[m]] = opt.court;
      usedCourts.insert(opt.court);
    }
  }
  totalUp(plan, meals, profile);

  if (usedCourts.size() == 1)
    plan.court = *usedCourts.begin();
  else if (usedCourts.size() > 1)
    plan.court = "Multiple Courts";
  else
    plan.court = "None";

  return plan;
}

void printPlan(std::ostream &os, const DayPlan &plan,
               const std::vector<std::string> &meals, const Profile &profile) {
  os << "\n----- Plan: " << plan.court << " (" << goalName(profile.goal)
     << ") -----\n";

  if (!profile.externalFoods.empty()) {
    os << "\n=== Logged External Foods ===\n";
    for (const auto &food : profile.externalFoods)
      os << food.quantity << "x " << food.name << " ("
         << food.protein * food.quantity << "g protein, "
         << food.calories * food.quantity << " cal)\n";
    os << "External Total: " << profile.externalProtein << "g protein, "
       << profile.externalCalories << " cal\n";
    os << "Remaining Dining Targets: " << profile.remainingProteinTarget
       << "g protein, " << profile.remainingCalorieTarget << " cal\n";
  }

  if (!plan.reached)
    os << "(could not reach " << profile.remainingProteinTarget
       << "g protein; showing best trade-off)\n";

  for (const std::string &meal : meals) {
    auto mit = plan.meals.find(meal);
    if (mit == plan.meals.end())
      continue;

    std::string courtLabel;
    auto cit = plan.mealCourts.find(meal);
    if (cit != plan.mealCourts.end() && !cit->second.empty())
      courtLabel = " [" + cit->second + "]";

    os << "\n=== " << meal << courtLabel << " ===\n";
    if (mit->second.empty())
      os << "(nothing)\n";
    for (const auto &[item, n] : mit->second)
      os << n << "x " << item.name << " (" << item.protein * n << "g protein, "
         << item.calories * n << " cal)\n";
  }

  os << "\nDining Total: " << plan.protein << "g protein, " << plan.calories
     << " cal\n";
  if (!profile.externalFoods.empty())
    os << "Daily Total (including external): "
       << (plan.protein + profile.externalProtein) << "g protein, "
       << (plan.calories + profile.externalCalories) << " cal\n";
  os << "Daily Targets: " << profile.proteinTarget << "g protein, "
     << profile.calorieTarget << " cal\n";

  int totalCalories = plan.calories + profile.externalCalories;
  int flexCalories = profile.calorieTarget - totalCalories;
  if (flexCalories > 0) {
    os << "\nRemaining Flex Calories: " << flexCalories << " cal\n"
       << "(use these for carbs, sides, or snacks as you like)\n";
  } else if (flexCalories < 0) {
    os << "\nCalories over target: " << -flexCalories << " cal\n";
  }
}

void printPlan(const DayPlan &plan, const std::vector<std::string> &meals,
               const Profile &profile) {
  printPlan(std::cout, plan, meals, profile);
}

void savePlan(const std::string &path, const DayPlan &plan,
              const std::vector<std::string> &meals, const Profile &profile) {
  std::ofstream out(path);
  if (out)
    printPlan(out, plan, meals, profile);
}

#include "optimize.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>

namespace {

constexpr int kMaxServings = 4;
constexpr double kEps = 1e-9;

// protein deficit is heavily penalized (20.0) because hitting the protein target is the main objective.
// calorie weight (0.005) gently breaks ties toward leaner foods, while excess calorie weight (5.0) sharply penalizes overeating.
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

// dp[j][c] stores the maximum protein achievable using a subset of the first j chunks within c calories
struct MealTable {
  std::vector<Chunk> chunks;
  std::vector<std::vector<double>> dp;
  const std::vector<double> &frontier() const { return dp.back(); }
};

MealTable solveMeal(const std::vector<PlanItem> &items, int maxCalories) {
  MealTable mealTable;

  // bounded knapsack binary splitting: decompose up to 4 servings into powers of two (1, 2, ...).
  // any serving count from 1 to 4 can be represented as a combination of binary chunks, turning bounded knapsack into 0/1 knapsack.
  for (const PlanItem &item : items) {
    int remainingServings = kMaxServings;
    for (int chunkSize = 1; remainingServings > 0; chunkSize *= 2) {
      int servingsToTake = std::min(chunkSize, remainingServings);
      remainingServings -= servingsToTake;
      if (item.calories * servingsToTake > maxCalories)
        continue;
      mealTable.chunks.push_back(
          {&item, servingsToTake, item.protein * servingsToTake,
           item.calories * servingsToTake});
    }
  }

  mealTable.dp.assign(mealTable.chunks.size() + 1,
                      std::vector<double>(maxCalories + 1, 0.0));
  for (size_t chunkIdx = 1; chunkIdx <= mealTable.chunks.size(); ++chunkIdx) {
    const Chunk &chunk = mealTable.chunks[chunkIdx - 1];
    for (int calBudget = 0; calBudget <= maxCalories; ++calBudget) {
      mealTable.dp[chunkIdx][calBudget] = mealTable.dp[chunkIdx - 1][calBudget];
      if (calBudget >= chunk.calories) {
        mealTable.dp[chunkIdx][calBudget] =
            std::max(mealTable.dp[chunkIdx][calBudget],
                     mealTable.dp[chunkIdx - 1][calBudget - chunk.calories] +
                         chunk.protein);
      }
    }
  }
  return mealTable;
}

// traces backwards through the dp table to identify which food chunks were selected for a given calorie budget
Servings backtrackMeal(const MealTable &table, int budget) {
  std::map<std::string, std::pair<PlanItem, int>> pickedItems;
  int remainingCalories = budget;
  for (size_t chunkIdx = table.chunks.size(); chunkIdx >= 1; --chunkIdx) {
    if (table.dp[chunkIdx][remainingCalories] !=
        table.dp[chunkIdx - 1][remainingCalories]) {
      const Chunk &chunk = table.chunks[chunkIdx - 1];
      auto &entry = pickedItems[chunk.item->id];
      entry.first = *chunk.item;
      entry.second += chunk.servings;
      remainingCalories -= chunk.calories;
    }
  }

  Servings servingsList;
  for (auto &[itemId, entry] : pickedItems)
    servingsList.push_back(entry);
  return servingsList;
}

// (max, +) convolution merges two meal frontiers into an optimal combined frontier in o(c^2).
// split_history[total_cal] remembers how many calories went to the first meal so we can reconstruct exact meal budgets later.
std::vector<double> convolve(const std::vector<double> &frontierA,
                             const std::vector<double> &frontierB,
                             std::vector<int> &splitHistory, int maxCalories) {
  std::vector<double> combinedFrontier(maxCalories + 1, 0.0);
  splitHistory.assign(maxCalories + 1, 0);
  for (int totalCal = 0; totalCal <= maxCalories; ++totalCal) {
    double bestProtein = -1.0;
    for (int calForA = 0; calForA <= totalCal; ++calForA) {
      double combinedProtein = frontierA[calForA] + frontierB[totalCal - calForA];
      if (combinedProtein > bestProtein) {
        bestProtein = combinedProtein;
        splitHistory[totalCal] = calForA;
      }
    }
    combinedFrontier[totalCal] = bestProtein;
  }
  return combinedFrontier;
}

// calculates the overall penalty score: missing protein is penalized most, while overeating calories is also penalized
double planCost(const Profile &profile, double protein, int calories) {
  double missingProtein =
      std::max(0.0, profile.remainingProteinTarget - protein);
  double excessCalories =
      std::max(0, calories - profile.remainingCalorieTarget);
  return kProteinWeight * missingProtein + kCalorieWeight * calories +
         kExcessCalorieWeight * excessCalories;
}

const char *goalName(Goal goal) {
  switch (goal) {
  case Goal::Cut:
    return "cut";
  case Goal::Maintain:
    return "maintain";
  case Goal::Bulk:
    return "bulk";
  }
  return "";
}

// sequentially combines all meal frontiers into one full-day frontier
std::vector<double>
combineMeals(const std::vector<std::vector<double>> &frontiers,
             std::vector<std::vector<int>> &splitHistories, int maxCalories) {
  splitHistories.assign(frontiers.size(), std::vector<int>());
  std::vector<double> combinedFrontier = frontiers[0];
  for (size_t mealIdx = 1; mealIdx < frontiers.size(); ++mealIdx) {
    combinedFrontier = convolve(combinedFrontier, frontiers[mealIdx],
                                splitHistories[mealIdx], maxCalories);
  }
  return combinedFrontier;
}

// finds the calorie level on the daily frontier that minimizes the plan cost function
int bestTarget(const std::vector<double> &frontier, const Profile &profile) {
  int targetCalories = 0;
  double lowestCost = planCost(profile, frontier[0], 0);
  for (int cal = 1; cal < static_cast<int>(frontier.size()); ++cal) {
    double currentCost = planCost(profile, frontier[cal], cal);
    if (currentCost < lowestCost - kEps) {
      lowestCost = currentCost;
      targetCalories = cal;
    }
  }
  return targetCalories;
}

// unwinds the convolution split history to determine each meal's calorie allotment
std::vector<int>
splitBudget(const std::vector<std::vector<int>> &splitHistories,
            int targetCalories) {
  std::vector<int> mealBudgets(splitHistories.size(), 0);
  int remainingCalories = targetCalories;
  for (size_t mealIdx = splitHistories.size() - 1; mealIdx >= 1; --mealIdx) {
    int priorCalories = splitHistories[mealIdx][remainingCalories];
    mealBudgets[mealIdx] = remainingCalories - priorCalories;
    remainingCalories = priorCalories;
  }
  mealBudgets[0] = remainingCalories;
  return mealBudgets;
}

void totalUp(DayPlan &plan, const std::vector<std::string> &meals,
             const Profile &profile) {
  for (const std::string &meal : meals) {
    for (const auto &[item, count] : plan.meals[meal]) {
      plan.protein += item.protein * count;
      plan.calories += item.calories * count;
    }
  }
  plan.cost = planCost(profile, plan.protein, plan.calories);
  // flex calories are calories left over after meeting protein, giving students freedom to eat whatever sides they like
  plan.flexCalories =
      std::max(0, profile.remainingCalorieTarget - plan.calories);
}

} // namespace

// finds the globally optimal day by allowing each meal to come from whichever dining court has the highest protein options
std::optional<DayPlan> planOptimalDay(const CourtMenus &courts,
                                      const std::vector<std::string> &meals,
                                      const Profile &profile) {
  if (meals.empty() || courts.empty())
    return std::nullopt;

  const int maxCalories = profile.maxCalories();

  struct Option {
    std::string court;
    MealTable table;
  };

  std::vector<std::vector<Option>> options(meals.size());
  std::vector<std::vector<double>> frontiers(meals.size());
  std::vector<std::vector<int>> chosenOption(meals.size());

  for (size_t mealIdx = 0; mealIdx < meals.size(); ++mealIdx) {
    for (const auto &[courtName, menu] : courts) {
      auto mealIter = menu.find(meals[mealIdx]);
      if (mealIter != menu.end() && !mealIter->second.empty())
        options[mealIdx].push_back(
            {courtName, solveMeal(mealIter->second, maxCalories)});
    }
    if (options[mealIdx].empty())
      options[mealIdx].push_back({"", solveMeal(kNoItems, maxCalories)});

    // taking the upper envelope across dining courts for each calorie budget ensures we pick whichever court yields the most protein
    frontiers[mealIdx].assign(maxCalories + 1, 0.0);
    chosenOption[mealIdx].assign(maxCalories + 1, 0);
    for (int calBudget = 0; calBudget <= maxCalories; ++calBudget) {
      double bestProtein = -1.0;
      for (size_t optionIdx = 0; optionIdx < options[mealIdx].size();
           ++optionIdx) {
        double proteinValue =
            options[mealIdx][optionIdx].table.frontier()[calBudget];
        if (proteinValue > bestProtein) {
          bestProtein = proteinValue;
          chosenOption[mealIdx][calBudget] = static_cast<int>(optionIdx);
        }
      }
      frontiers[mealIdx][calBudget] = bestProtein;
    }
  }

  std::vector<std::vector<int>> splitHistories;
  std::vector<double> combinedFrontier =
      combineMeals(frontiers, splitHistories, maxCalories);
  int targetCalories = bestTarget(combinedFrontier, profile);
  std::vector<int> mealBudgets =
      splitBudget(splitHistories, targetCalories);

  DayPlan plan;
  plan.reached =
      combinedFrontier[targetCalories] >= profile.remainingProteinTarget - kEps;

  std::set<std::string> usedCourts;
  for (size_t mealIdx = 0; mealIdx < meals.size(); ++mealIdx) {
    int allocatedCalories = mealBudgets[mealIdx];
    int chosenIdx = chosenOption[mealIdx][allocatedCalories];
    const Option &selectedOption = options[mealIdx][chosenIdx];

    Servings &servings = plan.meals[meals[mealIdx]];
    servings = backtrackMeal(selectedOption.table, allocatedCalories);
    if (!servings.empty() && !selectedOption.court.empty()) {
      plan.mealCourts[meals[mealIdx]] = selectedOption.court;
      usedCourts.insert(selectedOption.court);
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

void printPlan(std::ostream &outStream, const DayPlan &plan,
               const std::vector<std::string> &meals, const Profile &profile) {
  outStream << "\n----- Plan: " << plan.court << " (" << goalName(profile.goal)
            << ") -----\n";

  if (!profile.externalFoods.empty()) {
    outStream << "\n=== Logged External Foods ===\n";
    for (const auto &food : profile.externalFoods) {
      outStream << food.quantity << "x " << food.name << " ("
                << food.protein * food.quantity << "g protein, "
                << food.calories * food.quantity << " cal)\n";
    }
    outStream << "External Total: " << profile.externalProtein << "g protein, "
              << profile.externalCalories << " cal\n";
    outStream << "Remaining Dining Targets: "
              << profile.remainingProteinTarget << "g protein, "
              << profile.remainingCalorieTarget << " cal\n";
  }

  if (!plan.reached) {
    outStream << "(could not reach " << profile.remainingProteinTarget
              << "g protein; showing best trade-off)\n";
  }

  for (const std::string &meal : meals) {
    auto mealIter = plan.meals.find(meal);
    if (mealIter == plan.meals.end())
      continue;

    std::string courtLabel;
    auto courtIter = plan.mealCourts.find(meal);
    if (courtIter != plan.mealCourts.end() && !courtIter->second.empty())
      courtLabel = " [" + courtIter->second + "]";

    outStream << "\n=== " << meal << courtLabel << " ===\n";
    if (mealIter->second.empty())
      outStream << "(nothing)\n";
    for (const auto &[item, count] : mealIter->second) {
      outStream << count << "x " << item.name << " (" << item.protein * count
                << "g protein, " << item.calories * count << " cal)\n";
    }
  }

  outStream << "\nDining Total: " << plan.protein << "g protein, "
            << plan.calories << " cal\n";
  if (!profile.externalFoods.empty()) {
    outStream << "Daily Total (including external): "
              << (plan.protein + profile.externalProtein) << "g protein, "
              << (plan.calories + profile.externalCalories) << " cal\n";
  }
  outStream << "Daily Targets: " << profile.proteinTarget << "g protein, "
            << profile.calorieTarget << " cal\n";

  int totalCalories = plan.calories + profile.externalCalories;
  int flexCalories = profile.calorieTarget - totalCalories;
  if (flexCalories > 0) {
    outStream << "\nRemaining Flex Calories: " << flexCalories << " cal\n"
              << "(use these for carbs, sides, or snacks as you like)\n";
  } else if (flexCalories < 0) {
    outStream << "\nCalories over target: " << -flexCalories << " cal\n";
  }
}

void printPlan(const DayPlan &plan, const std::vector<std::string> &meals,
               const Profile &profile) {
  printPlan(std::cout, plan, meals, profile);
}

void savePlan(const std::string &filePath, const DayPlan &plan,
              const std::vector<std::string> &meals, const Profile &profile) {
  std::ofstream outFile(filePath);
  if (!outFile) {
    std::cerr << "error: unable to open file for writing at " << filePath
              << "\n";
    return;
  }
  printPlan(outFile, plan, meals, profile);
}

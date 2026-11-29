#include "top_items.hpp"

#include "retrieve.hpp"
#include <algorithm>
#include <iostream>

// protein has 4 kcal per gram; multiplying by 4 calculates the fraction of total calories that come from protein
double scoreFood(double protein, int calories) {
  if (calories <= 0)
    return 0.0;
  return (protein * 4.0) / calories;
}

// purdue labels late-afternoon dining court service as 'late lunch', but for daily planning it serves as lunch
std::string normalizeMeal(const std::string &mealName) {
  if (mealName == "Late Lunch")
    return "Lunch";
  return mealName;
}

const Nutrition &getNutrition(const std::string &itemId,
                              const std::string &itemName,
                              NutritionCache &cache) {
  auto cacheIter = cache.find(itemId);
  if (cacheIter != cache.end())
    return cacheIter->second;

  Nutrition foodDetails;
  foodDetails.name = itemName;

  try {
    nlohmann::json details = retrieveNutrition(itemId);

    if (details.contains("Nutrition") && details["Nutrition"].is_array()) {
      for (const auto &nutrient : details["Nutrition"]) {
        std::string nutrientName = nutrient.value("Name", "");
        if (nutrientName == "Protein")
          foodDetails.protein = nutrient.value("Value", 0.0);
        else if (nutrientName == "Calories")
          foodDetails.calories =
              static_cast<int>(nutrient.value("Value", 0.0));
      }

      // only score foods meeting the minimum protein threshold to filter out empty snacks and condiments
      if (foodDetails.calories > 0 && foodDetails.protein >= kMinProtein) {
        foodDetails.score =
            scoreFood(foodDetails.protein, foodDetails.calories);
        foodDetails.valid = true;
      }
    }
  } catch (const std::exception &e) {
    std::cerr << "error parsing nutrition for " << itemName << ": " << e.what()
              << "\n";
  }

  return cache.emplace(itemId, foodDetails).first->second;
}

void collectItems(const nlohmann::json &courtMenuJson,
                  const std::string &courtName, NutritionCache &cache,
                  MealMenus &menus) {
  if (!courtMenuJson.contains("Meals") || !courtMenuJson["Meals"].is_array())
    return;

  for (const auto &mealObj : courtMenuJson["Meals"]) {
    std::string mealName = normalizeMeal(mealObj.value("Name", ""));
    if (std::find(kMeals.begin(), kMeals.end(), mealName) == kMeals.end())
      continue;
    if (!mealObj.contains("Stations") || !mealObj["Stations"].is_array())
      continue;

    for (const auto &stationObj : mealObj["Stations"]) {
      if (!stationObj.contains("Items") || !stationObj["Items"].is_array())
        continue;

      for (const auto &itemObj : stationObj["Items"]) {
        if (!itemObj.contains("ID") || !itemObj.contains("Name"))
          continue;
        // some items on the menu are unconfirmed placeholders without published nutrition data
        if (!itemObj.value("NutritionReady", false))
          continue;

        std::string itemId = itemObj["ID"].get<std::string>();
        std::string itemName = itemObj["Name"].get<std::string>();

        if (!getNutrition(itemId, itemName, cache).valid)
          continue;

        // items are often served across multiple stations within the same court; deduplicate so the court appears only once
        auto &courtList = menus[mealName][itemId];
        if (std::find(courtList.begin(), courtList.end(), courtName) ==
            courtList.end())
          courtList.push_back(courtName);
      }
    }
  }
}

std::vector<std::string> getDiningCourts() {
  std::vector<std::string> diningCourts;
  nlohmann::json locationData = retrieveData();

  if (!locationData.contains("Location") || !locationData["Location"].is_array())
    return diningCourts;

  // purdue api returns retail cafes, markets, and on-the-go; filter specifically for all-you-care-to-eat dining courts
  for (const auto &locationObj : locationData["Location"]) {
    if (locationObj.value("Type", "") == "Dining Courts")
      diningCourts.push_back(locationObj.value("Name", ""));
  }

  return diningCourts;
}

void fetchAll(NutritionCache &cache, MealMenus &menus) {
  for (const std::string &courtName : getDiningCourts()) {
    std::cerr << "Fetching " << courtName << "...\n";
    collectItems(retrieveData(courtName), courtName, cache, menus);
  }
}

void printSection(const std::string &mealName, const MealMenus &menus,
                  const NutritionCache &cache) {
  std::cout << "\n=== " << mealName << " ===\n";

  auto mealIter = menus.find(mealName);
  if (mealIter == menus.end() || mealIter->second.empty()) {
    std::cout << "(no data)\n";
    return;
  }

  struct RankedFoodItem {
    const Nutrition *nutrition;
    const std::vector<std::string> *servingCourts;
  };

  std::vector<RankedFoodItem> rankedItems;
  for (const auto &[itemId, courtList] : mealIter->second) {
    auto cacheIter = cache.find(itemId);
    if (cacheIter != cache.end())
      rankedItems.push_back({&cacheIter->second, &courtList});
  }

  // partial sort is o(n log k) which avoids fully sorting hundreds of items when we only present the top 15
  size_t displayCount = std::min(kTopN, rankedItems.size());
  std::partial_sort(
      rankedItems.begin(), rankedItems.begin() + displayCount,
      rankedItems.end(), [](const RankedFoodItem &a, const RankedFoodItem &b) {
        return a.nutrition->score > b.nutrition->score;
      });

  for (size_t rank = 0; rank < displayCount; ++rank) {
    const Nutrition &food = *rankedItems[rank].nutrition;
    const std::vector<std::string> &courts = *rankedItems[rank].servingCourts;

    std::cout << rank + 1 << ". " << food.name << " [";
    for (size_t courtIdx = 0; courtIdx < courts.size(); ++courtIdx)
      std::cout << (courtIdx ? ", " : "") << courts[courtIdx];
    std::cout << "]: " << food.score << " (" << food.protein << "g protein, "
              << food.calories << " cal)\n";
  }
}

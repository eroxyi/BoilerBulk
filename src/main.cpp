#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>

#include "optimize.hpp"
#include "top_items.hpp"

namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;

constexpr const char *kAppName = "dining-planner";
constexpr const char *kConfigFile = "profile.json";
constexpr const char *kExternalFoodFile = "external_food.json";

// search standard linux xdg directories first, then fallback to local data/ for quick local testing
fs::path findConfig(const char *fileName) {
  std::vector<fs::path> searchPaths;

  const char *xdgConfigHome = std::getenv("XDG_CONFIG_HOME");
  if (xdgConfigHome && *xdgConfigHome)
    searchPaths.push_back(fs::path(xdgConfigHome) / kAppName / fileName);

  const char *userHome = std::getenv("HOME");
  if (userHome && *userHome)
    searchPaths.push_back(fs::path(userHome) / ".config" / kAppName / fileName);

  searchPaths.push_back(fs::path("data") / fileName);

  for (const fs::path &candidatePath : searchPaths) {
    if (fs::exists(candidatePath))
      return candidatePath;
  }
  return fileName;
}

bool parseGoal(const std::string &goalStr, Goal &outGoal) {
  if (goalStr == "cut")
    outGoal = Goal::Cut;
  else if (goalStr == "maintain")
    outGoal = Goal::Maintain;
  else if (goalStr == "bulk")
    outGoal = Goal::Bulk;
  else
    return false;
  return true;
}

bool isPositiveNumber(const json &value) {
  return value.is_number() && value.get<double>() > 0.0;
}

double getNumberOr(const json &jsonObj, const char *key, double fallback) {
  if (jsonObj.contains(key) && jsonObj[key].is_number())
    return jsonObj[key].get<double>();
  return fallback;
}

bool parseFoodItem(const json &itemJson, ExternalFood &food) {
  if (!itemJson.is_object() || !itemJson.contains("name") ||
      !itemJson["name"].is_string())
    return false;

  food.name = itemJson["name"].get<std::string>();
  food.calories =
      static_cast<int>(std::lround(getNumberOr(itemJson, "calories", 0)));
  food.protein = getNumberOr(itemJson, "protein_g", 0.0);
  food.quantity =
      static_cast<int>(std::lround(getNumberOr(itemJson, "quantity", 1)));
  if (food.quantity <= 0)
    food.quantity = 1;
  return true;
}

void loadFoodsFromArray(const json &foodArray, Profile &profile) {
  if (!foodArray.is_array())
    return;
  for (const auto &itemEntry : foodArray) {
    ExternalFood food;
    if (parseFoodItem(itemEntry, food))
      profile.addExternalFood(food);
  }
}

// supports either a plain array of foods or an object wrapped in a 'foods' key for config flexibility
bool loadExternalFoods(const fs::path &filePath, Profile &profile) {
  std::ifstream fileStream(filePath);
  if (!fileStream)
    return false;

  json parsedJson = json::parse(fileStream, nullptr, false);
  if (parsedJson.is_discarded()) {
    std::cerr << filePath.string() << ": file does not contain valid JSON\n";
    return false;
  }

  if (parsedJson.is_array())
    loadFoodsFromArray(parsedJson, profile);
  else if (parsedJson.is_object() && parsedJson.contains("foods"))
    loadFoodsFromArray(parsedJson["foods"], profile);
  return true;
}

bool reportInvalidConfigField(const fs::path &filePath,
                              const std::string &fieldName) {
  std::cerr << filePath.string() << ": invalid value provided for \""
            << fieldName << "\"\n";
  return false;
}

bool loadProfile(const fs::path &filePath, Profile &profile) {
  std::ifstream fileStream(filePath);
  if (!fileStream) {
    std::cerr << "No config found at " << filePath.string()
              << "\nRun ./scripts/setup_profile.sh or create it manually, e.g.:\n"
                 "{\n  \"weight_kg\": 80,\n  \"goal\": \"cut\"\n}\n";
    return false;
  }

  json profileJson = json::parse(fileStream, nullptr, false);
  if (profileJson.is_discarded() || !profileJson.is_object()) {
    std::cerr << filePath.string() << ": not a valid JSON object\n";
    return false;
  }

  for (const auto &[fieldName, jsonValue] : profileJson.items()) {
    if (fieldName == "weight_kg") {
      if (!isPositiveNumber(jsonValue))
        return reportInvalidConfigField(filePath, fieldName);
      profile.weightKg = jsonValue.get<double>();
    } else if (fieldName == "goal") {
      if (!jsonValue.is_string() ||
          !parseGoal(jsonValue.get<std::string>(), profile.goal))
        return reportInvalidConfigField(filePath, fieldName);
    } else if (fieldName == "calorie_target") {
      if (!isPositiveNumber(jsonValue))
        return reportInvalidConfigField(filePath, fieldName);
      profile.calorieTarget =
          static_cast<int>(std::lround(jsonValue.get<double>()));
    } else if (fieldName == "protein_target") {
      if (!isPositiveNumber(jsonValue))
        return reportInvalidConfigField(filePath, fieldName);
      profile.proteinTarget = jsonValue.get<double>();
    } else if (fieldName == "foods") {
      loadFoodsFromArray(jsonValue, profile);
    } else if (fieldName == "ntfy_topic") {
      if (jsonValue.is_string())
        profile.ntfyTopic = jsonValue.get<std::string>();
    } else {
      std::cerr << filePath.string() << ": ignoring unknown key \"" << fieldName
                << "\"\n";
    }
  }

  if (!profile.resolve()) {
    std::cerr << filePath.string()
              << ": \"weight_kg\" is required unless both \"calorie_target\" "
                 "and \"protein_target\" are set\n";
    return false;
  }
  return true;
}

} // namespace

int main(int argc, char **argv) {
  if (argc > 3) {
    std::cerr << "Usage: " << argv[0]
              << " [profile.json] [external_food.json]\n";
    return 1;
  }

  fs::path profilePath =
      argc > 1 ? fs::path(argv[1]) : findConfig(kConfigFile);
  fs::path externalFoodsPath =
      argc > 2 ? fs::path(argv[2]) : findConfig(kExternalFoodFile);

  Profile profile;
  if (!loadProfile(profilePath, profile))
    return 1;

  // skip loading external foods twice if both command arguments accidentally point to the same file
  std::error_code errorCode;
  if (fs::exists(externalFoodsPath) &&
      !fs::equivalent(profilePath, externalFoodsPath, errorCode)) {
    if (!loadExternalFoods(externalFoodsPath, profile))
      return 1;
  }

  NutritionCache nutritionCache;
  MealMenus menus;
  fetchAll(nutritionCache, menus);

  // transform meal -> item -> courts into court -> meal -> items so the knapsack optimizer can evaluate each court independently
  CourtMenus menusByCourt;
  for (const auto &[mealName, itemMap] : menus) {
    for (const auto &[itemId, courtList] : itemMap) {
      for (const std::string &courtName : courtList) {
        auto cacheIter = nutritionCache.find(itemId);
        if (cacheIter != nutritionCache.end()) {
          const Nutrition &nutrition = cacheIter->second;
          menusByCourt[courtName][mealName].push_back(
              {itemId, nutrition.name, nutrition.protein, nutrition.calories});
        }
      }
    }
  }

  if (auto dailyPlan = planOptimalDay(menusByCourt, kMeals, profile)) {
    printPlan(*dailyPlan, kMeals, profile);
    fs::create_directories("output", errorCode);
    savePlan("output/daily_plan.txt", *dailyPlan, kMeals, profile);
  } else {
    std::cout << "No items found.\n";
  }

  std::cout << "\n----- Top protein dense items -----\n";
  for (const std::string &mealName : kMeals)
    printSection(mealName, menus, nutritionCache);
  return 0;
}

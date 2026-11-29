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

// look in $XDG_CONFIG_HOME, then ~/.config, then ./data. If nothing exists
// yet, fall back to the bare filename in the current directory.
fs::path findConfig(const char *file) {
  std::vector<fs::path> candidates;

  const char *xdg = std::getenv("XDG_CONFIG_HOME");
  if (xdg && *xdg)
    candidates.push_back(fs::path(xdg) / kAppName / file);

  const char *home = std::getenv("HOME");
  if (home && *home)
    candidates.push_back(fs::path(home) / ".config" / kAppName / file);

  candidates.push_back(fs::path("data") / file);

  for (const fs::path &p : candidates)
    if (fs::exists(p))
      return p;
  return file;
}

bool parseGoal(const std::string &g, Goal &out) {
  if (g == "cut")
    out = Goal::Cut;
  else if (g == "maintain")
    out = Goal::Maintain;
  else if (g == "bulk")
    out = Goal::Bulk;
  else
    return false;
  return true;
}

bool positive(const json &v) { return v.is_number() && v.get<double>() > 0.0; }

double numberOr(const json &j, const char *key, double fallback) {
  if (j.contains(key) && j[key].is_number())
    return j[key].get<double>();
  return fallback;
}

// Reads one {"name", "calories", "protein_g", "quantity"} entry.
bool parseFoodItem(const json &item, ExternalFood &food) {
  if (!item.is_object() || !item.contains("name") || !item["name"].is_string())
    return false;

  food.name = item["name"].get<std::string>();
  food.calories = static_cast<int>(std::lround(numberOr(item, "calories", 0)));
  food.protein = numberOr(item, "protein_g", 0.0);
  food.quantity = static_cast<int>(std::lround(numberOr(item, "quantity", 1)));
  if (food.quantity <= 0)
    food.quantity = 1;
  return true;
}

void addFoods(const json &list, Profile &p) {
  if (!list.is_array())
    return;
  for (const auto &entry : list) {
    ExternalFood food;
    if (parseFoodItem(entry, food))
      p.addExternalFood(food);
  }
}

// the file is either a bare list of foods or {"foods": [...]}.
bool loadExternalFoods(const fs::path &path, Profile &p) {
  std::ifstream in(path);
  if (!in)
    return false;

  json j = json::parse(in, nullptr, false);
  if (j.is_discarded()) {
    std::cerr << path.string() << ": not valid JSON\n";
    return false;
  }

  if (j.is_array())
    addFoods(j, p);
  else if (j.is_object() && j.contains("foods"))
    addFoods(j["foods"], p);
  return true;
}

bool badValue(const fs::path &path, const std::string &key) {
  std::cerr << path.string() << ": invalid value for \"" << key << "\"\n";
  return false;
}

bool loadProfile(const fs::path &path, Profile &p) {
  std::ifstream in(path);
  if (!in) {
    std::cerr << "No config found at " << path.string()
              << "\nCreate it, e.g.:\n"
                 "{\n  \"weight_kg\": 80,\n  \"goal\": \"cut\"\n}\n";
    return false;
  }

  json j = json::parse(in, nullptr, false);
  if (j.is_discarded() || !j.is_object()) {
    std::cerr << path.string() << ": not a valid JSON object\n";
    return false;
  }

  for (const auto &[key, v] : j.items()) {
    if (key == "weight_kg") {
      if (!positive(v))
        return badValue(path, key);
      p.weightKg = v.get<double>();
    } else if (key == "goal") {
      if (!v.is_string() || !parseGoal(v.get<std::string>(), p.goal))
        return badValue(path, key);
    } else if (key == "calorie_target") {
      if (!positive(v))
        return badValue(path, key);
      p.calorieTarget = static_cast<int>(std::lround(v.get<double>()));
    } else if (key == "protein_target") {
      if (!positive(v))
        return badValue(path, key);
      p.proteinTarget = v.get<double>();
    } else if (key == "foods") {
      addFoods(v, p);
    } else if (key == "ntfy_topic") {
      if (v.is_string())
        p.ntfyTopic = v.get<std::string>();
    } else {
      std::cerr << path.string() << ": ignoring unknown key \"" << key
                << "\"\n";
    }
  }

  if (!p.resolve()) {
    std::cerr << path.string()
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

  fs::path path = argc > 1 ? fs::path(argv[1]) : findConfig(kConfigFile);
  fs::path extPath =
      argc > 2 ? fs::path(argv[2]) : findConfig(kExternalFoodFile);

  Profile profile;
  if (!loadProfile(path, profile))
    return 1;

  // don't load the profile twice if both args point at the same file
  std::error_code ec;
  if (fs::exists(extPath) && !fs::equivalent(path, extPath, ec)) {
    if (!loadExternalFoods(extPath, profile))
      return 1;
  }

  NutritionCache cache;
  MealMenus menus;
  fetchAll(cache, menus);

  // regroup as court -> meal -> items for the planner
  CourtMenus byCourt;
  for (const auto &[meal, items] : menus)
    for (const auto &[id, courts] : items)
      for (const std::string &court : courts) {
        const Nutrition &n = cache.at(id);
        byCourt[court][meal].push_back({id, n.name, n.protein, n.calories});
      }

  if (auto plan = planOptimalDay(byCourt, kMeals, profile)) {
    printPlan(*plan, kMeals, profile);
    fs::create_directories("output");
    savePlan("output/daily_plan.txt", *plan, kMeals, profile);
  } else {
    std::cout << "No items found.\n";
  }

  std::cout << "\n----- Top protein dense items -----\n";
  for (const std::string &meal : kMeals)
    printSection(meal, menus, cache);
  return 0;
}

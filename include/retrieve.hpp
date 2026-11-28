#pragma once
#include <nlohmann/json.hpp>
#include <string>

nlohmann::json retrieveData();
nlohmann::json retrieveData(const std::string &diningCourt);
nlohmann::json retrieveNutrition(const std::string &itemID);
